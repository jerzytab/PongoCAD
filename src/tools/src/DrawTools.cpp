// Tools that create new geometry: LINIA, PLINIA, PROSTOKĄT, WIELOBOK, OKRĄG, ŁUK.

#include "BuiltinTools.hpp"

#include <opencad2d/core/commands/Command.hpp>
#include <opencad2d/core/geometry/Primitives.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>

#include <cmath>
#include <utility>

namespace opencad2d::tools::detail {

namespace geo = core::geometry;

geo::Vec2 pointTowards(const geo::Vec2& base, const geo::Vec2& cursor, double distance) noexcept {
    auto dir = (cursor - base).normalized();
    if (geo::isZero(dir.lengthSquared())) {
        dir = geo::Vec2{1.0, 0.0};
    }
    return base + dir * distance;
}

namespace {

constexpr int kPolygonSides = 6;

void addEntity(ToolHost& host, core::model::EntityGeometry geometry, const char* description) {
    host.execute(std::make_unique<core::commands::AddEntityCommand>(std::move(geometry), description));
}

geo::Polyline polylineThrough(std::span<const geo::Vec2> points, bool closed) {
    geo::Polyline poly;
    poly.closed = closed;
    poly.vertices.reserve(points.size());
    for (const auto& pt : points) {
        poly.vertices.emplace_back(pt, 0.0);
    }
    return poly;
}

/// Shared ending of the one-shot tools (rectangle, circle, ...).
class SingleShotTool : public Tool {
protected:
    void done(ToolHost& host) {
        host.prompt("Polecenie:");
        markFinished();
    }
};

class LineTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Line; }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (const auto last = lastPoint(); last && !geo::areClose(*last, point)) {
            addEntity(host, geo::LineSegment{*last, point}, "LINIA");
        }
        points_.push_back(point);
        host.prompt("Określ następny punkt lub [Enter/Esc aby zakończyć]:");
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        const auto last = lastPoint();
        if (!last || value <= geo::kDefaultEps) {
            return false;
        }
        onPoint(host, pointTowards(*last, cursor, value));
        return true;
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& /*document*/,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        const auto last = lastPoint();
        if (!last) {
            return out;
        }
        out.shapes.push_back(PreviewShape{geo::LineSegment{*last, target}, PreviewStyle::Rubber});
        out.labels.push_back(PreviewLabel{geo::midpoint(*last, target), 10.0, -24.0, fixed(last->distanceTo(target), 4), true});
        const double degrees = (target - *last).angle().normalizedTwoPi().degrees();
        out.labels.push_back(PreviewLabel{target, 18.0, -24.0, fixed(degrees, 1) + "°", false});
        return out;
    }
};

class PolylineTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Polyline; }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        points_.push_back(point);
        host.prompt("Określ następny punkt lub [Zamknij (Z)/Zakończ (Enter)]:");
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        const auto last = lastPoint();
        if (!last || value <= geo::kDefaultEps) {
            return false;
        }
        onPoint(host, pointTowards(*last, cursor, value));
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if ((keyword != "Z" && keyword != "C") || points_.size() < 3) {
            return false;
        }
        addEntity(host, polylineThrough(points_, true), "PLINIA");
        host.prompt("Polecenie: <PLINIA zamknięta>");
        markFinished();
        return true;
    }

    void finish(ToolHost& host) override {
        if (points_.size() < 2) {
            Tool::finish(host);
            return;
        }
        addEntity(host, polylineThrough(points_, false), "PLINIA");
        host.prompt("Polecenie: <PLINIA zakończona>");
        markFinished();
    }

    /// Esc keeps what was drawn so far, like Enter.
    void cancel(ToolHost& host) override {
        if (points_.size() >= 2) {
            finish(host);
        } else {
            Tool::cancel(host);
        }
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& /*document*/,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        const auto last = lastPoint();
        if (!last) {
            return out;
        }
        for (std::size_t i = 0; i + 1 < points_.size(); ++i) {
            out.shapes.push_back(PreviewShape{geo::LineSegment{points_[i], points_[i + 1]}, PreviewStyle::Rubber});
        }
        out.shapes.push_back(PreviewShape{geo::LineSegment{*last, target}, PreviewStyle::Rubber});
        out.labels.push_back(PreviewLabel{geo::midpoint(*last, target), 10.0, -24.0, fixed(last->distanceTo(target), 4), true});
        return out;
    }
};

