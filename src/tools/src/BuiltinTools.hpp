#pragma once

#include <opencad2d/core/geometry/Vec2.hpp>
#include <opencad2d/tools/Tool.hpp>

#include <format>
#include <memory>
#include <string>

namespace opencad2d::tools::detail {

[[nodiscard]] std::unique_ptr<Tool> makeDrawTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeModifyTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeEditTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeTextTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeDimensionTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeHatchTool();
[[nodiscard]] std::unique_ptr<Tool> makeBlockTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeSheetViewTool();

/// "12.3456"-style badge text, as shown next to the rubber band.
[[nodiscard]] inline std::string fixed(double value, int decimals) {
    return std::format("{:.{}f}", value, decimals);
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

} // namespace opencad2d::tools::detail
