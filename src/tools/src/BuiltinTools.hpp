#pragma once

#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/tools/Tool.hpp>

#include <cstddef>
#include <format>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <variant>

namespace microcad::tools::detail {

[[nodiscard]] std::unique_ptr<Tool> makeDrawTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeModifyTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeEditTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeTextTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeLeaderTool();
[[nodiscard]] std::unique_ptr<Tool> makeUcsTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeTableTool();
[[nodiscard]] std::unique_ptr<Tool> makeDimensionTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeQuickDimensionTool();
[[nodiscard]] std::unique_ptr<Tool> makeCenterMarkTool();
[[nodiscard]] std::unique_ptr<Tool> makeDimensionEditTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeHatchTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeInsertBlockTool();
/// Two values with one grip: a width and a height, or a length and an angle.
enum class BlockPair { None, Size, Polar };
[[nodiscard]] std::unique_ptr<Tool> makeBlockParameterTool(
    std::optional<core::model::BlockParameterKind> kind, ///< nullopt: the alignment
    BlockPair pair = BlockPair::None ///< of lengths
);
[[nodiscard]] std::unique_ptr<Tool> makeBlockActionTool(core::model::BlockActionKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeBlockListGripTool();
[[nodiscard]] std::unique_ptr<Tool> makeSelectedTiesTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeSheetViewTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeRegionTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeRevisionCloudTool();
[[nodiscard]] std::unique_ptr<Tool> makeDonutTool();
[[nodiscard]] std::unique_ptr<Tool> makeMultilineTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeWipeoutTool();
[[nodiscard]] std::unique_ptr<Tool> makeBoundaryTool();
[[nodiscard]] std::unique_ptr<Tool> makePickDirectionTool();
[[nodiscard]] std::unique_ptr<Tool> makePickTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeInquiryTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeDivideTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeClipTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeImageSettingsTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeLeaderLinesTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeAlignImageTool();
[[nodiscard]] std::unique_ptr<Tool> makeSlopeTool();
[[nodiscard]] std::unique_ptr<Tool> makeOpeningTool();
[[nodiscard]] std::unique_ptr<Tool> makeObjectSnapTool();
[[nodiscard]] std::unique_ptr<Tool> makeMeasureGeometryTool();
[[nodiscard]] std::unique_ptr<Tool> makeQuickMeasureTool();
[[nodiscard]] std::unique_ptr<Tool> makeDrawOrderTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeLayerTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeLayerContentTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeConstructionLineTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makePolylineEditTool();
[[nodiscard]] std::unique_ptr<Tool> makeSplineEditTool();
[[nodiscard]] std::unique_ptr<Tool> makeSelectedObjectsTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeGroupTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeAlignObjectsTool();
[[nodiscard]] std::unique_ptr<Tool> makeAlignTextsTool();
[[nodiscard]] std::unique_ptr<Tool> makeObjectVisibilityTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeSelectTouchingTool();
[[nodiscard]] std::unique_ptr<Tool> makeSolidTool();
[[nodiscard]] std::unique_ptr<Tool> makeChangeSpaceTool();
[[nodiscard]] std::unique_ptr<Tool> makeStretchTool();
[[nodiscard]] std::unique_ptr<Tool> makeMatchTool();
[[nodiscard]] std::unique_ptr<Tool> makeArrayTool(ToolKind kind);
[[nodiscard]] std::unique_ptr<Tool> makeClipboardTool(ToolKind kind);

/// What a dimension or a measurement can be taken from: a straight piece or a round one.
using Measurable =
    std::variant<std::monostate, core::geometry::LineSegment, core::geometry::Circle, core::geometry::Arc>;
/// The object, or the piece of a polyline or region, nearest to `point`.
[[nodiscard]] Measurable measurableAt(const core::model::EntityGeometry& geometry, const core::geometry::Vec2& point);

/// Previews of large selections show only so many shapes, to follow the mouse.
inline constexpr std::size_t kMaxGhosts = 2000;

/// As the drawing shows it.
[[nodiscard]] inline std::string shownLength(const core::model::Document& document, double value) {
    return core::model::formatLength(document.units(), value);
}

/// "12.3456"-style badge text, as shown next to the rubber band.
[[nodiscard]] inline std::string fixed(double value, int decimals) {
    return std::format("{:.{}f}", value, decimals);
}

/// A dashed rectangle.
/// `level` turns the box around 0,0.
inline void addFrame(ToolPreview& preview, const core::geometry::BoundingBox& box, core::geometry::Angle level = {}) {
    core::geometry::Polyline frame;
    frame.closed = true;
    frame.vertices = {box.min, core::geometry::Vec2{box.max.x, box.min.y}, box.max, core::geometry::Vec2{box.min.x, box.max.y}};
    if (level.radians() != 0.0) {
        for (auto& vertex : frame.vertices) {
            vertex.position = vertex.position.rotated(level);
        }
    }
    preview.shapes.push_back(PreviewShape{std::move(frame), PreviewStyle::Guide});
}

/// The objects `ids` as changed(object) would make them, and the dimensions and
/// hatches that follow them.
void addChanged(
    ToolPreview& preview,
    const core::model::Document& document,
    std::span<const core::model::EntityId> ids,
    const std::function<core::model::EntityGeometry(const core::model::Entity&)>& changed
);

inline void addGuide(ToolPreview& preview, const core::geometry::Vec2& a, const core::geometry::Vec2& b) {
    preview.shapes.push_back(PreviewShape{core::geometry::LineSegment{a, b}, PreviewStyle::Guide});
}

/// The point `distance` from `base` towards `cursor` (along +X if they coincide).
[[nodiscard]] core::geometry::Vec2 pointTowards(
    const core::geometry::Vec2& base,
    const core::geometry::Vec2& cursor,
    double distance
) noexcept;

/// Badges with the length and the angle from `base` to `target`; both can be typed.
void addPolarFields(
    ToolPreview& out, const core::model::Document& document, const core::geometry::Vec2& base,
    const core::geometry::Vec2& target
);

} // namespace microcad::tools::detail
