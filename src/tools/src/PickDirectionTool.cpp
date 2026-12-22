// Two points that show where angle 0 points, for the dialog of JEDN.

#include "BuiltinTools.hpp"

#include <microcad/core/geometry/Tolerance.hpp>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;

class PickDirectionTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::PickDirection; }

    void start(ToolHost& host) override {
        host.settings().pickedDirection.reset();
        host.prompt("JEDN Określ pierwszy punkt kierunku kąta 0:");
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (points_.empty()) {
            points_.push_back(point);
            host.prompt("JEDN Określ drugi punkt kierunku kąta 0:");
        } else if (!geo::areClose(points_.front(), point)) {
            host.settings().pickedDirection = (point - points_.front()).angle().normalizedTwoPi().radians();
            markFinished();
        }
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& /*document*/,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (!points_.empty()) {
            out.shapes.push_back({geo::LineSegment{points_.front(), target}, PreviewStyle::Guide});
        }
        return out;
    }
};

} // namespace

std::unique_ptr<Tool> makePickDirectionTool() {
    return std::make_unique<PickDirectionTool>();
}

} // namespace microcad::tools::detail
