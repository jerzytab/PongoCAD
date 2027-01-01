#include "CodeColors.hpp"

#include <pongocad/automation/LispRun.hpp>
#include <pongocad/lisp/Interpreter.hpp>
#include <pongocad/ui/Theme.hpp>

#include <QFont>
#include <QStringList>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextDocument>

#include <utility>
#include <vector>

namespace pongocad::ui {

namespace {

constexpr Shade kKeyword{0xffcf8e6d};
constexpr Shade kTextColor{0xff6aab73};
constexpr Shade kNumberColor{0xff2aacb8};
constexpr Shade kFunctionColor{0xff56a8f5};
constexpr Shade kCommentColor{0xff7a7e85};

// States at the end of a line.
constexpr int kNone = 0;
constexpr int kInText = 1;       ///< AutoLISP
constexpr int kInComment = 2;    ///< AutoLISP: between ;| and |;
constexpr int kInSingle = 3;     ///< Python: ''' and """
constexpr int kInDouble = 4;

const QSet<QString>& lispForms() {
    static const QSet<QString> out{
        QStringLiteral("DEFUN"), QStringLiteral("DEFUN-Q"), QStringLiteral("SETQ"), QStringLiteral("IF"), QStringLiteral("COND"), QStringLiteral("WHILE"),
        QStringLiteral("REPEAT"), QStringLiteral("FOREACH"), QStringLiteral("PROGN"), QStringLiteral("LAMBDA"), QStringLiteral("FUNCTION"),
        QStringLiteral("QUOTE"), QStringLiteral("AND"), QStringLiteral("OR"), QStringLiteral("T"), QStringLiteral("NIL"), QStringLiteral("PI"),
    };
    return out;
}
const QSet<QString>& lispFunctions() {
    static const QSet<QString> out = [] {
        QSet<QString> names;
        for (const auto name : lisp::functionNames()) {
            names.insert(QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size())));
        }
        return names;
    }();
    return out;
}
const QSet<QString>& pythonWords() {
    static const auto words = QStringLiteral(
        "False None True and as assert async await break class continue def del elif else except finally for from global if import in is "
        "lambda match case nonlocal not or pass raise return try while with yield"
    ).split(QLatin1Char{' '});
    static const QSet<QString> out{words.begin(), words.end()};
    return out;
}

bool isBracket(QChar c, CodeLanguage language) {
    return c == QLatin1Char{'('} || c == QLatin1Char{')'} || (language == CodeLanguage::Python && QStringLiteral("[]{}").contains(c));
}
bool isOpening(QChar c) { return c == QLatin1Char{'('} || c == QLatin1Char{'['} || c == QLatin1Char{'{'}; }

bool isInWord(QChar c, CodeLanguage language) {
    return language == CodeLanguage::Python ? c.isLetterOrNumber() || c == QLatin1Char{'_'}
                                            : !c.isSpace() && !QStringLiteral("()'\";").contains(c);
}

/// Of a text that began before `from`; past its end, or -1 when it does not end in this line.
qsizetype textEnd(const QString& line, qsizetype from, const QString& end) {
    for (qsizetype i = from; i < line.size(); ++i) {
        if (line[i] == QLatin1Char{'\\'}) {
            ++i;
        } else if (QStringView{line}.sliced(i).startsWith(end)) {
            return i + end.size();
        }
    }
    return -1;
}

/// Everything that goes on into further lines, by its state.
QString endingOf(int state) {
    return state == kInText ? QStringLiteral("\"") : state == kInSingle ? QStringLiteral("'''") : QStringLiteral("\"\"\"");
}

/// Calls `found` with the place and the letter of every bracket that is code, until it says to stop.
template <typename Found>
void eachBracket(const QTextDocument& document, CodeLanguage language, Found found) {
    int state = kNone;
    bool goesOn = true;
    for (auto block = document.begin(); block.isValid() && goesOn; block = block.next()) {
        const auto line = block.text();
        state = readCodeLine(line, state, language, [&](qsizetype from, qsizetype, CodePart part) {
            if (goesOn && part == CodePart::Bracket) {
                goesOn = found(block.position() + static_cast<int>(from), line, static_cast<int>(from));
            }
        });
    }
}

} // namespace

bool isScriptFile(const QString& path) {
    return path.endsWith(QStringLiteral(".lsp"), Qt::CaseInsensitive) || path.endsWith(QStringLiteral(".py"), Qt::CaseInsensitive);
}

CodeLanguage codeLanguageOf(const QString& path) { return automation::isLispFile(path) ? CodeLanguage::Lisp : CodeLanguage::Python; }

