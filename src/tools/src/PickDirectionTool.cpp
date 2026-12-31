// What dialogs ask to show in the drawing: a direction, a point, objects.

#include "BuiltinTools.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>

#include <utility>

namespace pongocad::tools::detail {

namespace {

namespace geo = core::geometry;

class PickDirectionTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::PickDirection; }

    void start(ToolHost& host) override {
        host.settings().pickedDirection.reset();
        host.prompt("UNITS Specify the first point of the direction of angle 0:");
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (points_.empty()) {
            points_.push_back(point);
            host.prompt("UNITS Specify the second point of the direction of angle 0:");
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

class PickPointTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::PickPoint; }

    void start(ToolHost& host) override {
        host.settings().pickedPoint.reset();
        image_ = std::exchange(host.settings().pickImage, std::nullopt);
        if (const auto from = std::exchange(host.settings().pickFrom, std::nullopt)) {
            points_.push_back(*from);
        }
        host.prompt(host.settings().pickPrompt);
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        host.settings().pickedPoint = point;
        markFinished();
    }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& /*document*/,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (!points_.empty()) {
            out.shapes.push_back({geo::LineSegment{points_.front(), target}, PreviewStyle::Guide});
        }
        if (image_) {
            auto image = *image_;
            image.position = target;
            out.shapes.push_back({std::move(image), PreviewStyle::Ghost});
        }
        return out;
    }

private:
    std::optional<core::model::RasterImage> image_{};
};

/// The selecting itself is done by the canvas, before the tool starts.
class PickObjectsTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::PickObjects; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }

    void start(ToolHost& host) override {
        host.settings().objectsPicked = true;
        markFinished();
    }

    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override {}

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& /*document*/,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& /*target*/
    ) const override {
        return {};
    }
};

} // namespace

std::unique_ptr<Tool> makePickTool(ToolKind kind) {
    if (kind == ToolKind::PickPoint) {
        return std::make_unique<PickPointTool>();
    }
    return std::make_unique<PickObjectsTool>();
}

std::unique_ptr<Tool> makePickDirectionTool() {
    return std::make_unique<PickDirectionTool>();
}

} // namespace pongocad::tools::detail
