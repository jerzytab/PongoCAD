#include <pongocad/core/snap/TouchingCircle.hpp>

#include <pongocad/core/geometry/Intersections.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <variant>
#include <vector>

namespace pongocad::core::snap {

namespace geo = geometry;
using geo::Vec2;

namespace {

/// Where the circle touches the curve; nullopt when it does not.
std::optional<Vec2> touchPoint(const geo::Circle& circle, const HeldCurve& curve) {
    const double tolerance = 1e-7 * (1.0 + circle.radius);
    const auto touches = [&](const Vec2& p) { return std::abs(p.distanceTo(circle.center) - circle.radius) <= tolerance; };
    if (const auto* line = std::get_if<geo::LineSegment>(&curve.shape)) {
        const auto along = line->direction();
        const auto foot = line->start + along * (circle.center - line->start).dot(along);
        return touches(foot) ? std::optional{foot} : std::nullopt;
    }
    const auto& other = std::get<geo::Circle>(curve.shape);
    const auto between = circle.center - other.center;
    if (geo::isZero(between.length())) {
        return std::nullopt; // around the same centre: nowhere or everywhere
    }
    const auto reach = between.normalized() * other.radius;
    for (const auto& p : {other.center + reach, other.center - reach}) {
        if (touches(p)) {
            return p;
        }
    }
    return std::nullopt;
}

/// The best one offered so far.
class Nearest {
public:
    explicit Nearest(std::initializer_list<const HeldCurve*> curves) : curves_{curves} {}

