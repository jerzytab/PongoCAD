#include "PageShapes.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace pongocad::io::pdf {

namespace geo = core::geometry;
using geo::Vec2;

namespace {

constexpr double kNothing = 1e-6;  ///< points of the page that nobody sees
constexpr double kLargest = 1e6;   ///< a page is 14400 points at most

/// The part of the line inside the box.
std::optional<geo::LineSegment> cutTo(const geo::BoundingBox& box, const Vec2& from, const Vec2& to) {
    const auto along = to - from;
    double enters = 0.0;
    double leaves = 1.0;
    for (const auto& [speed, room] : {
             std::pair{-along.x, from.x - box.min.x}, std::pair{along.x, box.max.x - from.x},
             std::pair{-along.y, from.y - box.min.y}, std::pair{along.y, box.max.y - from.y}
         }) {
        if (std::abs(speed) < kNothing) {
            if (room < -kNothing) {
                return std::nullopt;
            }
        } else if (speed < 0.0) {
            enters = std::max(enters, room / speed);
        } else {
            leaves = std::min(leaves, room / speed);
        }
    }
    if ((leaves - enters) * along.length() <= kNothing) {
        return std::nullopt;
    }
    // The ends themselves are not calculated again.
    return geo::LineSegment{enters > 0.0 ? from + along * enters : from, leaves < 1.0 ? from + along * leaves : to};
}

Vec2 onCurve(const std::array<Vec2, 4>& p, double t) {
    const double s = 1.0 - t;
    return p[0] * (s * s * s) + p[1] * (3.0 * s * s * t) + p[2] * (3.0 * s * t * t) + p[3] * (t * t * t);
}

bool isStraight(const std::array<Vec2, 4>& p) {
    const auto chord = p[3] - p[0];
    const double length = chord.length();
    constexpr double kFlat = 1e-3;
    if (length < kFlat) {
        return false;
    }
    return std::ranges::all_of(std::array{p[1], p[2]}, [&](const Vec2& control) {
        const auto off = control - p[0];
        const double at = off.dot(chord) / length;
        return std::abs(off.cross(chord)) / length < kFlat && at > -kFlat && at < length + kFlat;
    });
}

/// A part of a circle; `sweep` below zero goes clockwise.
struct Round {
    Vec2 center;
    double radius{0.0};
    double from{0.0};
    double sweep{0.0};
};

/// How far from a circle its curves are: coordinates in files are rounded.
double looseness(double radius) {
    return std::clamp(2e-3 * radius, 0.01, 0.1);
}

std::optional<Round> asRound(const std::array<Vec2, 4>& p) {
    const auto middle = onCurve(p, 0.5);
    const auto a = middle - p[0];
    const auto b = p[3] - p[0];
    const double twice = 2.0 * a.cross(b);
    if (std::abs(twice) < kNothing) {
        return std::nullopt;
    }
    const Vec2 toCenter{
        (b.y * a.lengthSquared() - a.y * b.lengthSquared()) / twice,
        (a.x * b.lengthSquared() - b.x * a.lengthSquared()) / twice
    };
    Round out{p[0] + toCenter, toCenter.length(), 0.0, 0.0};
    const double loose = looseness(out.radius);
    constexpr double kSmallest = 0.2;
    if (out.radius < kSmallest || std::ranges::any_of(std::array{0.15, 0.3, 0.7, 0.85}, [&](double t) {
            return std::abs(onCurve(p, t).distanceTo(out.center) - out.radius) > loose;
        })) {
        return std::nullopt;
    }
    const auto start = p[0] - out.center;
    const auto half = middle - out.center;
    out.from = start.angle().radians();
    out.sweep = 2.0 * std::atan2(start.cross(half), start.dot(half));
    // A slightly bent curve fits circles of many sizes, so its centre would mean nothing.
    constexpr double kClear = 0.1;
    return std::abs(out.sweep) >= kClear ? std::optional{out} : std::nullopt;
}

bool goesOn(const Round& round, const Round& next) {
    const double loose = 3.0 * looseness(round.radius);
    return (round.sweep > 0.0) == (next.sweep > 0.0) && std::abs(round.radius - next.radius) <= loose
        && round.center.distanceTo(next.center) <= loose && std::abs(round.sweep) < geo::kTwoPi;
}

Round joined(const Round& round, const Round& next) {
    const double sweep = round.sweep + next.sweep;
    const double share = next.sweep / sweep;
    return {round.center + (next.center - round.center) * share, round.radius + (next.radius - round.radius) * share, round.from, sweep};
}

PageShape toShape(const Round& round) {
    constexpr double kWhole = 1e-2;
    if (std::abs(round.sweep) >= geo::kTwoPi - kWhole) {
        return geo::Circle{round.center, round.radius};
    }
    const auto from = geo::Angle::fromRadians(round.from).normalizedTwoPi();
    const auto to = geo::Angle::fromRadians(round.from + round.sweep).normalizedTwoPi();
    return round.sweep > 0.0 ? geo::Arc{round.center, round.radius, from, to} : geo::Arc{round.center, round.radius, to, from};
}

} // namespace

void addShapes(const SubPath& path, const geo::BoundingBox& seen, std::vector<PageShape>& out) {
    std::optional<Round> round;
    const auto finishRound = [&] {
        if (round) {
            out.push_back(toShape(*round));
            round.reset();
        }
    };
    for (const auto& side : path) {
        const auto points = std::span{side.points}.first(side.curved ? 4 : 2);
        const auto box = geo::BoundingBox::fromPoints(points);
        const bool sane = std::ranges::all_of(points, [](const Vec2& p) { return std::abs(p.x) < kLargest && std::abs(p.y) < kLargest; });
        if (!sane || !box.intersects(seen)) {
            finishRound();
            continue;
        }
        if (!side.curved || isStraight(side.points)) {
            finishRound();
            if (const auto line = cutTo(seen, side.start(), side.end())) {
                out.push_back(*line);
            }
            continue;
        }
        if (const auto next = asRound(side.points)) {
            if (round && goesOn(*round, *next)) {
                round = joined(*round, *next);
            } else {
                finishRound();
                round = next;
            }
            continue;
        }
        finishRound();
        if (std::max(box.width(), box.height()) > kNothing) {
            out.push_back(geo::Spline{.degree = 3, .controls = {side.points.begin(), side.points.end()}, .knots = {0, 0, 0, 0, 1, 1, 1, 1}, .weights = {}, .fitPoints = {}, .closed = false});
        }
    }
    finishRound();
}

} // namespace pongocad::io::pdf
