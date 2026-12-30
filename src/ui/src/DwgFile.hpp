#pragma once

#include <QString>

#include <expected>

namespace pongocad::ui {

/// Writes the drawing `dwg` as `folder`/drawing.dxf and gives the path of that file. The work is done by dwg2dxf
/// of LibreDWG in a process of its own, so a damaged file cannot stop PongoCAD. Waits for it. Errors are for the user.
[[nodiscard]] std::expected<QString, QString> dwgAsDxf(const QString& dwg, const QString& folder);

} // namespace pongocad::ui
