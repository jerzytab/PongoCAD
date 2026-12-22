#include <microcad/core/geometry/Flatten.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace microcad::core::geometry {

std::vector<Vec2> flattened(const Arc& arc, double chordError, bool full) {
    const double sweepRad = full ? 2.0 * std::numbers::pi : arc.sweepAngle().radians();
    const double startRad = arc.startAngle.normalizedTwoPi().radians();
    double stepRad = sweepRad;
    if (arc.radius > chordError) {
        stepRad = 2.0 * std::acos(1.0 - chordError / arc.radius);
    }
    const int steps = std::clamp(static_cast<int>(std::ceil(std::min(sweepRad / std::max(stepRad, 1e-6), 1e6))), 2, 256);

    std::vector<Vec2> points;
    points.reserve(static_cast<std::size_t>(steps) + 1);
    for (int i = 0; i <= steps; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(steps);
        points.push_back(arc.center + Vec2::fromPolar(arc.radius, Angle::fromRadians(startRad + t * sweepRad)));
    }
    return points;
}

std::vector<Vec2> flattened(const Ellipse& ellipse, double chordError) {
    const double step = 2.0 * std::acos(1.0 - chordError / std::max(ellipse.majorRadius(), 4.0 * chordError));
    return ellipse.flattened(std::clamp(static_cast<int>(std::ceil(ellipse.sweepRadians() / step)), 8, 512));
}

std::vector<Vec2> flattened(const Spline& spline, double chordError) {
    return spline.flattened(chordError);
}

std::vector<Vec2> flattenedSegment(const Polyline& polyline, std::size_t segment, double chordError) {
    const auto& a = polyline.vertices[segment];
    const auto& b = polyline.vertices[(segment + 1) % polyline.vertices.size()];
    const auto arc = bulgeToArc(a.position, b.position, a.bulge);
    if (!arc) {
        return {a.position, b.position};
    }
    auto points = flattened(*arc, chordError);
    if (a.bulge < 0.0) {
        std::ranges::reverse(points);
    }
    return points;
}

std::vector<Vec2> flattened(const Polyline& polyline, double chordError) {
    std::vector<Vec2> points;
    for (std::size_t i = 0; i < polyline.segmentCount(); ++i) {
        const auto segment = flattenedSegment(polyline, i, chordError);
        points.insert(points.end(), segment.begin() + (points.empty() ? 0 : 1), segment.end());
    }
    return points;
}

} // namespace microcad::core::geometry
