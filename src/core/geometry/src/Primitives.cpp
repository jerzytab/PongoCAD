#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/WidePolyline.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace microcad::core::geometry {

double LineSegment::length() const noexcept {
    return start.distanceTo(end);
}

Vec2 LineSegment::direction() const noexcept {
    return (end - start).normalized();
}

double LineSegment::projectParameter(const Vec2& point) const noexcept {
    const Vec2 ab = end - start;
    const double lenSq = ab.lengthSquared();
    if (isZero(lenSq)) {
        return 0.0;
    }
    return (point - start).dot(ab) / lenSq;
}

double LineSegment::clampedParameter(const Vec2& point) const noexcept {
    return std::clamp(projectParameter(point), 0.0, 1.0);
}

Vec2 LineSegment::closestPoint(const Vec2& point) const noexcept {
    return pointAt(clampedParameter(point));
}

double LineSegment::distanceToPoint(const Vec2& point) const noexcept {
    return point.distanceTo(closestPoint(point));
}

Vec2 Circle::pointAt(Angle angle) const noexcept {
    return center + Vec2::fromPolar(radius, angle);
}

Vec2 Circle::closestPoint(const Vec2& point) const noexcept {
    const Vec2 diff = point - center;
    const double d = diff.length();
    if (isZero(d)) {
        return Vec2{center.x + radius, center.y};
    }
    return center + diff * (radius / d);
}

double Circle::distanceToPoint(const Vec2& point) const noexcept {
    return std::abs(point.distanceTo(center) - radius);
}

std::optional<Arc> Arc::fromThreePoints(
    const Vec2& p1,
    const Vec2& p2,
    const Vec2& p3,
    double eps
) noexcept {
    const double d = 2.0 * (
        p1.x * (p2.y - p3.y) +
        p2.x * (p3.y - p1.y) +
        p3.x * (p1.y - p2.y)
    );
    if (isZero(d, eps)) {
        return std::nullopt;
    }

    const double p1Sq = p1.lengthSquared();
    const double p2Sq = p2.lengthSquared();
    const double p3Sq = p3.lengthSquared();

    const double ux = (
        p1Sq * (p2.y - p3.y) +
        p2Sq * (p3.y - p1.y) +
        p3Sq * (p1.y - p2.y)
    ) / d;

    const double uy = (
        p1Sq * (p3.x - p2.x) +
        p2Sq * (p1.x - p3.x) +
        p3Sq * (p2.x - p1.x)
    ) / d;

    const Vec2 c{ux, uy};
    const double r = c.distanceTo(p1);
    if (r <= eps) {
        return std::nullopt;
    }

    const Angle a1 = (p1 - c).angle().normalizedTwoPi();
    const Angle a2 = (p2 - c).angle().normalizedTwoPi();
    const Angle a3 = (p3 - c).angle().normalizedTwoPi();

    // Ensure the CCW arc contains the middle point p2; otherwise flip start/end
    if (isAngleOnCcwSweep(a2, a1, a3, eps)) {
        return Arc{c, r, a1, a3};
    }
    return Arc{c, r, a3, a1};
}

Angle Arc::sweepAngle() const noexcept {
    double sweep = ccwSweepRadians(startAngle, endAngle);
    if (isZero(sweep)) {
        sweep = kTwoPi;
    }
    return Angle::fromRadians(sweep);
}

Angle Arc::midAngle() const noexcept {
    return (startAngle.normalizedTwoPi() + sweepAngle() * 0.5).normalizedTwoPi();
}

Vec2 Arc::startPoint() const noexcept {
    return center + Vec2::fromPolar(radius, startAngle);
}

Vec2 Arc::endPoint() const noexcept {
    return center + Vec2::fromPolar(radius, endAngle);
}

Vec2 Arc::midPoint() const noexcept {
    return center + Vec2::fromPolar(radius, midAngle());
}

double Arc::length() const noexcept {
    return radius * sweepAngle().radians();
}

bool Arc::containsAngle(Angle angle, double eps) const noexcept {
    return isAngleOnCcwSweep(angle, startAngle, endAngle, eps);
}

BoundingBox Arc::boundingBox() const noexcept {
    BoundingBox box = BoundingBox::fromTwoPoints(startPoint(), endPoint());

    constexpr std::array<double, 4> kCardinals = {
        0.0,
        kHalfPi,
        kPi,
        3.0 * kHalfPi
    };

    for (double cardinalRad : kCardinals) {
        const Angle cardinalAngle = Angle::fromRadians(cardinalRad);
        if (containsAngle(cardinalAngle)) {
            box.expandToInclude(center + Vec2::fromPolar(radius, cardinalAngle));
        }
    }
    return box;
}

Vec2 Arc::closestPoint(const Vec2& point) const noexcept {
    const Vec2 diff = point - center;
    if (!isZero(diff.lengthSquared())) {
        const Angle ptAngle = diff.angle().normalizedTwoPi();
        if (containsAngle(ptAngle)) {
            return center + Vec2::fromPolar(radius, ptAngle);
        }
    }

    const Vec2 s = startPoint();
    const Vec2 e = endPoint();
    return (point.distanceSquaredTo(s) <= point.distanceSquaredTo(e)) ? s : e;
}

