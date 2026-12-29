#include <pongocad/ui/CommandPrompt.hpp>

#include <QRegularExpression>
#include <QStringList>

#include <utility>

namespace pongocad::ui {

namespace {

using Part = CommandPrompt::Part;

/// "Nazwa (N)", "pIon", "Enter = koniec", or common words.
std::vector<Part> optionParts(const QString& item) {
    static const QRegularExpression withKey{
        QStringLiteral("^(\\S.*?) \\((\\d?\\p{Lu}{1,3})\\)(.*)$"), QRegularExpression::UseUnicodePropertiesOption
    };
    static const QRegularExpression capitals{QStringLiteral("\\p{Lu}+"), QRegularExpression::UseUnicodePropertiesOption};
    if (item.contains(QStringLiteral("Enter"))) {
        const bool choice = item.startsWith(QStringLiteral("Enter ")) || item.endsWith(QStringLiteral("(Enter)"));
        return {Part{item, choice, {}, -1}};
    }
    if (const auto match = withKey.match(item); match.hasMatch()) {
        QString name = match.captured(1);
        const QString key = match.captured(2);
        const auto at = name.indexOf(key, 0, Qt::CaseInsensitive);
        if (at < 0) {
            return {Part{item, true, key, item.indexOf(QLatin1Char{'('}) + 1}};
        }
        if (at > 0) { // "Koniec (I)": konIec
            name = name.toLower();
        }
        name.replace(at, key.size(), key);
        std::vector<Part> out{Part{name, true, key, at}};
        if (const QString rest = match.captured(3); !rest.isEmpty()) {
            out.push_back(Part{rest});
        }
        return out;
    }
    if (const auto match = capitals.match(item); match.hasMatch()) {
        return {Part{item, true, match.captured(0), match.capturedStart(0)}};
    }
    return {Part{item}};
}

} // namespace

CommandPrompt CommandPrompt::parse(const QString& message) {
    static const QRegularExpression name{
        QStringLiteral("^(-?\\p{Lu}{3,}) +"), QRegularExpression::UseUnicodePropertiesOption
    };
    CommandPrompt out;
    QString rest = message.trimmed();
    if (const auto match = name.match(rest); match.hasMatch()) {
        out.command = match.captured(1);
        rest.remove(0, match.capturedLength(0));
    }
    const auto add = [&out](Part part) {
        if (part.text.isEmpty()) {
            return;
        }
        if (!part.option && !out.parts.empty() && !out.parts.back().option) {
            out.parts.back().text += part.text;
        } else {
            out.parts.push_back(std::move(part));
        }
    };
    while (!rest.isEmpty()) {
        const auto open = rest.indexOf(QLatin1Char{'['});
        const auto close = open < 0 ? -1 : rest.indexOf(QLatin1Char{']'}, open);
        if (close < 0) {
            add(Part{rest});
            break;
        }
        add(Part{rest.left(open + 1)});
        QString inside = rest.mid(open + 1, close - open - 1);
        QString enter; // "..., Enter = koniec" stands after the last choice
        if (const auto at = inside.lastIndexOf(QStringLiteral(", Enter")); at >= 0) {
            enter = inside.mid(at + 2);
            inside.truncate(at);
        }
        // "Enter/Esc to finish" is a remark, not two choices.
        const QStringList items = inside.contains(QStringLiteral("Enter/")) ? QStringList{inside} : inside.split(QLatin1Char{'/'});
        for (qsizetype i = 0; i < items.size(); ++i) {
            add(Part{i > 0 ? QStringLiteral("/") : QString{}});
            for (auto& part : optionParts(items[i])) {
                add(std::move(part));
            }
        }
        if (!enter.isEmpty()) {
            add(Part{QStringLiteral(", ")});
            for (auto& part : optionParts(enter)) {
                add(std::move(part));
            }
        }
        rest.remove(0, close);
    }
    return out;
}

QString CommandPrompt::text() const {
    QString out;
    for (const auto& part : parts) {
        out += part.text;
    }
    return out;
}

std::vector<PromptOption> CommandPrompt::options() const {
    std::vector<PromptOption> out;
    for (const auto& part : parts) {
        if (part.option) {
            out.push_back({part.text, part.key});
        }
    }
    return out;
}

} // namespace pongocad::ui
