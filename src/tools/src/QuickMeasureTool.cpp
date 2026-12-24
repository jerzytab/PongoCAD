// MEASUREGEOM Szybki: the sizes of what surrounds the cursor, as AutoCAD shows
// them: how far it is across and up between the nearest lines, how long those
// lines are and at what angles they meet.

#include "BuiltinTools.hpp"

#include <microcad/core/geometry/Region.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/EditGeometry.hpp>
#include <microcad/core/model/HatchBoundary.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using Kind = PreviewMeasure::Kind;

/// Blocks of more parts are passed over: all this follows the mouse.
constexpr std::size_t kMostParts = 5'000;

/// Calls f(geometry) for the visible curves whose boxes reach into `box`, also
/// those in blocks.
template <typename F>
void forEachCurve(const model::Document& document, const geo::BoundingBox& box, const F& f) {
    const auto isShown = [&](const model::Entity& entity) {
        const auto* layer = document.findLayer(entity.layerId);
        return layer == nullptr || (layer->visible && !layer->frozen);
    };
    const auto isCurve = [](const model::EntityGeometry& g) {
        return std::holds_alternative<geo::LineSegment>(g) || std::holds_alternative<geo::Polyline>(g)
            || std::holds_alternative<geo::Circle>(g) || std::holds_alternative<geo::Arc>(g)
            || std::holds_alternative<geo::Ellipse>(g) || std::holds_alternative<geo::Spline>(g)
            || std::holds_alternative<geo::Region>(g) || std::holds_alternative<geo::ConstructionLine>(g)
            || std::holds_alternative<model::Multiline>(g);
    };
    for (const auto* entity : document.queryEntities(box)) {
        if (!isShown(*entity)) {
            continue;
        }
        if (const auto* insert = std::get_if<model::Insert>(&entity->geometry)) {
            if (insert->block->partCount <= kMostParts) {
                const auto parts = model::clippedPartsNear(*entity, box);
                for (std::size_t i = 0; i < parts.entities.size(); ++i) {
                    const auto& part = parts.entities[i];
                    if (isShown(part) && isCurve(part.geometry) && model::searchBounds(part.geometry).intersects(box)) {
                        f(part.geometry, [&](const geo::Vec2& p) { return parts.shows(parts.clipOf[i], p); });
                    }
                }
            }
        } else if (isCurve(entity->geometry)) {
            f(entity->geometry, [](const geo::Vec2&) { return true; });
        }
    }
}

/// The straight or round piece that was hit; neither for other curves.
struct Hit {
    double at{};
    Measurable piece{};
};

/// The nearest curves on both sides of a point, along X or along Y.
class Ray {
public:
    Ray(const geo::Vec2& from, bool upright) : from_{from}, upright_{upright} {}

    [[nodiscard]] geo::BoundingBox box() const {
        constexpr double kFar = 1e15;
        const geo::Vec2 reach = upright_ ? geo::Vec2{0.0, kFar} : geo::Vec2{kFar, 0.0};
        return {from_ - reach, from_ + reach};
    }

    /// `shows` tells which points of the curve can be seen.
    void take(const model::EntityGeometry& geometry, std::function<bool(const geo::Vec2&)> shows) {
        shows_ = std::move(shows);
        take(geometry);
    }

    void take(const model::EntityGeometry& geometry) {
        if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
            segment(*line);
        } else if (const auto* polyline = std::get_if<geo::Polyline>(&geometry)) {
            chain(*polyline);
        } else if (const auto* region = std::get_if<geo::Region>(&geometry)) {
            std::ranges::for_each(region->loops, [this](const auto& loop) { chain(loop); });
        } else if (std::holds_alternative<model::Multiline>(geometry)) {
            std::ranges::for_each(model::explodeGeometry(geometry), [this](const auto& piece) { take(piece); });
        } else if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
            round(*circle, *circle, [](geo::Angle) { return true; });
        } else if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
            round({arc->center, arc->radius}, *arc, [arc](geo::Angle angle) { return arc->containsAngle(angle); });
        } else if (const auto* endless = std::get_if<geo::ConstructionLine>(&geometry)) {
            if (const double across = component(endless->direction, !upright_); std::abs(across) > 1e-12) {
                const double along = (component(from_, !upright_) - component(endless->base, !upright_)) / across;
                if (!endless->ray || along >= 0.0) {
                    offer(component(endless->pointAt(along), upright_), {});
                }
            }
        } else {
            const auto bounds = model::searchBounds(geometry);
            auto start = from_;
            auto end = from_;
            const double room = 1.0 + bounds.width() + bounds.height();
            (upright_ ? start.y : start.x) = component(bounds.min, upright_) - room;
            (upright_ ? end.y : end.x) = component(bounds.max, upright_) + room;
            for (const auto& p : model::intersectGeometries(geo::LineSegment{start, end}, geometry)) {
                offer(component(p, upright_), {});
            }
        }
    }

    [[nodiscard]] const std::optional<Hit>& before() const noexcept { return before_; }
    [[nodiscard]] const std::optional<Hit>& after() const noexcept { return after_; }
    [[nodiscard]] geo::Vec2 pointAt(double at) const noexcept {
        return upright_ ? geo::Vec2{from_.x, at} : geo::Vec2{at, from_.y};
    }