int readCodeLine(const QString& line, int state, CodeLanguage language, const std::function<void(qsizetype, qsizetype, CodePart)>& found) {
    qsizetype at = 0;
    const auto goOn = [&](int kind, qsizetype from, qsizetype searched) { // gives the state when the line ends within
        const bool comment = kind == kInComment;
        auto end = comment ? line.indexOf(QStringLiteral("|;"), searched) : textEnd(line, searched, endingOf(kind));
        end += comment && end >= 0 ? 2 : 0;
        found(from, (end < 0 ? line.size() : end) - from, comment ? CodePart::Comment : CodePart::Text);
        at = end < 0 ? line.size() : end;
        return end < 0 ? kind : kNone;
    };
    if (state > kNone) {
        state = goOn(state, 0, 0);
        if (state != kNone) {
            return state;
        }
    }
    const auto rest = [&] { return QStringView{line}.sliced(at); };
    while (at < line.size()) {
        const QChar c = line[at];
        if (language == CodeLanguage::Lisp && c == QLatin1Char{';'}) {
            if (rest().startsWith(QStringLiteral(";|"))) {
                if (const int now = goOn(kInComment, at, at + 2); now != kNone) {
                    return now;
                }
                continue;
            }
            found(at, line.size() - at, CodePart::Comment);
            return kNone;
        }
        if (language == CodeLanguage::Python && c == QLatin1Char{'#'}) {
            found(at, line.size() - at, CodePart::Comment);
            return kNone;
        }
        if (c == QLatin1Char{'"'} || (language == CodeLanguage::Python && c == QLatin1Char{'\''})) {
            const bool isLong = language == CodeLanguage::Lisp || rest().startsWith(QString{3, c});
            if (isLong) {
                const int kind = language == CodeLanguage::Lisp ? kInText : c == QLatin1Char{'"'} ? kInDouble : kInSingle;
                if (const int now = goOn(kind, at, at + endingOf(kind).size()); now != kNone) {
                    return now;
                }
                continue;
            }
            const auto end = textEnd(line, at + 1, QString{c});
            const auto to = end < 0 ? line.size() : end;
            found(at, to - at, CodePart::Text);
            at = to;
            continue;
        }
        if (isBracket(c, language)) {
            found(at++, 1, CodePart::Bracket);
            continue;
        }
        if (!isInWord(c, language)) {
            ++at;
            continue;
        }
        const auto from = at;
        while (at < line.size() && (isInWord(line[at], language) || (language == CodeLanguage::Python && line[at] == QLatin1Char{'.'} && line[from].isDigit()))) {
            ++at;
        }
        bool isNumber = line[from].isDigit();
        if (language == CodeLanguage::Lisp) {
            (void)QStringView{line}.sliced(from, at - from).toDouble(&isNumber);
        }
        found(from, at - from, isNumber ? CodePart::Number : CodePart::Word);
    }
    return kNone;
}

CodeColors::CodeColors(QTextDocument* document, CodeLanguage language) : QSyntaxHighlighter{document}, language_{language} {}

void CodeColors::setLanguage(CodeLanguage language) {
    if (std::exchange(language_, language) != language) {
        rehighlight();
    }
}

QTextCharFormat CodeColors::formatOf(const QString& word, const QString& before) const {
    QTextCharFormat out;
    const bool lisp = language_ == CodeLanguage::Lisp;
    const auto name = lisp ? word.toUpper() : word;
    const bool isNew = lisp ? before == QStringLiteral("DEFUN") || before == QStringLiteral("DEFUN-Q") : before == QStringLiteral("def") || before == QStringLiteral("class");
    if (isNew) {
        out.setForeground(QColor{kFunctionColor});
        out.setFontWeight(QFont::Bold);
    } else if (lisp ? lispForms().contains(name) : pythonWords().contains(name)) {
        out.setForeground(QColor{kKeyword});
    } else if (lisp && lispFunctions().contains(name)) {
        out.setForeground(QColor{kFunctionColor});
    }
    return out;
}

void CodeColors::highlightBlock(const QString& line) {
    QString before;
    const auto paint = [&](qsizetype from, qsizetype length, const QColor& color) { setFormat(static_cast<int>(from), static_cast<int>(length), color); };
    setCurrentBlockState(readCodeLine(line, previousBlockState(), language_, [&](qsizetype from, qsizetype length, CodePart part) {
        switch (part) {
            case CodePart::Word: {
                const auto word = line.sliced(from, length);
                if (const auto format = formatOf(word, before); !format.isEmpty()) {
                    setFormat(static_cast<int>(from), static_cast<int>(length), format);
                }
                before = language_ == CodeLanguage::Lisp ? word.toUpper() : word;
                break;
            }
            case CodePart::Number: paint(from, length, kNumberColor); break;
            case CodePart::Text: paint(from, length, kTextColor); break;
            case CodePart::Comment: paint(from, length, kCommentColor); break;
            case CodePart::Bracket:
            case CodePart::Plain: break;
        }
    }));
}

int matchingBracket(const QTextDocument& document, int place, CodeLanguage language) {
    std::vector<int> open;
    int out = -1;
    eachBracket(document, language, [&](int at, const QString& line, int column) {
        if (isOpening(line[column])) {
            open.push_back(at);
            return true;
        }
        const int mate = open.empty() ? -1 : open.back();
        if (!open.empty()) {
            open.pop_back();
        }
        if (at == place || (mate == place && mate >= 0)) {
            out = at == place ? mate : at;
            return false;
        }
        return true;
    });
    return out;
}

int indentAfter(const QTextDocument& document, int place, CodeLanguage language) {
    std::vector<int> open; // columns of the brackets
    eachBracket(document, language, [&](int at, const QString& line, int column) {
        if (at >= place) {
            return false;
        }
        if (isOpening(line[column])) {
            open.push_back(column);
        } else if (!open.empty()) {
            open.pop_back();
        }
        return true;
    });
    if (language == CodeLanguage::Lisp) {
        return open.empty() ? 0 : open.back() + 2;
    }
    if (!open.empty()) {
        return open.back() + 1;
    }
    constexpr int kStep = 4;
    const auto block = document.findBlock(place);
    const auto line = block.text().left(place - block.position());
    int indent = 0;
    while (indent < line.size() && line[indent] == QLatin1Char{' '}) {
        ++indent;
    }
    return indent + (line.trimmed().endsWith(QLatin1Char{':'}) ? kStep : 0);
}

} // namespace pongocad::ui
