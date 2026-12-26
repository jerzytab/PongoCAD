#include "ChatNumbers.hpp"

#include <pongocad/core/model/Calculator.hpp>

#include <QJsonArray>

#include <algorithm>
#include <array>

namespace pongocad::ui {

namespace {

using Counted = std::expected<QJsonValue, QString>;

constexpr std::array kNumbers{
    "radius", "start_angle", "end_angle", "ratio", "height", "rotation", "linetype_scale", "scale_x", "scale_y",
    "pattern_scale", "text_scale", "angle", "factor", "lineweight",
};
constexpr std::array kPoints{
    "start", "end", "center", "major_axis", "position", "first", "second", "vertex", "line_point", "point", "by", "about", "a", "b",
};

template <std::size_t Size>
bool isOneOf(const QString& key, const std::array<const char*, Size>& names) {
    return std::ranges::any_of(names, [&](const char* name) { return key == QLatin1String{name}; });
}

Counted number(const QJsonValue& value) {
    if (!value.isString()) {
        return value;
    }
    const auto counted = core::model::calculate(value.toString().toStdString());
    if (!counted) {
        return std::unexpected{QString::fromStdString(counted.error())};
    }
    if (counted->isPoint) {
        return std::unexpected{QStringLiteral("a number is needed here, not a point")};
    }
    return counted->x;
}

Counted listOf(const QJsonValue& value, Counted (*one)(const QJsonValue&)) {
    if (!value.isArray()) {
        return value;
    }
    QJsonArray out;
    for (const auto& item : value.toArray()) {
        auto counted = one(item);
        if (!counted) {
            return counted;
        }
        out.append(*counted);
    }
    return out;
}

Counted point(const QJsonValue& value) {
    if (!value.isString()) {
        return listOf(value, number);
    }
    auto text = value.toString().trimmed();
    if (!text.startsWith(QLatin1Char{'['})) {
        text = QStringLiteral("[%1]").arg(text);
    }
    const auto counted = core::model::calculate(text.toStdString());
    if (!counted) {
        return std::unexpected{QString::fromStdString(counted.error())};
    }
    if (!counted->isPoint) {
        return std::unexpected{QStringLiteral("a point \"x, y\" is needed here")};
    }
    return QJsonArray{counted->x, counted->y};
}

Counted field(const QString& key, const QJsonValue& value) {
    if (isOneOf(key, kNumbers)) {
        return number(value);
    }
    if (isOneOf(key, kPoints)) {
        return point(value);
    }
    if (key == QStringLiteral("bulges")) {
        return listOf(value, number);
    }
    return key == QLatin1String{"points"} ? listOf(value, point) : Counted{value};
}

} // namespace

std::expected<QJsonObject, QString> withNumbers(QJsonObject fields) {
    for (const auto& key : fields.keys()) {
        const auto counted = field(key, fields.value(key));
        if (!counted) {
            return std::unexpected{QStringLiteral("\"%1\": %2").arg(key, counted.error())};
        }
        fields.insert(key, *counted);
    }
    return fields;
}

} // namespace pongocad::ui
