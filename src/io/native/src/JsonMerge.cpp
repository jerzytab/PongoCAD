#include "JsonMerge.hpp"

#include <QJsonArray>

#include <algorithm>
#include <cmath>
#include <optional>

namespace pongocad::io::native {

bool isSameJson(const QJsonValue& a, const QJsonValue& b) {
    if (a.type() != b.type()) {
        return false;
    }
    if (a.isDouble()) {
        constexpr double kRounding = 1e-11;
        const double one = a.toDouble();
        const double other = b.toDouble();
        return one == other || std::abs(one - other) <= kRounding * std::max({1.0, std::abs(one), std::abs(other)});
    }
    if (a.isArray()) {
        const auto one = a.toArray();
        const auto other = b.toArray();
        return std::ranges::equal(one, other, [](const QJsonValue& p, const QJsonValue& q) { return isSameJson(p, q); });
    }
    if (a.isObject()) {
        const auto one = a.toObject();
        const auto other = b.toObject();
        if (one.size() != other.size()) {
            return false;
        }
        for (auto i = one.begin(), j = other.begin(); i != one.end(); ++i, ++j) { // both sorted by keys
            if (i.key() != j.key() || !isSameJson(i.value(), j.value())) {
                return false;
            }
        }
        return true;
    }
    return a == b;
}

ThreeValues ThreeValues::at(const QString& key) const {
    return {base.toObject().value(key), mine.toObject().value(key), theirs.toObject().value(key)};
}

std::vector<QString> ThreeValues::keys() const {
    std::vector<QString> out;
    for (const auto* value : {&base, &mine, &theirs}) {
        const auto its = value->toObject().keys();
        out.insert(out.end(), its.begin(), its.end());
    }
    std::ranges::sort(out);
    const auto doubles = std::ranges::unique(out);
    out.erase(doubles.begin(), doubles.end());
    return out;
}

bool ThreeValues::isClash() const {
    return !isSameJson(mine, theirs) && !isSameJson(mine, base) && !isSameJson(theirs, base);
}

const QJsonValue& ThreeValues::chosen() const {
    return isSameJson(mine, base) && !isSameJson(theirs, base) ? theirs : mine;
}

QJsonObject mergedKeys(const ThreeValues& values, const std::function<bool()>& onClash) {
    QJsonObject out;
    std::optional<bool> takeTheirs;
    for (const auto& key : values.keys()) {
        const auto its = values.at(key);
        if (!its.isClash()) {
            putJson(out, key, its.chosen());
            continue;
        }
        if (!takeTheirs) {
            takeTheirs = onClash();
        }
        putJson(out, key, *takeTheirs ? its.theirs : its.mine);
    }
    return out;
}

void putJson(QJsonObject& object, const QString& key, const QJsonValue& value) {
    if (!value.isUndefined()) {
        object.insert(key, value);
    }
}

} // namespace pongocad::io::native