    void offer(const geo::Circle& circle) {
        if (!std::isfinite(circle.radius) || circle.radius <= geo::kDefaultEps) {
            return;
        }
        double away = 0.0;
        for (const auto* curve : curves_) {
            const auto touch = touchPoint(circle, *curve);
            if (!touch) {
                return;
            }
            away += touch->distanceTo(curve->at);
        }
        if (away < away_) {
            away_ = away;
            found_ = circle;
        }
    }
    [[nodiscard]] const std::optional<geo::Circle>& found() const noexcept { return found_; }

private:
    std::vector<const HeldCurve*> curves_;
    double away_{std::numeric_limits<double>::infinity()};
    std::optional<geo::Circle> found_{};
};

/// Where centres of circles of this radius that touch the curve lie.
std::vector<HeldCurve> centresAround(const HeldCurve& curve, double radius) {
    std::vector<HeldCurve> out;
    if (const auto* line = std::get_if<geo::LineSegment>(&curve.shape)) {
        const auto along = line->direction();
        for (const double side : {radius, -radius}) {
            const Vec2 aside{-along.y * side, along.x * side};
            out.push_back({.shape = geo::LineSegment{line->start + aside, line->end + aside}});
        }
        return out;
    }
    const auto& circle = std::get<geo::Circle>(curve.shape);
    out.push_back({.shape = geo::Circle{circle.center, circle.radius + radius}});
    if (const double inner = std::abs(circle.radius - radius); inner > geo::kDefaultEps) {
        out.push_back({.shape = geo::Circle{circle.center, inner}});
    }
    return out;
}

std::vector<Vec2> crossings(const HeldCurve& a, const HeldCurve& b) {
    const auto* lineA = std::get_if<geo::LineSegment>(&a.shape);
    const auto* lineB = std::get_if<geo::LineSegment>(&b.shape);
    if (lineA != nullptr && lineB != nullptr) {
        const auto p = geo::intersectInfiniteLines(lineA->start, lineA->end, lineB->start, lineB->end);
        return p ? std::vector{*p} : std::vector<Vec2>{};
    }
    if (lineA == nullptr && lineB == nullptr) {
        return geo::intersectCircleCircle(std::get<geo::Circle>(a.shape), std::get<geo::Circle>(b.shape));
    }
    const auto& line = lineA != nullptr ? *lineA : *lineB;
    return geo::intersectLineCircle(line.start, line.end, std::get<geo::Circle>((lineA != nullptr ? b : a).shape));
}

/// A centre x, y and a radius r taken together.
struct Triple {
    double x{0.0};
    double y{0.0};
    double r{0.0};
    [[nodiscard]] double dot(const Triple& o) const { return x * o.x + y * o.y + r * o.r; }
    [[nodiscard]] Triple cross(const Triple& o) const { return {y * o.r - r * o.y, r * o.x - x * o.r, x * o.y - y * o.x}; }
    [[nodiscard]] Triple times(double k) const { return {x * k, y * k, r * k}; }
    [[nodiscard]] Triple plus(const Triple& o) const { return {x + o.x, y + o.y, r + o.r}; }
    [[nodiscard]] double length() const { return std::sqrt(dot(*this)); }
};

/// normal . (x, y, r) = value, with a normal of length 1.
struct Plane {
    Triple normal;
    double value{0.0};
};

std::optional<Plane> plane(const Triple& normal, double value) {
    const double length = normal.length();
    return length > 1e-12 ? std::optional{Plane{normal.times(1.0 / length), value / length}} : std::nullopt;
}

/// (x - c.x)^2 + (y - c.y)^2 = (r + radius)^2; a negative radius means that one
/// of the circles is inside the other.
struct Cone {
    Vec2 center;
    double radius{0.0};
};

/// Circles on both planes and on the third surface.
void offerCommon(Nearest& nearest, const Vec2& origin, const Plane& a, const Plane& b, const std::variant<Plane, Cone>& third) {
    const auto way = a.normal.cross(b.normal); // of the line common to both
    const double square = way.dot(way);
    if (square < 1e-18) {
        return;
    }
    const auto from = b.normal.cross(way).times(a.value / square).plus(way.cross(a.normal).times(b.value / square));
    const auto along = way.times(1.0 / std::sqrt(square));
    const auto offerAt = [&](double t) {
        const auto found = from.plus(along.times(t));
        nearest.offer({origin + Vec2{found.x, found.y}, found.r});
    };
    if (const auto* flat = std::get_if<Plane>(&third)) {
        if (const double slope = flat->normal.dot(along); std::abs(slope) > 1e-9) {
            offerAt((flat->value - flat->normal.dot(from)) / slope);
        }
        return;
    }
    const auto& cone = std::get<Cone>(third);
    const Triple start{from.x - cone.center.x, from.y - cone.center.y, from.r + cone.radius};
    const double qa = along.x * along.x + along.y * along.y - along.r * along.r;
    const double qb = 2.0 * (start.x * along.x + start.y * along.y - start.r * along.r);
    const double qc = start.x * start.x + start.y * start.y - start.r * start.r;
    if (std::abs(qa) < 1e-12) {
        if (std::abs(qb) > 1e-12) {
            offerAt(-qc / qb);
        }
        return;
    }
    const double under = qb * qb - 4.0 * qa * qc;
    // Just below zero is a single circle, found with a rounding error.
    if (under < -1e-9 * (qb * qb + std::abs(qa * qc))) {
        return;
    }
    const double root = std::sqrt(std::max(under, 0.0));
    offerAt((-qb + root) / (2.0 * qa));
    offerAt((-qb - root) / (2.0 * qa));
}

} // namespace

std::optional<geo::Circle> touchingCircle(const HeldCurve& a, const HeldCurve& b, double radius) {
    Nearest nearest{&a, &b};
    for (const auto& first : centresAround(a, radius)) {
        for (const auto& second : centresAround(b, radius)) {
            for (const auto& center : crossings(first, second)) {
                nearest.offer({center, radius});
            }
        }
    }
    return nearest.found();
}

std::optional<geo::Circle> touchingCircle(const HeldCurve& a, const HeldCurve& b, const HeldCurve& c) {
    Nearest nearest{&a, &b, &c};
    const auto origin = a.at; // far coordinates would cost digits
    for (int signs = 0; signs < 8; ++signs) {
        std::vector<Plane> planes;
        std::vector<Cone> cones;
        for (int i = 0; const auto* curve : {&a, &b, &c}) {
            const double side = (signs & (1 << i++)) != 0 ? 1.0 : -1.0;
            if (const auto* line = std::get_if<geo::LineSegment>(&curve->shape)) {
                const auto along = line->direction();
                const Vec2 normal{-along.y, along.x};
                if (const auto flat = plane({normal.x, normal.y, -side}, normal.dot(line->start - origin))) {
                    planes.push_back(*flat);
                }
            } else {
                const auto& circle = std::get<geo::Circle>(curve->shape);
                cones.push_back({circle.center - origin, side * circle.radius});
            }
        }
        // The difference of two cones is a plane.
        for (std::size_t i = 1; i < cones.size(); ++i) {
            const auto& p = cones.front();
            const auto& q = cones[i];
            const double value = (q.center.lengthSquared() - q.radius * q.radius) - (p.center.lengthSquared() - p.radius * p.radius);
            const Triple normal{2.0 * (q.center.x - p.center.x), 2.0 * (q.center.y - p.center.y), 2.0 * (q.radius - p.radius)};
            if (const auto flat = plane(normal, value)) {
                planes.push_back(*flat);
            }
        }
        if (planes.size() == 3) {
            offerCommon(nearest, origin, planes[0], planes[1], planes[2]);
        } else if (planes.size() == 2 && !cones.empty()) {
            offerCommon(nearest, origin, planes[0], planes[1], cones.front());
        }
    }
    return nearest.found();
}

} // namespace pongocad::core::snap
