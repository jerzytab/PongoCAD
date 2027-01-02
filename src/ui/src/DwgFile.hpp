#pragma once

#include <QString>

#include <expected>

namespace pongocad::ui {

class LongWork;

/// Writes the drawing `dwg` as `folder`/drawing.dxf and gives the path of that file. The work is done by
/// LibreDWG in a process of its own, so a damaged file cannot stop PongoCAD. Waits for it, at most two
/// minutes or, with `work`, until that is cancelled. Errors are for the user.
[[nodiscard]] std::expected<QString, QString> dwgAsDxf(const QString& dwg, const QString& folder, const LongWork* work = nullptr);

/// The other way: a DWG of AutoCAD 2004, the latest that AutoCAD opens when LibreDWG writes it, as `folder`/drawing.dwg.
[[nodiscard]] std::expected<QString, QString> dxfAsDwg(const QString& dxf, const QString& folder, const LongWork* work = nullptr);

} // namespace pongocad::ui
