#include <pongocad/automation/Macro.hpp>

#include <pongocad/tools/CommandCatalog.hpp>

#include "Said.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace pongocad::automation {

namespace {

/// At the end: a comment before the program would be its title.
const QString kMark = QStringLiteral("; Macro of PongoCAD. MACRO opens it as long as it has only commands.");
/// What a line left unfinished is finished by the user.
const QString kFinish = QStringLiteral("  (while (> (getvar \"CMDACTIVE\") 0) (command pause))");
const QString kBegin = QStringLiteral("  (command ");

struct Word {
    QString text{};
    bool isPause{false};
};

/// Parts between spaces; a text in quotes is one part.
std::expected<std::vector<Word>, QString> wordsOf(const QString& line) {
    std::vector<Word> out;
    qsizetype at = 0;
    while (true) {
        while (at < line.size() && line[at].isSpace()) {
            ++at;
        }
        if (at >= line.size()) {
            return out;
        }
        if (line[at] == QLatin1Char{'"'}) {
            const auto end = line.indexOf(QLatin1Char{'"'}, at + 1);
            if (end < 0) {
                return std::unexpected{said("a quotation mark is missing at the end of a text.")};
            }
            out.push_back({line.sliced(at + 1, end - at - 1)});
            at = end + 1;
            continue;
        }
        const auto from = at;
        while (at < line.size() && !line[at].isSpace() && line[at] != QLatin1Char{'"'}) {
            ++at;
        }
        const auto word = line.sliced(from, at - from);
        out.push_back({word, word == QStringLiteral("?")});
    }
}

QString asTyped(const Word& word) {
    if (word.isPause) {
        return QStringLiteral("?");
    }
    const bool plain = !word.text.isEmpty() && word.text != QStringLiteral("?")
                       && std::ranges::none_of(word.text, [](QChar c) { return c.isSpace(); });
    return plain ? word.text : QLatin1Char{'"'} + word.text + QLatin1Char{'"'};
}

QString inProgram(const Word& word) {
    if (word.isPause) {
        return QStringLiteral("pause");
    }
    auto text = word.text;
    text.replace(QLatin1Char{'\\'}, QStringLiteral("\\\\"));
    return QLatin1Char{'"'} + text + QLatin1Char{'"'};
}

/// The other way round; nothing when there is something else in the line.
std::optional<std::vector<Word>> wordsInProgram(const QString& line) {
    std::vector<Word> out;
    qsizetype at = 0;
    while (at < line.size()) {
        if (line[at] == QLatin1Char{' '}) {
            ++at;
        } else if (QStringView{line}.sliced(at).startsWith(QStringLiteral("pause"))) {
            out.push_back({{}, true});
            at += 5;
        } else if (line[at] == QLatin1Char{'"'}) {
            QString text;
            for (++at; at < line.size() && line[at] != QLatin1Char{'"'}; ++at) {
                if (line[at] == QLatin1Char{'\\'} && ++at >= line.size()) {
                    return std::nullopt;
                }
                text += line[at];
            }
            if (at >= line.size()) {
                return std::nullopt;
            }
            ++at;
            out.push_back({text});
        } else {
            return std::nullopt;
        }
    }
    return out;
}

/// Its name in English, for it to work in every language of the program; with "-" for the kind without a window.
std::optional<QString> englishCommand(const QString& typed) {
    auto name = typed.toUpper();
    const bool plain = name.startsWith(QLatin1Char{'-'});
    const auto* info = tools::findTypedCommand(tools::standardCommands(), name.toStdString());
    if (info == nullptr && plain) {
        info = tools::findTypedCommand(tools::standardCommands(), name.sliced(1).toStdString());
    }
    if (info == nullptr) {
        return std::nullopt;
    }
    const auto english = QString::fromUtf8(info->name.data(), static_cast<qsizetype>(info->name.size()));
    return plain && !english.startsWith(QLatin1Char{'-'}) ? QLatin1Char{'-'} + english : english;
}

std::optional<QString> shownCommandOf(QString english) {
    if (!english.startsWith(QStringLiteral("_."))) {
        return std::nullopt;
    }
    english.remove(0, 2);
    const auto* info = tools::findCommand(tools::standardCommands(), english.toStdString());
    const bool plain = info == nullptr && english.startsWith(QLatin1Char{'-'});
    if (plain) {
        info = tools::findCommand(tools::standardCommands(), english.sliced(1).toStdString());
    }
    if (info == nullptr) {
        return std::nullopt;
    }
    const auto shown = tools::shownName(*info);
    return (plain ? QStringLiteral("-") : QString{}) + QString::fromUtf8(shown.data(), static_cast<qsizetype>(shown.size()));
}

std::expected<QString, QString> programLine(const QString& line) {
    auto words = wordsOf(line);
    if (!words) {
        return std::unexpected{words.error()};
    }
    const auto& first = words->front();
    const auto command = first.isPause ? std::nullopt : englishCommand(first.text);
    if (!command) {
        return std::unexpected{said("there is no command “%1”.").arg(asTyped(first))};
    }
    words->front().text = QStringLiteral("_.") + *command;
    QStringList parts;
    std::ranges::transform(*words, std::back_inserter(parts), inProgram);
    return kBegin + parts.join(QLatin1Char{' '}) + QLatin1Char{')'};
}

} // namespace