class RectangleTool final : public SingleShotTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Rectangle; }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (points_.empty()) {
            points_.push_back(point);
            host.prompt("Określ drugi narożnik lub wpisz wymiary [szerokość,wysokość]:");
            return;
        }
        const auto cornerA = points_.front();
        if (!geo::areClose(cornerA, point)) {
            addEntity(host, geo::Polyline::makeRectangle(cornerA, point), "PROSTOKĄT");
        }
        done(host);
    }

    /// "w,h" after the first corner means the opposite corner's offset.
    [[nodiscard]] bool treatsPairAsRelative() const noexcept override { return !points_.empty(); }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& /*document*/,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        const auto p1 = points_.front();
        out.shapes.push_back(PreviewShape{geo::Polyline::makeRectangle(p1, target), PreviewStyle::Rubber});
        addGuide(out, p1, target);
        out.labels.push_back(PreviewLabel{
            geo::Vec2{(p1.x + target.x) * 0.5, std::max(p1.y, target.y)},
            -28.0, -24.0, fixed(std::abs(target.x - p1.x), 4), true
        });
        out.labels.push_back(PreviewLabel{
            geo::Vec2{std::max(p1.x, target.x), (p1.y + target.y) * 0.5},
            8.0, -10.0, fixed(std::abs(target.y - p1.y), 4), false
        });
        return out;
    }
};

class PolygonTool final : public SingleShotTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Polygon; }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (points_.empty()) {
            points_.push_back(point);
            host.prompt("Określ promień wieloboku:");
            return;
        }
        const auto center = points_.front();
        const double radius = center.distanceTo(point);
        if (radius > geo::kDefaultEps) {
            commit(host, center, radius, (point - center).angle());
        }
        done(host);
    }

    /// Typed radius; the cursor still sets the rotation.
    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (points_.empty() || value <= geo::kDefaultEps) {
            return false;
        }
        const auto center = points_.front();
        commit(host, center, value, (cursor - center).angle());
        done(host);
        return true;
    }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& /*document*/,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        const auto center = points_.front();
        const double radius = center.distanceTo(target);
        if (radius <= geo::kDefaultEps) {
            return out;
        }
        out.shapes.push_back(PreviewShape{
            geo::Polyline::makeRegularPolygon(center, radius, kPolygonSides, (target - center).angle(), true),
            PreviewStyle::Rubber
        });
        addGuide(out, center, target);
        out.labels.push_back(PreviewLabel{geo::midpoint(center, target), 8.0, -22.0, "R = " + fixed(radius, 4), true});
        return out;
    }

private:
    static void commit(ToolHost& host, const geo::Vec2& center, double radius, geo::Angle rotation) {
        addEntity(host, geo::Polyline::makeRegularPolygon(center, radius, kPolygonSides, rotation, true), "WIELOBOK");
    }
};

class CircleTool final : public SingleShotTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Circle; }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (points_.empty()) {
            points_.push_back(point);
            host.prompt("Określ promień okręgu:");
            return;
        }
        const auto center = points_.front();
        const double radius = center.distanceTo(point);
        if (radius > geo::kDefaultEps) {
            addEntity(host, geo::Circle{center, radius}, "OKRĄG");
        }
        done(host);
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (points_.empty() || value <= geo::kDefaultEps) {
            return false;
        }
        addEntity(host, geo::Circle{points_.front(), value}, "OKRĄG");
        done(host);
        return true;
    }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& /*document*/,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        const auto center = points_.front();
        const double radius = center.distanceTo(target);
        if (radius <= geo::kDefaultEps) {
            return out;
        }
        out.shapes.push_back(PreviewShape{geo::Circle{center, radius}, PreviewStyle::Rubber});
        addGuide(out, center, target);
        out.labels.push_back(PreviewLabel{geo::midpoint(center, target), 8.0, -22.0, fixed(radius, 4), true});
        return out;
    }
};

/// Three-point arc: start, a point on the arc, end.
class ArcTool final : public SingleShotTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Arc; }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        points_.push_back(point);
        if (points_.size() == 1) {
            host.prompt("Określ drugi punkt łuku:");
        } else if (points_.size() == 2) {
            host.prompt("Określ punkt końcowy łuku:");
        } else {
            if (auto arc = geo::Arc::fromThreePoints(points_[0], points_[1], points_[2])) {
                addEntity(host, *arc, "ŁUK");
            }
            done(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& /*document*/,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.size() == 1) {
            addGuide(out, points_[0], target);
        } else if (points_.size() == 2) {
            addGuide(out, points_[0], points_[1]);
            if (auto arc = geo::Arc::fromThreePoints(points_[0], points_[1], target)) {
                out.shapes.push_back(PreviewShape{*arc, PreviewStyle::Rubber});
            } else {
                out.shapes.push_back(PreviewShape{geo::LineSegment{points_[1], target}, PreviewStyle::Rubber});
            }
        }
        return out;
    }
};

} // namespace

std::unique_ptr<Tool> makeDrawTool(ToolKind kind) {
    switch (kind) {
        case ToolKind::Line:
            return std::make_unique<LineTool>();
        case ToolKind::Polyline:
            return std::make_unique<PolylineTool>();
        case ToolKind::Rectangle:
            return std::make_unique<RectangleTool>();
        case ToolKind::Polygon:
            return std::make_unique<PolygonTool>();
        case ToolKind::Circle:
            return std::make_unique<CircleTool>();
        case ToolKind::Arc:
            return std::make_unique<ArcTool>();
        default:
            return nullptr;
    }
}

} // namespace opencad2d::tools::detail
