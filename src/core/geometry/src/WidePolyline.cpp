#include <microcad/core/geometry/WidePolyline.hpp>

#include <microcad/core/geometry/Flatten.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace microcad::core::geometry {

namespace {

/// The points in the middle of a segment, with what lies to the left there.
struct Strip {
    std::vector<Vec2> middle;
    std::vector<Vec2> left; ///< unit
    double radius{std::numeric_limits<double>::infinity()};
    bool turnsLeft{false};
};

const PolylineVertex& nextOf(const Polyline& line, std::size_t at) {
    return line.vertices[(at + 1) % line.vertices.size()];
}

Strip stripOf(const Polyline& line, std::size_t at, double chordError) {
    const auto& from = line.vertices[at];
    const auto& to = nextOf(line, at);
    Strip out;
    const auto arc = bulgeToArc(from.position, to.position, from.bulge);
    if (!arc) {
        out.middle = {from.position, to.position};
        out.left.assign(2, (to.position - from.position).normalized().perpCcw());
        return out;
    }
    out.radius = arc->radius;
    out.turnsLeft = from.bulge > 0.0;
    const double outer = arc->radius + 0.5 * std::max(from.startWidth, from.endWidth);
    out.middle = flattenedSegment(line, at, chordError * arc->radius / outer);
    for (const auto& p : out.middle) {
        const auto outwards = (p - arc->center).normalized();
        out.left.push_back(out.turnsLeft ? -outwards : outwards);
    }
    return out;
}

std::vector<Vec2> counterclockwise(std::vector<Vec2> outline) {
    double area = 0.0;
    const auto& origin = outline.front(); // far from 0,0 products lose their ends
    for (std::size_t i = 0; i + 1 < outline.size(); ++i) {
        area += (outline[i] - origin).cross(outline[i + 1] - origin);
    }
    if (area < 0.0) {
        std::ranges::reverse(outline);
    }
    return outline;
}

/// Fills the gap on the outer side of a corner.
std::optional<std::vector<Vec2>> jointAt(const Vec2& corner, const Vec2& leftBefore, double before, const Vec2& leftAfter, double after) {
    const double turn = leftBefore.cross(leftAfter);
    const double along = leftBefore.dot(leftAfter);
    if ((std::abs(turn) < 1e-9 && along > 0.0) || (before <= 0.0 && after <= 0.0)) {
        return std::nullopt;
    }
    const double side = turn > 0.0 ? -1.0 : 1.0;
    std::vector<Vec2> out{corner, corner + leftBefore * (side * before)};
    constexpr double kSharpest = 0.125; // the point at most four times as far as the side
    if (isClose(before, after, 1e-9 * before) && 1.0 + along > kSharpest) {
        out.push_back(corner + (leftBefore + leftAfter) * (side * before / (1.0 + along)));
    }
    out.push_back(corner + leftAfter * (side * after));
    return counterclockwise(std::move(out));
}

} // namespace

bool isWide(const Polyline& line) noexcept {
    for (std::size_t i = 0; i < line.segmentCount(); ++i) {
        if (line.vertices[i].startWidth > 0.0 || line.vertices[i].endWidth > 0.0) {
            return true;
        }
    }
    return false;
}

std::optional<double> commonWidth(const Polyline& line) noexcept {
    const double width = line.vertices.empty() ? 0.0 : line.vertices.front().startWidth;
    for (std::size_t i = 0; i < line.segmentCount(); ++i) {
        const auto& v = line.vertices[i];
        if (!isClose(v.startWidth, width, 1e-9 * width) || !isClose(v.endWidth, width, 1e-9 * width)) {
            return std::nullopt;
        }
    }
    return width;
}

void setWidth(Polyline& line, double width) noexcept {
    for (auto& vertex : line.vertices) {
        vertex.startWidth = vertex.endWidth = width;
    }
}

