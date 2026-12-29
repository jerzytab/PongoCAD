#include "SearchText.hpp"

#include <algorithm>

namespace pongocad::ui {

QString folded(const QString& text) {
    QString out;
    for (const QChar c : text.toLower().normalized(QString::NormalizationForm_D)) {
        if (c == QChar{0x0142}) {
            out += QLatin1Char{'l'};
        } else if (c.category() != QChar::Mark_NonSpacing) {
            out += c;
        }
    }
    return out;
}

QStringList namesOf(const tools::CommandInfo& info) {
    QStringList out;
    const auto add = [&](std::string_view name) {
        if (!name.empty()) {
            out.append(QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size())).remove(QLatin1Char{'_'}));
        }
    };
    for (const auto name : {info.name, info.shortName, info.polishName, info.polishShort}) {
        add(name);
    }
    std::ranges::for_each(info.extraAliases, add);
    return out;
}

bool hasAll(const QString& text, const QStringList& words) {
    return std::ranges::all_of(words, [&](const QString& word) { return text.contains(word); });
}

} // namespace pongocad::ui
