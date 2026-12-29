// SOLID: filled triangles and quadrilaterals, one after another.

#include "BuiltinTools.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Hatch.hpp>

#include <optional>
#include <utility>

namespace pongocad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

/// As in AutoCAD, the third point lies across from the second and the fourth
/// across from the first, so the last two are a side of the next one.
class SolidTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Solid; }
    void start(ToolHost& host) override { ask(host); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        points_.push_back(point);
        if (points_.size() == 4) {
            add(host, point);
            points_.erase(points_.begin(), points_.begin() + 2); // the next one begins at this side
        }
        ask(host);
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (points_.empty() || value <= 0.0) {
            return false;
        }
        onPoint(host, pointTowards(points_.back(), cursor, value));
        return true;
    }

    /// Enter instead of the fourth point makes a triangle.
    void finish(ToolHost& host) override {
        if (points_.size() == 3) {
            add(host, points_.back());
        }
        Tool::finish(host);
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        return points_.empty() ? std::nullopt : std::optional{points_.back()};
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& /*document*/, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.size() == 1) {
            out.shapes.push_back({geo::LineSegment{points_[0], target}, PreviewStyle::Rubber});
        } else if (points_.size() >= 2) {
            if (const auto area = filled(points_.size() == 3 ? points_[2] : target, target)) {
                for (const auto& loop : area->loops) {
                    out.shapes.push_back({loop, PreviewStyle::Rubber});
                }
            }
        }
        return out;
    }

private:
    [[nodiscard]] std::optional<geo::Hatch> filled(const geo::Vec2& third, const geo::Vec2& fourth) const {
        return geo::solidFill({points_[0], points_[1], third, fourth});
    }

    void add(ToolHost& host, const geo::Vec2& fourth) const {
        if (auto area = filled(points_[2], fourth)) {
            host.execute(std::make_unique<core::commands::AddEntityCommand>(std::move(*area), "SOLID"));
        } else {
            host.prompt("SOLID These points enclose no area.");
        }
    }

    void ask(ToolHost& host) const {
        switch (points_.size()) {
            case 0: host.prompt("SOLID Specify the first point:"); break;
            case 1: host.prompt("SOLID Specify the second point:"); break;
            case 2: host.prompt("SOLID Specify the third point, across from the second [Enter = done]:"); break;
            default: host.prompt("SOLID Specify the fourth point, across from the first [Enter = triangle]:"); break;
        }
    }

};

} // namespace

std::unique_ptr<Tool> makeSolidTool() {
    return std::make_unique<SolidTool>();
}

} // namespace pongocad::tools::detail