std::expected<QByteArray, QString> macroProgram(const Macro& macro) {
    QStringList out;
    if (const auto title = macro.title.simplified(); !title.isEmpty()) {
        out << QStringLiteral("; ") + title;
    }
    out << QStringLiteral("(defun c:%1 ()").arg(macro.name);
    bool any = false;
    for (qsizetype i = 0; i < macro.lines.size(); ++i) {
        if (macro.lines[i].trimmed().isEmpty()) {
            continue;
        }
        const auto line = programLine(macro.lines[i]);
        if (!line) {
            return std::unexpected{said("Line %1: %2").arg(i + 1).arg(line.error())};
        }
        out << *line << kFinish;
        any = true;
    }
    if (!any) {
        return std::unexpected{said("Write at least one command.")};
    }
    out << QStringLiteral("  (princ)") << QStringLiteral(")") << kMark << QString{};
    return out.join(QLatin1Char{'\n'}).toUtf8();
}

std::optional<Macro> macroIn(const QByteArray& program) {
    const auto text = QString::fromUtf8(program).remove(QLatin1Char{'\r'});
    if (!text.endsWith(kMark + QLatin1Char{'\n'})) {
        return std::nullopt;
    }
    const auto defun = QStringLiteral("(defun c:");
    Macro out;
    for (const auto& line : text.split(QLatin1Char{'\n'})) {
        if (line != kMark && line.startsWith(QStringLiteral("; "))) {
            out.title = line.sliced(2);
        } else if (line.startsWith(defun)) {
            out.name = line.sliced(defun.size()).section(QLatin1Char{' '}, 0, 0);
        } else if (line.startsWith(kBegin) && line.endsWith(QLatin1Char{')'})) {
            auto words = wordsInProgram(line.sliced(kBegin.size()).chopped(1));
            const auto command = words && !words->empty() ? shownCommandOf(words->front().text) : std::nullopt;
            if (!command) {
                return std::nullopt;
            }
            words->front().text = *command;
            QStringList parts;
            std::ranges::transform(*words, std::back_inserter(parts), asTyped);
            out.lines << parts.join(QLatin1Char{' '});
        }
    }
    // Whatever else is in the file would be lost when the macro is saved.
    const auto again = macroProgram(out);
    return again && *again == text.toUtf8() ? std::optional{out} : std::nullopt;
}

QString macroFileName(const QString& name) { return QStringLiteral("macro-%1.lsp").arg(name); }

} // namespace pongocad::automation
