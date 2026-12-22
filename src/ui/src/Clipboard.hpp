#pragma once

#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Document.hpp>

#include <memory>
#include <optional>

namespace microcad::ui {

struct ClipboardObjects {
    std::shared_ptr<const core::model::Document> objects;
    core::geometry::Vec2 base{};
};

/// The system clipboard holds the objects as a small drawing in the native
/// format, so another MicroCAD window can take them.
bool writeClipboard(const core::model::Document& objects, const core::geometry::Vec2& base);
/// nullopt when there is nothing of MicroCAD's on the clipboard.
[[nodiscard]] std::optional<ClipboardObjects> readClipboard();

} // namespace microcad::ui
