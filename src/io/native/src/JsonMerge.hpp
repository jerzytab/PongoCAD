#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QString>

#include <functional>
#include <vector>

namespace pongocad::io::native {

/// Numbers may differ by what counting rounds off.
[[nodiscard]] bool isSameJson(const QJsonValue& a, const QJsonValue& b);

/// A value, or a part of one, as it was before two people changed it, and as each of them left it.
/// "Undefined" stands for what is not there.
struct ThreeValues {
    QJsonValue base;
    QJsonValue mine;
    QJsonValue theirs;

    [[nodiscard]] ThreeValues at(const QString& key) const;
    /// The keys of all three.
    [[nodiscard]] std::vector<QString> keys() const;
    [[nodiscard]] bool isClash() const;
    /// What the one who changed it wanted; mine when both did.
    [[nodiscard]] const QJsonValue& chosen() const;
};

/// Merges objects key by key. `onClash` is asked once at most, whether to take theirs where both changed a key.
[[nodiscard]] QJsonObject mergedKeys(const ThreeValues& values, const std::function<bool()>& onClash);

/// Keeps no keys that are not there.
void putJson(QJsonObject& object, const QString& key, const QJsonValue& value);

} // namespace pongocad::io::native
