#pragma once

#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Document.hpp>

#include <memory>
#include <optional>

namespace pongocad::ui {

struct ClipboardObjects {
    std::shared_ptr<const core::model::Document> objects;
    core::geometry::Vec2 base{};
};

/// The system clipboard holds the objects as a small drawing in the native
/// format, so another PongoCAD window can take them.
bool writeClipboard(const core::model::Document& objects, const core::geometry::Vec2& base);
/// nullopt when there is nothing of PongoCAD's on the clipboard.
[[nodiscard]] std::optional<ClipboardObjects> readClipboard();

} // namespace pongocad::ui
