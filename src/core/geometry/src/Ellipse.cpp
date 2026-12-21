#include <opencad2d/core/geometry/Ellipse.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace opencad2d::core::geometry {

namespace {

constexpr int kSamples = 180;

/// p in the frame where the ellipse is the unit circle.
Vec2 toUnit(const Ellipse& e, const Vec2& p) noexcept {
    const Vec2 minor = e.minorAxis();
    const double major2 = e.majorAxis.lengthSquared();
    const double minor2 = minor.lengthSquared();
    if (major2 <= 0.0 || minor2 <= 0.0) {
        return {};
    }
    const Vec2 d = p - e.center;
    return Vec2{d.dot(e.majorAxis) / major2, d.dot(minor) / minor2};
}

/// Parameters of the crossings of the line a + t(b - a) with the whole ellipse.
std::vector<double> lineHits(const Vec2& a, const Vec2& b, const Ellipse& e) {
    const Vec2 p = toUnit(e, a);
    const Vec2 d = toUnit(e, b) - p;
    const double qa = d.lengthSquared();
    if (qa <= 1e-24) {
        return {};
    }
    const double half = p.dot(d);
    const double disc = half * half - qa * (p.lengthSquared() - 1.0);
    if (disc < -1e-9 * qa) {
        return {};
    }
    const double root = std::sqrt(std::max(0.0, disc));
    if (root <= 1e-9 * std::sqrt(qa)) {
        return {-half / qa};
    }
    return {(-half - root) / qa, (-half + root) / qa};
}

/// Points of the curve where f(parameter) changes sign.
template <typename F>
std::vector<Vec2> pointsWhereZero(const Ellipse& e, F f) {
    std::vector<Vec2> out;
    const auto addPoint = [&](double t) {
        const Vec2 p = e.pointAt(Angle::fromRadians(t));
        const bool seen = std::ranges::any_of(out, [&](const Vec2& q) { return q.distanceTo(p) <= 1e-7; });
        if (!seen) {
            out.push_back(p);
        }
    };
    const double start = e.startParam.radians();
    const double step = e.sweepRadians() / kSamples;
    double t0 = start;
    double f0 = f(t0);
    for (int i = 1; i <= kSamples; ++i) {
        const double t1 = start + step * i;
        const double f1 = f(t1);
        if (std::abs(f0) <= 1e-14) {
            addPoint(t0);
        } else if (f0 * f1 < 0.0) {
            double lo = t0;
            double hi = t1;
            for (int k = 0; k < 60; ++k) {
                const double mid = 0.5 * (lo + hi);
                if (f0 * f(mid) > 0.0) {
                    lo = mid;
                } else {
                    hi = mid;
                }
            }
            addPoint(0.5 * (lo + hi));
        }
        t0 = t1;
        f0 = f1;
    }
    if (std::abs(f0) <= 1e-14) {
        addPoint(t0);
    }
    return out;
}

} // namespace

Vec2 Ellipse::minorAxis() const noexcept {
    return majorAxis.perpCcw() * ratio;
}

double Ellipse::majorRadius() const noexcept {
    return majorAxis.length();
}

double Ellipse::minorRadius() const noexcept {
    return majorAxis.length() * ratio;
}

double Ellipse::area() const noexcept {
    return kPi * majorRadius() * minorRadius();
}

bool Ellipse::isFull() const noexcept {
    const double sweep = (endParam - startParam).normalizedTwoPi().radians();
    return isClose(sweep, 0.0);
}

double Ellipse::sweepRadians() const noexcept {
    return isFull() ? kTwoPi : (endParam - startParam).normalizedTwoPi().radians();
}

Vec2 Ellipse::pointAt(Angle param) const noexcept {
    return center + majorAxis * std::cos(param.radians()) + minorAxis() * std::sin(param.radians());
}

Vec2 Ellipse::startPoint() const noexcept {
    return pointAt(startParam);
}

Vec2 Ellipse::endPoint() const noexcept {
    return pointAt(endParam);
}

Angle Ellipse::paramTowards(const Vec2& p) const noexcept {
    const Vec2 unit = toUnit(*this, p);
    return Angle::fromRadians(std::atan2(unit.y, unit.x)).normalizedTwoPi();
}

bool Ellipse::containsParam(Angle param, double eps) const noexcept {
    if (isFull()) {
        return true;
    }
    const double offset = (param - startParam).normalizedTwoPi().radians();
    return offset <= sweepRadians() + eps || offset >= kTwoPi - eps;
}

Ellipse Ellipse::normalized() const noexcept {
    if (ratio <= 1.0) {
        return *this;
    }
    const Angle quarter = Angle::fromRadians(kHalfPi);
    return Ellipse{
        center,
        minorAxis(),
        1.0 / ratio,
        isFull() ? Angle{} : (startParam - quarter).normalizedTwoPi(),
        isFull() ? Angle{} : (endParam - quarter).normalizedTwoPi()
    };
}

std::array<Vec2, 4> Ellipse::axisEnds() const noexcept {
    const Vec2 minor = minorAxis();
    return {center + majorAxis, center + minor, center - majorAxis, center - minor};
}

std::vector<Vec2> Ellipse::flattened(int segments) const {
    const int count = std::max(segments, 2);
    std::vector<Vec2> out;
    out.reserve(static_cast<std::size_t>(count) + 1);
    const double step = sweepRadians() / count;
    for (int i = 0; i <= count; ++i) {
        out.push_back(pointAt(Angle::fromRadians(startParam.radians() + step * i)));
    }
    return out;
}

