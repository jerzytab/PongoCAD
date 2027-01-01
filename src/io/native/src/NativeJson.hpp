#pragma once

#include <pongocad/io/native/NativeSerializer.hpp>

#include <QJsonObject>

namespace pongocad::io::native {

/// As in a file, but with every table, also those that files leave out when nothing in them is unusual.
[[nodiscard]] QJsonObject wholeDrawing(const core::model::Document& document, const std::filesystem::path& folder);

[[nodiscard]] std::expected<core::model::Document, NativeError> drawingFrom(const QJsonObject& root, const std::filesystem::path& folder);

} // namespace pongocad::io::native
