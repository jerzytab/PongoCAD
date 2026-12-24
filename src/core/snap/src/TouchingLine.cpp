#include <microcad/core/snap/TouchingLine.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace microcad::core::snap {

namespace geo = geometry;
using geo::Vec2;
using Lines = std::vector<geo::LineSegment>;

namespace {

Vec2 footOn(const geo::LineSegment& line, const Vec2& point) {
    return line.start + line.direction() * (point - line.start).dot(line.direction());
}

Vec2 across(const Vec2& v) {
    return {-v.y, v.x};
}

/// Both points of the circle on the line through its centre.
std::vector<Vec2> pointsAlong(const geo::Circle& circle, const Vec2& direction) {
    const auto reach = direction.normalized() * circle.radius;
    return geo::isZero(reach.lengthSquared()) ? std::vector<Vec2>{} : std::vector{circle.center + reach, circle.center - reach};
}

std::vector<Vec2> tangentPoints(const geo::Circle& circle, const Vec2& from) {
    const auto away = from - circle.center;
    const double distance = away.length();
    if (distance <= circle.radius + geo::kDefaultEps) {
        return {};
    }
    // The radius to a tangent point, the tangent and `away` make a right triangle.
    const auto unit = away / distance;
    const double cosine = circle.radius / distance;
    const double sine = std::sqrt(1.0 - cosine * cosine);
    const auto middle = circle.center + unit * (circle.radius * cosine);
    return {middle + across(unit) * (circle.radius * sine), middle - across(unit) * (circle.radius * sine)};
}

/// Up to four: two outer ones and two that cross between the circles.
Lines commonTangents(const geo::Circle& a, const geo::Circle& b) {
    Lines out;
    const auto between = b.center - a.center;
    const double distance = between.length();
    if (geo::isZero(distance)) {
        return out;
    }
    const auto unit = between / distance;
    for (const double side : {1.0, -1.0}) { // b on the same side of the tangent as a, or on the other
        const double cosine = (a.radius - side * b.radius) / distance;
        if (std::abs(cosine) > 1.0) {
            continue;
        }
        const double sine = std::sqrt(1.0 - cosine * cosine);
        for (const double turn : {sine, -sine}) {
            const auto normal = unit * cosine + across(unit) * turn;
            out.push_back({a.center + normal * a.radius, b.center + normal * (side * b.radius)});
        }
    }
    return out;
}

Lines linesTo(const Touch& from, const Vec2& to) {
    std::vector<Vec2> starts;
    if (const auto* line = std::get_if<geo::LineSegment>(&from.curve.shape)) {
        starts = {footOn(*line, to)};
    } else {
        const auto& circle = std::get<geo::Circle>(from.curve.shape);
        starts = from.kind == Touch::Kind::Tangent ? tangentPoints(circle, to) : pointsAlong(circle, to - circle.center);
    }
    Lines out;
    for (const auto& start : starts) {
        out.push_back({start, to});
    }
    return out;
}

Lines turned(Lines lines) {
    for (auto& line : lines) {
        std::swap(line.start, line.end);
    }
    return lines;
}

Lines linesBetween(const Touch& from, const Touch& to) {
    const auto* lineA = std::get_if<geo::LineSegment>(&from.curve.shape);
    const auto* lineB = std::get_if<geo::LineSegment>(&to.curve.shape);
    if (lineB != nullptr) {
        // Two straight lines: parallel ones have endless many, others none.
        return lineA != nullptr ? Lines{} : turned(linesBetween(to, from));
    }
    const auto& b = std::get<geo::Circle>(to.curve.shape);
    const bool tangentB = to.kind == Touch::Kind::Tangent;
    Lines out;
    if (lineA != nullptr) {
        for (const auto& end : pointsAlong(b, tangentB ? lineA->direction() : across(lineA->direction()))) {
            out.push_back({footOn(*lineA, end), end});
        }
        return out;
    }
    const auto& a = std::get<geo::Circle>(from.curve.shape);
    const bool tangentA = from.kind == Touch::Kind::Tangent;
    if (tangentA && tangentB) {
        return commonTangents(a, b);
    }
    if (tangentB) {
        return turned(linesBetween(to, from));
    }
    // Perpendicular to `b`: through its centre.
    for (const auto& start : tangentA ? tangentPoints(a, b.center) : pointsAlong(a, b.center - a.center)) {
        for (const auto& end : pointsAlong(b, start - b.center)) {
            out.push_back({start, end});
        }
    }
    return out;
}

bool isDrawnAt(const HeldCurve& curve, const Vec2& point) {
    return !curve.arc || curve.arc->distanceToPoint(point) <= 1e-7 * (1.0 + curve.arc->radius);
}

} // namespace

std::optional<Touch> touchAt(const model::Document& document, const Vec2& cursor, double aperture, Touch::Kind kind) {
    const auto curve = curveAt(document, cursor, aperture);
    if (!curve || (kind == Touch::Kind::Tangent && std::holds_alternative<geo::LineSegment>(curve->shape))) {
        return std::nullopt;
    }
    return Touch{kind, *curve};
}

std::optional<geo::LineSegment> touchingLine(const Touch& from, const std::variant<Vec2, Touch>& to) {
    const auto* other = std::get_if<Touch>(&to);
    auto lines = other != nullptr ? linesBetween(from, *other) : linesTo(from, std::get<Vec2>(to));
    std::erase_if(lines, [&](const geo::LineSegment& line) {
        return geo::areClose(line.start, line.end) || !isDrawnAt(from.curve, line.start)
            || (other != nullptr && !isDrawnAt(other->curve, line.end));
    });
    const auto best = std::ranges::min_element(lines, {}, [&](const geo::LineSegment& line) {
        return line.start.distanceTo(from.curve.at) + (other != nullptr ? line.end.distanceTo(other->curve.at) : 0.0);
    });
    return best != lines.end() ? std::optional{*best} : std::nullopt;
}

} // namespace microcad::core::snap
