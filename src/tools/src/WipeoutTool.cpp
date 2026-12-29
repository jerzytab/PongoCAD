// WIPEOUT: an area in the colour of the background that hides what is under it.

#include "BuiltinTools.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/HatchBoundary.hpp>

#include <cmath>
#include <optional>
#include <utility>
#include <vector>

namespace pongocad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

class WipeoutTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Wipeout; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return way_ != Way::Object; }

    void start(ToolHost& host) override {
        way_ = host.settings().wipeoutRectangle ? Way::Rectangle : Way::Polygon;
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (way_ == Way::Object) {
            coverObject(host, point);
        } else if (!points_.empty() && geo::areClose(points_.back(), point)) {
            return;
        } else if (way_ == Way::Polygon || points_.empty()) {
            points_.push_back(point);
            ask(host);
        } else {
            add(host, host.document().ucs().rectangle(points_.front(), point));
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (way_ != Way::Polygon || points_.empty() || value <= geo::kDefaultEps) {
            return false;
        }
        onPoint(host, pointTowards(points_.back(), cursor, value));
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (keyword == "U" && way_ == Way::Polygon && !points_.empty()) {
            points_.pop_back();
        } else if (points_.empty() && (keyword == "R" || keyword == "P")) {
            way_ = keyword == "R" ? Way::Rectangle : Way::Polygon;
            host.settings().wipeoutRectangle = keyword == "R";
        } else if (points_.empty() && keyword == "O") {
            way_ = Way::Object;
        } else {
            return false;
        }
        ask(host);
        return true;
    }

    /// Enter closes the polygon.
    void finish(ToolHost& host) override {
        if (way_ == Way::Polygon && points_.size() >= 3) {
            add(host, outlineThrough(points_));
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] bool treatsPairAsRelative() const noexcept override { return way_ == Way::Rectangle && !points_.empty(); }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        return way_ == Way::Polygon && !points_.empty() ? std::optional{points_.back()} : std::nullopt;
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        if (way_ == Way::Rectangle) {
            out.shapes.push_back({document.ucs().rectangle(points_.front(), target), PreviewStyle::Rubber});
        } else {
            auto points = points_;
            points.push_back(target);
            out.shapes.push_back({outlineThrough(points), PreviewStyle::Rubber});
        }
        return out;
    }

private:
    enum class Way { Polygon, Rectangle, Object };

    static geo::Polyline outlineThrough(const std::vector<geo::Vec2>& points) {
        geo::Polyline out;
        out.closed = points.size() > 2;
        for (const auto& point : points) {
            out.vertices.emplace_back(point);
        }
        return out;
    }

    void add(ToolHost& host, geo::Polyline outline) {
        geo::Hatch cover;
        cover.cover = true;
        cover.loops.push_back(std::move(outline));
        if (cover.area() > geo::kDefaultEps) {
            host.execute(std::make_unique<core::commands::AddEntityCommand>(std::move(cover), "WIPEOUT"));
        }
        host.prompt("Command:");
        markFinished();
    }

    /// The object stays, as the frame of the area.
    void coverObject(ToolHost& host, const geo::Vec2& point) {
        const auto id = host.pickEntity(point);
        const auto* entity = id ? host.document().findEntity(*id) : nullptr;
        auto outline = entity != nullptr ? model::boundaryCurve(entity->geometry) : std::nullopt;
        if (!outline || !outline->closed || std::abs(geo::signedArea(*outline)) <= geo::kDefaultEps) {
            host.prompt("WIPEOUT Select a closed polyline, a circle or another closed curve:");
            return;
        }
        for (auto& vertex : outline->vertices) {
            vertex.startWidth = vertex.endWidth = 0.0;
        }
        add(host, std::move(*outline));
    }

    void ask(ToolHost& host) const {
        if (way_ == Way::Object) {
            host.prompt("WIPEOUT Select a closed object or [Rectangular (R)/Polygonal (P)]:");
        } else if (points_.empty()) {
            host.prompt(
                way_ == Way::Polygon ? "WIPEOUT Specify the first point or [Rectangular (R)/Object (O)]:"
                                     : "WIPEOUT Specify the first corner or [Polygonal (P)/Object (O)]:"
            );
        } else if (way_ == Way::Rectangle) {
            host.prompt("WIPEOUT Specify the other corner or type [width,height]:");
        } else {
            host.prompt("WIPEOUT Specify the next point or [Undo (U)] [Enter = close]:");
        }
    }

    Way way_{Way::Polygon};
    std::vector<geo::Vec2> points_;
};

} // namespace

std::unique_ptr<Tool> makeWipeoutTool() {
    return std::make_unique<WipeoutTool>();
}

} // namespace pongocad::tools::detail