std::vector<std::vector<Vec2>> wideOutlines(const Polyline& line, double chordError) {
    std::vector<std::vector<Vec2>> out;
    struct End {
        Vec2 left;
        double half;
    };
    std::optional<End> first;
    std::optional<End> last;
    const auto join = [&](const Vec2& corner, const std::optional<End>& before, const End& after) {
        if (auto joint = before ? jointAt(corner, before->left, before->half, after.left, after.half) : std::nullopt) {
            out.push_back(std::move(*joint));
        }
    };
    for (std::size_t i = 0; i < line.segmentCount(); ++i) {
        const auto& v = line.vertices[i];
        if (areClose(v.position, nextOf(line, i).position, 1e-12)) {
            continue;
        }
        const auto strip = stripOf(line, i, chordError);
        const std::size_t count = strip.middle.size();
        if (v.startWidth > 0.0 || v.endWidth > 0.0) {
            std::vector<Vec2> outline;
            const auto addSide = [&](std::size_t at, double side) {
                const double t = static_cast<double>(at) / static_cast<double>(count - 1);
                double half = 0.5 * std::lerp(v.startWidth, v.endWidth, t);
                if ((side > 0.0) == strip.turnsLeft) {
                    half = std::min(half, strip.radius); // no farther than the center of the arc
                }
                outline.push_back(strip.middle[at] + strip.left[at] * (side * half));
            };
            for (std::size_t at = 0; at < count; ++at) {
                addSide(at, 1.0);
            }
            for (std::size_t at = count; at-- > 0;) {
                addSide(at, -1.0);
            }
            out.push_back(counterclockwise(std::move(outline)));
        }
        const End begins{strip.left.front(), 0.5 * v.startWidth};
        join(v.position, last, begins);
        last = End{strip.left.back(), 0.5 * v.endWidth};
        first = first.value_or(begins);
    }
    if (line.closed && first) {
        join(line.vertices.front().position, last, *first);
    }
    return out;
}

Polyline pieceOf(const Polyline& line, double from, double to) {
    Polyline out;
    double start = 0.0;
    for (std::size_t i = 0; i < line.segmentCount() * (line.closed ? 2U : 1U) && start < to; ++i) {
        const auto& v = line.vertices[i % line.vertices.size()];
        const Vec2 end = nextOf(line, i).position;
        const auto arc = bulgeToArc(v.position, end, v.bulge);
        const double length = arc ? arc->length() : v.position.distanceTo(end);
        const double a = length > 0.0 ? std::clamp((from - start) / length, 0.0, 1.0) : 0.0;
        const double b = length > 0.0 ? std::clamp((to - start) / length, 0.0, 1.0) : 0.0;
        start += length;
        if (b <= a) {
            continue;
        }
        const auto at = [&](double t) {
            if (!arc) {
                return v.position + (end - v.position) * t;
            }
            const double turned = 4.0 * std::atan(v.bulge) * t;
            return arc->center + Vec2::fromPolar(arc->radius, (v.position - arc->center).angle() + Angle::fromRadians(turned));
        };
        if (!out.vertices.empty()) {
            out.vertices.pop_back();
        }
        out.vertices.emplace_back(
            at(a), arc ? std::tan(std::atan(v.bulge) * (b - a)) : 0.0, std::lerp(v.startWidth, v.endWidth, a),
            std::lerp(v.startWidth, v.endWidth, b)
        );
        out.vertices.emplace_back(at(b));
    }
    return out;
}

double distanceToWide(const Polyline& line, const Vec2& point) noexcept {
    double best = std::numeric_limits<double>::max();
    for (std::size_t i = 0; i < line.segmentCount(); ++i) {
        const auto& from = line.vertices[i];
        const auto& to = nextOf(line, i).position;
        double along = 0.0;
        double distance = 0.0;
        if (const auto arc = bulgeToArc(from.position, to, from.bulge)) {
            const auto on = arc->closestPoint(point);
            const double turned = ((on - arc->center).angle() - arc->startAngle).normalizedTwoPi().radians();
            along = std::clamp(turned / arc->sweepAngle().radians(), 0.0, 1.0);
            along = from.bulge < 0.0 ? 1.0 - along : along;
            distance = on.distanceTo(point);
        } else {
            const LineSegment segment{from.position, to};
            along = segment.clampedParameter(point);
            distance = segment.distanceToPoint(point);
        }
        best = std::min(best, distance - 0.5 * std::lerp(from.startWidth, from.endWidth, along));
    }
    return std::max(best, 0.0);
}

} // namespace microcad::core::geometry