private:
    static double component(const geo::Vec2& p, bool y) noexcept { return y ? p.y : p.x; }

    void offer(double at, const Measurable& piece) {
        const double here = component(from_, upright_);
        auto& side = at < here ? before_ : after_;
        if ((!side || std::abs(at - here) < std::abs(side->at - here)) && shows_(pointAt(at))) {
            side = Hit{at, piece};
        }
    }

    void segment(const geo::LineSegment& line) {
        const double level = component(from_, !upright_);
        const double a = component(line.start, !upright_) - level;
        const double b = component(line.end, !upright_) - level;
        if (a * b <= 0.0 && std::abs(a - b) > 0.0) { // one along the ray is not across it
            offer(component(line.pointAt(a / (a - b)), upright_), line);
        }
    }

    void round(const geo::Circle& circle, const Measurable& piece, const auto& contains) {
        const double off = component(from_, !upright_) - component(circle.center, !upright_);
        if (std::abs(off) > circle.radius) {
            return;
        }
        const double half = std::sqrt(circle.radius * circle.radius - off * off);
        for (const double at : {component(circle.center, upright_) - half, component(circle.center, upright_) + half}) {
            if (contains((pointAt(at) - circle.center).angle())) {
                offer(at, piece);
            }
        }
    }

    void chain(const geo::Polyline& line) {
        const auto& vertices = line.vertices;
        const std::size_t count = line.closed ? vertices.size() : vertices.size() - std::min<std::size_t>(vertices.size(), 1);
        for (std::size_t i = 0; i < count; ++i) {
            const auto& a = vertices[i];
            const auto& b = vertices[(i + 1) % vertices.size()];
            if (const auto arc = geo::bulgeToArc(a.position, b.position, a.bulge)) {
                take(*arc);
            } else {
                segment({a.position, b.position});
            }
        }
    }

    geo::Vec2 from_;
    bool upright_;
    std::optional<Hit> before_;
    std::optional<Hit> after_;
    std::function<bool(const geo::Vec2&)> shows_{};
};

/// Where two edges meet: end to end, or the end of one on the other.
std::optional<geo::Vec2> meeting(const geo::LineSegment& a, const geo::LineSegment& b, double tolerance) {
    for (const auto& [ends, other] : {std::pair{a, b}, std::pair{b, a}}) {
        for (const auto& end : {ends.start, ends.end}) {
            if (other.distanceToPoint(end) <= tolerance) {
                return end;
            }
        }
    }
    return std::nullopt;
}

/// Which way the edge runs from `corner`; towards `near` when it runs both ways.
geo::Vec2 wayFrom(const geo::LineSegment& edge, const geo::Vec2& corner, const geo::Vec2& near, double tolerance) {
    const auto along = edge.direction();
    if (edge.start.distanceTo(corner) <= tolerance) {
        return along;
    }
    if (edge.end.distanceTo(corner) <= tolerance) {
        return -along;
    }
    return (near - corner).dot(along) < 0.0 ? -along : along;
}

class QuickMeasureTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::MeasureGeometry; }
    /// The sizes are of the place pointed at, not of one snapped to.
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        host.prompt(
            "MEASUREGEOM Move the cursor (click in a closed area to get its area) or [Distance (D)/Radius "
            "(R)/Angle (A)/Area (E)/Exit (X)]:");
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto& document = host.document();
        model::HatchBoundary boundary{document, model::CurveDetail::Fine, false};
        area_ = boundary.around(point);
        if (area_) {
            const geo::Region region{*area_};
            areaText_ = msg(
                "Area = {}, perimeter = {}", model::formatArea(document.units(), region.area()),
                shownLength(document, region.perimeter())
            );
            areaRevision_ = document.revision();
            host.prompt(areaText_);
        } else {
            host.prompt("MEASUREGEOM No closed area was found around this point.");
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        // The area that was clicked, until the cursor leaves it.
        if (area_ && (areaRevision_ != document.revision() || !geo::isInsideLoops(*area_, target))) {
            area_.reset();
        }
        if (area_) {
            for (const auto& loop : *area_) {
                out.shapes.push_back({loop, PreviewStyle::Ghost});
            }
            out.labels.push_back({target, 18.0, 22.0, areaText_.shown(), true});
        }

        const auto length = [&](double value) { return model::formatLength(document.units(), value, model::Zeros::Trim); };
        std::vector<geo::LineSegment> edges;
        std::vector<geo::Circle> rounds;
        for (const bool upright : {true, false}) {
            Ray ray{target, upright};
            forEachCurve(document, ray.box(), [&](const auto& geometry, const auto& shows) { ray.take(geometry, shows); });
            if (ray.before() && ray.after()) {
                const double size = ray.after()->at - ray.before()->at;
                if (size > geo::kDefaultEps) {
                    out.measures.push_back(
                        {Kind::Distance, ray.pointAt(ray.before()->at), ray.pointAt(ray.after()->at), {}, length(size)}
                    );
                }
            }
            for (const auto& hit : {ray.before(), ray.after()}) {
                if (!hit) {
                    continue;
                }
                if (const auto* edge = std::get_if<geo::LineSegment>(&hit->piece)) {
                    if (std::ranges::none_of(edges, [&](const auto& e) { return sameEdge(e, *edge); })) {
                        edges.push_back(*edge);
                    }
                    continue;
                }
                const auto* circle = std::get_if<geo::Circle>(&hit->piece);
                const auto* arc = std::get_if<geo::Arc>(&hit->piece);
                if (circle == nullptr && arc == nullptr) {
                    continue;
                }
                const geo::Circle whole = circle != nullptr ? *circle : geo::Circle{arc->center, arc->radius};
                if (std::ranges::none_of(rounds, [&](const auto& r) {
                        return geo::areClose(r.center, whole.center) && geo::isClose(r.radius, whole.radius);
                    })) {
                    rounds.push_back(whole);
                    const auto on = circle != nullptr ? whole.center + geo::Vec2::fromPolar(whole.radius, geo::Angle::fromDegrees(45))
                                                      : arc->midPoint();
                    out.measures.push_back({Kind::Radius, whole.center, on, {}, "R " + length(whole.radius)});
                }
            }
        }
        for (const auto& edge : edges) {
            out.measures.push_back({Kind::Edge, edge.start, edge.end, target, length(edge.length())});
        }
        for (std::size_t i = 0; i < edges.size(); ++i) {
            for (std::size_t j = i + 1; j < edges.size(); ++j) {
                addCorner(out, document, edges[i], edges[j], target);
            }
        }
        return out;
    }

private:
    static bool sameEdge(const geo::LineSegment& a, const geo::LineSegment& b) {
        return (geo::areClose(a.start, b.start) && geo::areClose(a.end, b.end))
            || (geo::areClose(a.start, b.end) && geo::areClose(a.end, b.start));
    }

    static void addCorner(
        ToolPreview& out, const model::Document& document, const geo::LineSegment& a, const geo::LineSegment& b,
        const geo::Vec2& target
    ) {
        const double tolerance = 1e-6 * std::max(a.length(), b.length());
        const auto corner = meeting(a, b, tolerance);
        if (!corner) {
            return;
        }
        auto first = wayFrom(a, *corner, target, tolerance);
        auto second = wayFrom(b, *corner, target, tolerance);
        double angle = std::atan2(std::abs(first.cross(second)), first.dot(second));
        if (angle < 1e-6 || geo::kPi - angle < 1e-6) {
            return; // one runs on as the other
        }
        if (std::abs(angle - geo::kHalfPi) < 1e-6) {
            out.measures.push_back({Kind::RightAngle, *corner, first, second, {}});
            return;
        }
        // Where a line runs on beyond the corner, the sharp angle is shown.
        if (angle > geo::kHalfPi) {
            const double step = 1e-3 * std::min(a.length(), b.length());
            for (auto* way : {&first, &second}) {
                if (isLineAt(document, *corner - *way * step, step)) {
                    *way = -*way;
                    angle = geo::kPi - angle;
                    break;
                }
            }
        }
        out.measures.push_back(
            {Kind::Angle, *corner, first, second, model::formatSpan(document.units(), angle, model::Zeros::Trim)}
        );
    }

    /// Is there a curve at the point? `scale` tells what is close.
    static bool isLineAt(const model::Document& document, const geo::Vec2& point, double scale) {
        bool found = false;
        forEachCurve(document, geo::BoundingBox{point, point}.inflated(1e-3 * scale), [&](const model::EntityGeometry& geometry, const auto& shows) {
            found = found || (shows(point) && std::visit([&](const auto& g) { return g.distanceToPoint(point); }, geometry) <= 1e-3 * scale);
        });
        return found;
    }

    mutable std::optional<std::vector<geo::Polyline>> area_;
    std::uint64_t areaRevision_{0};
    Message areaText_;
};

} // namespace

std::unique_ptr<Tool> makeQuickMeasureTool() {
    return std::make_unique<QuickMeasureTool>();
}

} // namespace microcad::tools::detail
