#pragma once

#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/tools/Tool.hpp>

#include <cstddef>
#include <format>
#include <memory>
#include <string>
#include <utility>

namespace microcad::tools::detail {

[[nodiscard]] std::unique_ptr<Tool> makeDrawTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeModifyTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeEditTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeTextTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeLeaderTool();
[[nodiscard]] std::unique_ptr<Tool> makeTableTool();
[[nodiscard]] std::unique_ptr<Tool> makeDimensionTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeHatchTool();
[[nodiscard]] std::unique_ptr<Tool> makeBlockTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeSheetViewTool();
[[nodiscard]] std::unique_ptr<Tool> makeStretchTool();
[[nodiscard]] std::unique_ptr<Tool> makeMatchTool();
[[nodiscard]] std::unique_ptr<Tool> makeArrayTool();
[[nodiscard]] std::unique_ptr<Tool> makeClipboardTool(ToolKind kind);

/// Previews of large selections show only so many shapes, to follow the mouse.
inline constexpr std::size_t kMaxGhosts = 2000;

/// "12.3456"-style badge text, as shown next to the rubber band.
[[nodiscard]] inline std::string fixed(double value, int decimals) {
    return std::format("{:.{}f}", value, decimals);
}

/// A dashed rectangle.
inline void addFrame(ToolPreview& preview, const core::geometry::BoundingBox& box) {
    core::geometry::Polyline frame;
    frame.closed = true;
    frame.vertices = {box.min, core::geometry::Vec2{box.max.x, box.min.y}, box.max, core::geometry::Vec2{box.min.x, box.max.y}};
    preview.shapes.push_back(PreviewShape{std::move(frame), PreviewStyle::Guide});
}

inline void addGuide(ToolPreview& preview, const core::geometry::Vec2& a, const core::geometry::Vec2& b) {
    preview.shapes.push_back(PreviewShape{core::geometry::LineSegment{a, b}, PreviewStyle::Guide});
}

/// The point `distance` from `base` towards `cursor` (along +X if they coincide).
[[nodiscard]] core::geometry::Vec2 pointTowards(
    const core::geometry::Vec2& base,
    const core::geometry::Vec2& cursor,
    double distance
) noexcept;

} // namespace microcad::tools::detail
