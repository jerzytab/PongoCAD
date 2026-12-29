#include <pongocad/core/geometry/RevisionCloud.hpp>

#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <vector>

namespace pongocad::core::geometry {

namespace {

/// A straight or round segment of the outline.
struct Piece {
    Vec2 a;
    Vec2 b;
    double sweep{0.0}; // signed; 0 for a straight one
    double length{0.0};

    Piece(const Vec2& from, const Vec2& to, double bulge) : a{from}, b{to}, sweep{4.0 * std::atan(bulge)} {
        const double chord = a.distanceTo(b);
        length = isZero(sweep) ? chord : 0.5 * chord / std::sin(0.5 * std::abs(sweep)) * std::abs(sweep);
    }

    [[nodiscard]] Vec2 at(double distance) const {
        const double t = distance / length;
        if (isZero(sweep)) {
            return lerp(a, b, t);
        }
        const Vec2 centre = midpoint(a, b) + (b - a).perpCcw() * (0.5 / std::tan(0.5 * sweep));
        return centre + (a - centre).rotated(Angle::fromRadians(sweep * t));
    }
    [[nodiscard]] Vec2 startDirection() const { return (b - a).normalized().rotated(Angle::fromRadians(-0.5 * sweep)); }
    [[nodiscard]] Vec2 endDirection() const { return (b - a).normalized().rotated(Angle::fromRadians(0.5 * sweep)); }
};

/// Turns sharper than this are corners; polylines that stand for a curve
/// turn less at each vertex.
constexpr double kCornerDegrees = 20.0;

bool isCorner(const Piece& in, const Piece& out) {
    const Vec2 from = in.endDirection();
    const Vec2 to = out.startDirection();
    return std::abs(std::atan2(from.cross(to), from.dot(to))) > Angle::fromDegrees(kCornerDegrees).radians();
}

/// Adds the ends of `count` equal parts of the run, without the last one.
void divide(std::vector<Vec2>& points, const std::vector<Piece>& run, double length, int count) {
    std::size_t index = 0;
    double before = 0.0;
    for (int i = 0; i < count; ++i) {
        const double distance = length * i / count;
        while (index + 1 < run.size() && before + run[index].length < distance) {
            before += run[index++].length;
        }
        points.push_back(run[index].at(std::min(distance - before, run[index].length)));
    }
}

} // namespace

Polyline makeRevisionCloud(const Polyline& outline, double arcLength, bool inward) {
    std::vector<Piece> pieces;
    const std::size_t n = outline.vertices.size();
    for (std::size_t i = 0; i < outline.segmentCount(); ++i) {
        const auto& from = outline.vertices[i];
        const auto& to = outline.vertices[(i + 1) % n];
        if (!areClose(from.position, to.position)) {
            pieces.emplace_back(from.position, to.position, from.bulge);
        }
    }
    if (pieces.empty()) {
        return {};
    }
    if (outline.closed) {
        // Start in a corner, if there is one.
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            if (isCorner(pieces[(i + pieces.size() - 1) % pieces.size()], pieces[i])) {
                std::ranges::rotate(pieces, pieces.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
        }
    }
    std::vector<std::vector<Piece>> runs;
    for (const auto& piece : pieces) {
        if (runs.empty() || isCorner(runs.back().back(), piece)) {
            runs.emplace_back();
        }
        runs.back().push_back(piece);
    }

    const auto lengthOf = [](const std::vector<Piece>& run) {
        return std::accumulate(run.begin(), run.end(), 0.0, [](double sum, const Piece& p) { return sum + p.length; });
    };
    const double total = lengthOf(pieces);
    constexpr double kUsualCount = 24.0;
    constexpr double kMostArcs = 5000.0; // a tiny length typed for a big outline
    const double step = std::max(arcLength > kDefaultEps ? arcLength : total / kUsualCount, total / kMostArcs);
    // A closed cloud needs three arcs to go round something.
    const int least = outline.closed && runs.size() < 3 ? 4 - static_cast<int>(runs.size()) : 1;
    std::vector<Vec2> points;
    for (const auto& run : runs) {
        const double length = lengthOf(run);
        divide(points, run, length, std::max(least, static_cast<int>(std::lround(length / step))));
    }

    // To the right of the way round, which is outside when going
    // counter-clockwise.
    double bulge = std::tan(Angle::fromDegrees(110.0).radians() / 4.0);
    if (outline.closed) {
        double area = 0.0;
        for (std::size_t i = 0; i < points.size(); ++i) {
            area += (points[i] - points[0]).cross(points[(i + 1) % points.size()] - points[0]);
        }
        bulge = area < 0.0 ? -bulge : bulge;
    } else {
        points.push_back(pieces.back().b);
    }
    Polyline cloud;
    cloud.closed = outline.closed;
    for (const auto& point : points) {
        cloud.vertices.emplace_back(point, inward ? -bulge : bulge);
    }
    if (!cloud.closed) {
        cloud.vertices.back().bulge = 0.0;
    }
    return cloud;
}

} // namespace pongocad::core::geometry
