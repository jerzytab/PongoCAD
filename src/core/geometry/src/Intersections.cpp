#include <opencad2d/core/geometry/Intersections.hpp>

#include <algorithm>
#include <cmath>

namespace opencad2d::core::geometry {

namespace {

[[nodiscard]] bool isParameterOnUnitSegment(double t, double eps) noexcept {
    return t >= -eps && t <= (1.0 + eps);
}

[[nodiscard]] bool isPointOnArcSweep(const Vec2& pt, const Arc& arc, double eps) noexcept {
    const Angle angle = (pt - arc.center).angle().normalizedTwoPi();
    return arc.containsAngle(angle, eps);
}

} // namespace

std::optional<Vec2> intersectInfiniteLines(
    const Vec2& a1,
    const Vec2& a2,
    const Vec2& b1,
    const Vec2& b2,
    double eps
) noexcept {
    const Vec2 r = a2 - a1;
    const Vec2 s = b2 - b1;
    const double rCrossS = r.cross(s);
    if (isZero(rCrossS, eps)) {
        return std::nullopt;
    }

    const Vec2 qp = b1 - a1;
    const double t = qp.cross(s) / rCrossS;
    return a1 + r * t;
}

std::vector<Vec2> intersectSegments(
    const LineSegment& a,
    const LineSegment& b,
    double eps
) {
    const Vec2 r = a.end - a.start;
    const Vec2 s = b.end - b.start;
    const double rCrossS = r.cross(s);
    const Vec2 qp = b.start - a.start;

    if (isZero(rCrossS, eps)) {
        return {};
    }

    const double t = qp.cross(s) / rCrossS;
    const double u = qp.cross(r) / rCrossS;

    if (isParameterOnUnitSegment(t, eps) && isParameterOnUnitSegment(u, eps)) {
        return {a.start + r * std::clamp(t, 0.0, 1.0)};
    }
    return {};
}

std::vector<Vec2> intersectLineCircle(
    const Vec2& lineA,
    const Vec2& lineB,
    const Circle& circle,
    double eps
) {
    const Vec2 d = lineB - lineA;
    const double lenSq = d.lengthSquared();
    if (isZero(lenSq, eps)) {
        return {};
    }

    const Vec2 f = lineA - circle.center;
    const double a = lenSq;
    const double b = 2.0 * f.dot(d);
    const double c = f.lengthSquared() - circle.radius * circle.radius;

    double discriminant = b * b - 4.0 * a * c;
    if (discriminant < -eps) {
        return {};
    }
    if (std::abs(discriminant) <= eps) {
        const double t = -b / (2.0 * a);
        return {lineA + d * t};
    }

    discriminant = std::max(0.0, discriminant);
    const double sqrtDisc = std::sqrt(discriminant);
    const double t1 = (-b - sqrtDisc) / (2.0 * a);
    const double t2 = (-b + sqrtDisc) / (2.0 * a);

    const Vec2 p1 = lineA + d * t1;
    const Vec2 p2 = lineA + d * t2;
    if (areClose(p1, p2, eps)) {
        return {midpoint(p1, p2)};
    }
    return {p1, p2};
}

std::vector<Vec2> intersectSegmentCircle(
    const LineSegment& segment,
    const Circle& circle,
    double eps
) {
    std::vector<Vec2> results;
    const auto lineHits = intersectLineCircle(segment.start, segment.end, circle, eps);
    for (const auto& pt : lineHits) {
        const double t = segment.projectParameter(pt);
        if (isParameterOnUnitSegment(t, eps)) {
            results.push_back(pt);
        }
    }
    return results;
}

std::vector<Vec2> intersectSegmentArc(
    const LineSegment& segment,
    const Arc& arc,
    double eps
) {
    std::vector<Vec2> results;
    const Circle fullCircle{arc.center, arc.radius};
    const auto segHits = intersectSegmentCircle(segment, fullCircle, eps);
    for (const auto& pt : segHits) {
        if (isPointOnArcSweep(pt, arc, eps)) {
            results.push_back(pt);
        }
    }
    return results;
}

std::vector<Vec2> intersectCircleCircle(
    const Circle& c1,
    const Circle& c2,
    double eps
) {
    const Vec2 dVec = c2.center - c1.center;
    const double d = dVec.length();

    if (isZero(d, eps)) {
        // Concentric circles
        return {};
    }

    const double r1 = c1.radius;
    const double r2 = c2.radius;

    // Disjoint outside or one strictly inside the other
    if (d > (r1 + r2 + eps) || d < (std::abs(r1 - r2) - eps)) {
        return {};
    }

    const double a = (r1 * r1 - r2 * r2 + d * d) / (2.0 * d);
    double hSq = r1 * r1 - a * a;
    if (hSq < -eps) {
        return {};
    }

    const Vec2 u = dVec / d;
    const Vec2 basePt = c1.center + u * a;

    if (std::abs(hSq) <= eps) {
        return {basePt};
    }

    const double h = std::sqrt(std::max(0.0, hSq));
    const Vec2 perp = u.perpCcw() * h;
    const Vec2 p1 = basePt + perp;
    const Vec2 p2 = basePt - perp;
    if (areClose(p1, p2, eps)) {
        return {basePt};
    }
    return {p1, p2};
}

std::vector<Vec2> intersectCircleArc(
    const Circle& circle,
    const Arc& arc,
    double eps
) {
    std::vector<Vec2> results;
    const Circle arcCircle{arc.center, arc.radius};
    const auto hits = intersectCircleCircle(circle, arcCircle, eps);
    for (const auto& pt : hits) {
        if (isPointOnArcSweep(pt, arc, eps)) {
            results.push_back(pt);
        }
    }
    return results;
}

std::vector<Vec2> intersectArcArc(
    const Arc& a1,
    const Arc& a2,
    double eps
) {
    std::vector<Vec2> results;
    const Circle c1{a1.center, a1.radius};
    const Circle c2{a2.center, a2.radius};
    const auto hits = intersectCircleCircle(c1, c2, eps);
    for (const auto& pt : hits) {
        if (isPointOnArcSweep(pt, a1, eps) && isPointOnArcSweep(pt, a2, eps)) {
            results.push_back(pt);
        }
    }
    return results;
}

} // namespace opencad2d::core::geometry