double Arc::distanceToPoint(const Vec2& point) const noexcept {
    return point.distanceTo(closestPoint(point));
}

std::optional<Arc> bulgeToArc(
    const Vec2& p1,
    const Vec2& p2,
    double bulge,
    double eps
) noexcept {
    if (isZero(bulge, eps)) {
        return std::nullopt;
    }
    const Vec2 chord = p2 - p1;
    const double chordLen = chord.length();
    if (chordLen <= eps) {
        return std::nullopt;
    }

    const double theta = 4.0 * std::atan(bulge);
    const double sinHalf = std::sin(theta * 0.5);
    if (isZero(sinHalf, eps)) {
        return std::nullopt;
    }

    const double radius = std::abs(chordLen / (2.0 * sinHalf));
    const double cotHalf = (1.0 - bulge * bulge) / (2.0 * bulge);
    const Vec2 mid = midpoint(p1, p2);
    const Vec2 normal = chord.perpCcw().normalized();
    const Vec2 center = mid + normal * (0.5 * chordLen * cotHalf);

    const Angle a1 = (p1 - center).angle().normalizedTwoPi();
    const Angle a2 = (p2 - center).angle().normalizedTwoPi();

    if (bulge > 0.0) {
        return Arc{center, radius, a1, a2};
    }
    return Arc{center, radius, a2, a1};
}

std::size_t Polyline::segmentCount() const noexcept {
    if (vertices.size() < 2) {
        return 0;
    }
    return closed ? vertices.size() : (vertices.size() - 1);
}

BoundingBox Polyline::boundingBox() const noexcept {
    BoundingBox box;
    if (vertices.empty()) {
        return box;
    }
    if (vertices.size() == 1) {
        box.expandToInclude(vertices.front().position);
        return box;
    }

    const std::size_t segCount = segmentCount();
    for (std::size_t i = 0; i < segCount; ++i) {
        const auto& v1 = vertices[i];
        const auto& v2 = vertices[(i + 1) % vertices.size()];
        if (auto arcOpt = bulgeToArc(v1.position, v2.position, v1.bulge)) {
            box.expandToInclude(arcOpt->boundingBox());
        } else {
            box.expandToInclude(v1.position);
            box.expandToInclude(v2.position);
        }
    }
    if (isWide(*this)) {
        const double error = std::max(1e-3 * std::max(box.width(), box.height()), kDefaultEps);
        for (const auto& outline : wideOutlines(*this, error)) {
            for (const auto& p : outline) {
                box.expandToInclude(p);
            }
        }
    }
    return box;
}

Vec2 Polyline::closestPoint(const Vec2& point) const noexcept {
    if (vertices.empty()) {
        return {};
    }
    if (vertices.size() == 1) {
        return vertices.front().position;
    }

    Vec2 bestPoint = vertices.front().position;
    double bestDistSq = std::numeric_limits<double>::infinity();

    const std::size_t segCount = segmentCount();
    for (std::size_t i = 0; i < segCount; ++i) {
        const auto& v1 = vertices[i];
        const auto& v2 = vertices[(i + 1) % vertices.size()];

        Vec2 candidate{};
        if (auto arcOpt = bulgeToArc(v1.position, v2.position, v1.bulge)) {
            candidate = arcOpt->closestPoint(point);
        } else {
            candidate = LineSegment{v1.position, v2.position}.closestPoint(point);
        }

        const double distSq = point.distanceSquaredTo(candidate);
        if (distSq < bestDistSq) {
            bestDistSq = distSq;
            bestPoint = candidate;
        }
    }

    return bestPoint;
}

double Polyline::distanceToPoint(const Vec2& point) const noexcept {
    if (vertices.empty()) {
        return std::numeric_limits<double>::infinity();
    }
    return point.distanceTo(closestPoint(point));
}

Polyline Polyline::makeRectangle(const Vec2& cornerA, const Vec2& cornerB) {
    const double xMin = std::min(cornerA.x, cornerB.x);
    const double xMax = std::max(cornerA.x, cornerB.x);
    const double yMin = std::min(cornerA.y, cornerB.y);
    const double yMax = std::max(cornerA.y, cornerB.y);

    Polyline poly;
    poly.closed = true;
    poly.vertices = {
        PolylineVertex{Vec2{xMin, yMin}},
        PolylineVertex{Vec2{xMax, yMin}},
        PolylineVertex{Vec2{xMax, yMax}},
        PolylineVertex{Vec2{xMin, yMax}}
    };
    return poly;
}

Polyline Polyline::makeRegularPolygon(
    const Vec2& center,
    double radius,
    int sides,
    Angle rotation,
    bool inscribed
) {
    const int n = std::max(3, sides);
    const double stepRad = kTwoPi / static_cast<double>(n);
    const double vertexRadius = inscribed
        ? radius
        : (radius / std::cos(kPi / static_cast<double>(n)));

    Polyline poly;
    poly.closed = true;
    poly.vertices.reserve(static_cast<std::size_t>(n));

    for (int i = 0; i < n; ++i) {
        const Angle a = Angle::fromRadians(
            rotation.radians() + static_cast<double>(i) * stepRad
        );
        poly.vertices.emplace_back(center + Vec2::fromPolar(vertexRadius, a));
    }
    return poly;
}

} // namespace microcad::core::geometry