BoundingBox Ellipse::boundingBox() const noexcept {
    const Vec2 minor = minorAxis();
    BoundingBox box = BoundingBox::fromTwoPoints(startPoint(), endPoint());
    // dx/dt = 0 and dy/dt = 0, each at two opposite parameters.
    for (const double t : {std::atan2(minor.x, majorAxis.x), std::atan2(minor.y, majorAxis.y)}) {
        for (const double candidate : {t, t + kPi}) {
            const Angle param = Angle::fromRadians(candidate);
            if (containsParam(param)) {
                box.expandToInclude(pointAt(param));
            }
        }
    }
    return box;
}

Vec2 Ellipse::closestPoint(const Vec2& point) const noexcept {
    const double start = startParam.radians();
    const double sweep = sweepRadians();
    const auto distance = [&](double t) { return pointAt(Angle::fromRadians(t)).distanceSquaredTo(point); };

    constexpr int kCoarse = 64;
    const double step = sweep / kCoarse;
    int best = 0;
    double bestDistance = std::numeric_limits<double>::max();
    for (int i = 0; i <= kCoarse; ++i) {
        const double d = distance(start + step * i);
        if (d < bestDistance) {
            bestDistance = d;
            best = i;
        }
    }
    // One minimum lies between the neighbours of the best sample. On a whole
    // ellipse the interval may run past the seam; on an arc it may not.
    double lo = start + step * (best - 1);
    double hi = start + step * (best + 1);
    if (!isFull()) {
        lo = std::max(lo, start);
        hi = std::min(hi, start + sweep);
    }
    // Bisect the derivative: comparing distances stops at sqrt(epsilon).
    const Vec2 minor = minorAxis();
    const auto slope = [&](double t) {
        const Vec2 tangent = minor * std::cos(t) - majorAxis * std::sin(t);
        return (pointAt(Angle::fromRadians(t)) - point).dot(tangent);
    };
    if (slope(lo) >= 0.0) {
        return pointAt(Angle::fromRadians(lo));
    }
    if (slope(hi) <= 0.0) {
        return pointAt(Angle::fromRadians(hi));
    }
    for (int k = 0; k < 60; ++k) {
        const double mid = 0.5 * (lo + hi);
        if (slope(mid) < 0.0) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return pointAt(Angle::fromRadians(0.5 * (lo + hi)));
}

double Ellipse::distanceToPoint(const Vec2& point) const noexcept {
    return closestPoint(point).distanceTo(point);
}

std::vector<Vec2> Ellipse::perpendicularPointsFrom(const Vec2& from) const {
    const Vec2 minor = minorAxis();
    return pointsWhereZero(*this, [&](double t) {
        const Vec2 tangent = minor * std::cos(t) - majorAxis * std::sin(t);
        return (pointAt(Angle::fromRadians(t)) - from).dot(tangent);
    });
}

std::vector<Vec2> Ellipse::tangentPointsFrom(const Vec2& from) const {
    const Vec2 minor = minorAxis();
    return pointsWhereZero(*this, [&](double t) {
        const Vec2 tangent = minor * std::cos(t) - majorAxis * std::sin(t);
        return (pointAt(Angle::fromRadians(t)) - from).cross(tangent);
    });
}

std::vector<Vec2> intersectLineEllipse(const Vec2& a, const Vec2& b, const Ellipse& ellipse) {
    std::vector<Vec2> out;
    for (const double t : lineHits(a, b, ellipse)) {
        const Vec2 p = lerp(a, b, t);
        if (ellipse.containsParam(ellipse.paramTowards(p))) {
            out.push_back(p);
        }
    }
    return out;
}

std::vector<Vec2> intersectSegmentEllipse(const LineSegment& segment, const Ellipse& ellipse) {
    std::vector<Vec2> out;
    for (const double t : lineHits(segment.start, segment.end, ellipse)) {
        const Vec2 p = segment.pointAt(t);
        if (t >= -kDefaultEps && t <= 1.0 + kDefaultEps && ellipse.containsParam(ellipse.paramTowards(p))) {
            out.push_back(p);
        }
    }
    return out;
}

std::vector<Vec2> intersectCircleEllipse(const Circle& circle, const Ellipse& ellipse) {
    if (!circle.boundingBox().intersects(ellipse.boundingBox())) {
        return {};
    }
    return pointsWhereZero(ellipse, [&](double t) {
        return ellipse.pointAt(Angle::fromRadians(t)).distanceTo(circle.center) - circle.radius;
    });
}

std::vector<Vec2> intersectArcEllipse(const Arc& arc, const Ellipse& ellipse) {
    auto hits = intersectCircleEllipse(Circle{arc.center, arc.radius}, ellipse);
    std::erase_if(hits, [&](const Vec2& p) { return !arc.containsAngle((p - arc.center).angle()); });
    return hits;
}

std::vector<Vec2> intersectEllipseEllipse(const Ellipse& a, const Ellipse& b) {
    if (!a.boundingBox().intersects(b.boundingBox())) {
        return {};
    }
    auto hits = pointsWhereZero(a, [&](double t) {
        return toUnit(b, a.pointAt(Angle::fromRadians(t))).length() - 1.0;
    });
    std::erase_if(hits, [&](const Vec2& p) { return !b.containsParam(b.paramTowards(p)); });
    return hits;
}

} // namespace opencad2d::core::geometry
