#include <microcad/core/model/Blend.hpp>

#include <microcad/core/geometry/Ellipse.hpp>
#include <microcad/core/geometry/Primitives.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>
#include <variant>

namespace microcad::core::model {

namespace {

namespace geo = geometry;

/// Where an object could be drawn further.
struct End {
    geo::Vec2 point;
    geo::Vec2 direction;   ///< away from the object, of length 1
    double curvature{0.0}; ///< going that way; positive to the left
};
using Ends = std::array<End, 2>;

std::optional<geo::Vec2> unit(const geo::Vec2& v) {
    const double length = v.length();
    return length > 1e-12 ? std::optional{v / length} : std::nullopt;
}

geo::Vec2 turned(const geo::Vec2& v, double radians) {
    const double c = std::cos(radians);
    const double s = std::sin(radians);
    return {v.x * c - v.y * s, v.x * s + v.y * c};
}

struct Segment {
    End start;
    End end;
};

std::optional<Segment> segmentEnds(const geo::Vec2& from, const geo::Vec2& to, double bulge) {
    const auto along = unit(to - from);
    if (!along) {
        return std::nullopt;
    }
    const double half = 2.0 * std::atan(bulge); // half of the turn
    const double curvature = 2.0 * std::sin(half) / (to - from).length();
    return Segment{{from, turned(*along, -half) * -1.0, -curvature}, {to, turned(*along, half), curvature}};
}

std::optional<Ends> endsOf(const geo::LineSegment& line) {
    const auto ends = segmentEnds(line.start, line.end, 0.0);
    return ends ? std::optional{Ends{ends->start, ends->end}} : std::nullopt;
}

std::optional<Ends> endsOf(const geo::Arc& arc) {
    const geo::Vec2 a{std::cos(arc.startAngle.radians()), std::sin(arc.startAngle.radians())};
    const geo::Vec2 b{std::cos(arc.endAngle.radians()), std::sin(arc.endAngle.radians())};
    const double bend = 1.0 / arc.radius;
    return Ends{
        End{arc.center + a * arc.radius, {a.y, -a.x}, -bend},
        End{arc.center + b * arc.radius, {-b.y, b.x}, bend},
    };
}

std::optional<Ends> endsOf(const geo::Polyline& polyline) {
    const auto& v = polyline.vertices;
    if (polyline.closed || v.size() < 2) {
        return std::nullopt;
    }
    const auto first = segmentEnds(v[0].position, v[1].position, v[0].bulge);
    const auto last = segmentEnds(v[v.size() - 2].position, v.back().position, v[v.size() - 2].bulge);
    return first && last ? std::optional{Ends{first->start, last->end}} : std::nullopt;
}

std::optional<Ends> endsOf(const geo::Spline& spline) {
    if (spline.closed || !spline.isValid() || geo::areClose(spline.startPoint(), spline.endPoint())) {
        return std::nullopt;
    }
    const double from = spline.startParam();
    const double to = spline.endParam();
    const double step = (to - from) * 1e-4;
    const auto bend = [&](double at, double inside) {
        const auto t = unit(spline.tangentAt(at));
        const auto other = unit(spline.tangentAt(inside));
        const double way = (spline.pointAt(inside) - spline.pointAt(at)).length();
        // At the start the curve goes from `at` to `inside`, at the end back.
        return t && other && way > 1e-12 ? t->cross(*other) / way * (inside > at ? 1.0 : -1.0) : 0.0;
    };
    const auto start = unit(spline.tangentAt(from));
    const auto end = unit(spline.tangentAt(to));
    if (!start || !end) {
        return std::nullopt;
    }
    return Ends{
        End{spline.startPoint(), *start * -1.0, -bend(from, from + step)}, End{spline.endPoint(), *end, bend(to, to - step)}
    };
}

std::optional<Ends> endsOf(const geo::Ellipse& ellipse) { return endsOf(geo::Spline::fromEllipse(ellipse)); }

/// Nothing for closed objects and those without ends.
template <typename Other>
std::optional<Ends> endsOf(const Other& /*geometry*/) {
    return std::nullopt;
}

std::optional<End> endNear(const EntityGeometry& geometry, const geo::Vec2& pick) {
    const auto ends = std::visit([](const auto& g) { return endsOf(g); }, geometry);
    if (!ends) {
        return std::nullopt;
    }
    return ((*ends)[1].point - pick).length() < ((*ends)[0].point - pick).length() ? (*ends)[1] : (*ends)[0];
}

/// A single Bezier piece.
geo::Spline bezier(std::vector<geo::Vec2> controls) {
    geo::Spline out;
    out.degree = static_cast<int>(controls.size()) - 1;
    out.knots.assign(controls.size(), 0.0);
    out.knots.insert(out.knots.end(), controls.size(), 1.0);
    out.controls = std::move(controls);
    return out;
}

/// The first three points of a piece of the fifth degree that starts with the
/// direction and the curvature of `end`.
std::array<geo::Vec2, 3> smoothStart(const End& end, double distance) {
    // Next to a tight curve long steps would throw the third point far aside.
    const double bend = std::abs(end.curvature);
    const double step = bend * distance > 4.0 ? 0.8 / bend : distance / 5.0;
    const geo::Vec2 left{-end.direction.y, end.direction.x};
    return {
        end.point, end.point + end.direction * step,
        end.point + end.direction * (2.0 * step) + left * (1.25 * end.curvature * step * step)
    };
}

} // namespace

bool canBlend(const EntityGeometry& geometry) { return endNear(geometry, {}).has_value(); }

std::expected<geo::Spline, EditError> blendCurves(
    const EntityGeometry& first, const geo::Vec2& firstPick, const EntityGeometry& second, const geo::Vec2& secondPick,
    BlendContinuity continuity
) {
    const auto a = endNear(first, firstPick);
    const auto b = endNear(second, secondPick);
    if (!a || !b) {
        return std::unexpected{EditError{"Only open lines, arcs, polylines and curves have ends to join."}};
    }
    const double distance = (b->point - a->point).length();
    if (distance < 1e-9) {
        return std::unexpected{EditError{"These ends already meet."}};
    }
    if (continuity == BlendContinuity::Tangent) {
        const double step = distance / 3.0;
        return bezier({a->point, a->point + a->direction * step, b->point + b->direction * step, b->point});
    }
    const auto from = smoothStart(*a, distance);
    const auto to = smoothStart(*b, distance);
    return bezier({from[0], from[1], from[2], to[2], to[1], to[0]});
}

} // namespace microcad::core::model
