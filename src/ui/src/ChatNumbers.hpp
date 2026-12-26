#pragma once

#include <QJsonObject>
#include <QString>

#include <expected>

namespace pongocad::ui {

/// The fields of an object as the model gives them, with the sums done:
/// a number may be "80/2" and a point "80-2*5, 0", or [80, 0] as in older
/// chats. Fields that are no geometry stay as they are. The error names the field.
[[nodiscard]] std::expected<QJsonObject, QString> withNumbers(QJsonObject fields);

} // namespace pongocad::ui
