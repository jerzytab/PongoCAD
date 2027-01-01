#include <pongocad/core/model/CurveParameters.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

namespace pongocad::core::model {

namespace geo = geometry;

namespace {

/// `parts` + 1 numbers, evenly spaced.
std::vector<double> evenly(double from, double to, int parts) {
    std::vector<double> out;
    for (int i = 0; i < parts; ++i) {
        out.push_back(from + (to - from) * i / parts);
    }
    out.push_back(to);
    return out;
}

} // namespace

ParametricCurve::ParametricCurve(std::vector<double> breaks, std::function<Place(double)> place, bool closed)
    : breaks_{std::move(breaks)}, place_{std::move(place)}, closed_{closed} {
    lengths_.push_back(0.0);
    for (std::size_t i = 1; i < breaks_.size(); ++i) {
        lengths_.push_back(lengths_.back() + lengthBetween(breaks_[i - 1], breaks_[i]));
    }
}

std::optional<ParametricCurve> ParametricCurve::of(const EntityGeometry& geometry) {
    constexpr int kParts = 32;
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        const auto along = line->end - line->start;
        const double length = along.length();
        if (length <= 0.0) {
            return std::nullopt;
        }
        return ParametricCurve{{0.0, length}, [start = line->start, unit = along * (1.0 / length)](double u) { return Place{start + unit * u, unit}; }, false};
    }
    const auto round = [&](const geo::Vec2& center, double radius, double from, double sweep, bool closed) {
        return ParametricCurve{evenly(from, from + sweep, kParts), [center, radius](double u) {
            const geo::Vec2 out{std::cos(u) * radius, std::sin(u) * radius};
            return Place{center + out, {-out.y, out.x}};
        }, closed};
    };
    if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        return round(circle->center, circle->radius, 0.0, geo::kTwoPi, true);
    }
    if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        return round(arc->center, arc->radius, arc->startAngle.normalizedTwoPi().radians(), arc->sweepAngle().radians(), false);
    }
    if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
        const double from = ellipse->isFull() ? 0.0 : ellipse->startParam.normalizedTwoPi().radians();
        return ParametricCurve{evenly(from, from + ellipse->sweepRadians(), kParts),
            [center = ellipse->center, major = ellipse->majorAxis, minor = ellipse->minorAxis()](double u) {
                return Place{center + major * std::cos(u) + minor * std::sin(u), minor * std::cos(u) - major * std::sin(u)};
            }, ellipse->isFull()};
    }
    if (const auto* spline = std::get_if<geo::Spline>(&geometry)) {
        if (!spline->isValid()) {
            return std::nullopt;
        }
        std::vector<double> breaks{spline->startParam()};
        for (const double knot : spline->knots) {
            if (knot > breaks.back() && knot <= spline->endParam()) {
                constexpr int kPerPart = 4;
                const auto between = evenly(breaks.back(), knot, kPerPart);
                breaks.insert(breaks.end(), between.begin() + 1, between.end());
            }
        }
        return ParametricCurve{std::move(breaks), [curve = *spline](double u) { return Place{curve.pointAt(u), curve.tangentAt(u)}; }, spline->closed};
    }
    const auto* polyline = std::get_if<geo::Polyline>(&geometry);
    const std::size_t segments = polyline != nullptr ? polyline->segmentCount() : 0;
    if (segments == 0) {
        return std::nullopt;
    }
    return ParametricCurve{evenly(0.0, static_cast<double>(segments), static_cast<int>(segments)),
        [vertices = polyline->vertices, segments](double u) {
            const auto at = std::min(static_cast<std::size_t>(std::max(u, 0.0)), segments - 1);
            const double part = u - static_cast<double>(at);
            const auto& from = vertices[at];
            const auto chord = vertices[(at + 1) % vertices.size()].position - from.position;
            if (std::abs(from.bulge) < geo::kDefaultEps) {
                return Place{from.position + chord * part, chord};
            }
            const double turn = 4.0 * std::atan(from.bulge);
            const auto center = from.position + chord * 0.5 + geo::Vec2{-chord.y, chord.x} * ((1.0 - from.bulge * from.bulge) / (4.0 * from.bulge));
            const auto start = from.position - center;
            const double c = std::cos(turn * part);
            const double s = std::sin(turn * part);
            const geo::Vec2 out{start.x * c - start.y * s, start.x * s + start.y * c};
            return Place{center + out, geo::Vec2{-out.y, out.x} * turn};
        }, polyline->closed};
}

bool ParametricCurve::has(double param) const noexcept {
    const double eps = 1e-9 * std::max(1.0, last() - first());
    return param >= first() - eps && param <= last() + eps;
}

double ParametricCurve::lengthBetween(double from, double to) const {
    // Gauss and Legendre with five points.
    constexpr std::array<std::pair<double, double>, 5> kPoints{{
        {0.0, 0.5688888888888889}, {-0.5384693101056831, 0.4786286704993665}, {0.5384693101056831, 0.4786286704993665},
        {-0.9061798459386640, 0.2369268850561891}, {0.9061798459386640, 0.2369268850561891},
    }};
    constexpr int kParts = 2;
    double out = 0.0;
    const double half = (to - from) / (2.0 * kParts);
    for (int i = 0; i < kParts; ++i) {
        const double middle = from + half * (2 * i + 1);
        for (const auto& [at, weight] : kPoints) {
            out += weight * half * place_(middle + half * at).derivative.length();
        }
    }
    return out;
}

double ParametricCurve::lengthTo(double param) const {
    const double u = std::clamp(param, first(), last());
    const auto after = std::ranges::upper_bound(breaks_, u);
    const auto at = static_cast<std::size_t>(after - breaks_.begin()) - 1;
    return lengths_[at] + (u > breaks_[at] ? lengthBetween(breaks_[at], u) : 0.0);
}

std::optional<double> ParametricCurve::paramAtLength(double wanted) const {
    const double eps = 1e-9 * std::max(1.0, length());
    if (!(wanted >= -eps && wanted <= length() + eps)) {
        return std::nullopt;
    }
    const auto after = std::ranges::lower_bound(lengths_, wanted);
    if (after == lengths_.begin()) {
        return first();
    }
    if (after == lengths_.end()) {
        return last();
    }
    const auto at = static_cast<std::size_t>(after - lengths_.begin()) - 1;
    double low = breaks_[at];
    double high = breaks_[at + 1];
    double u = low + (high - low) * (wanted - lengths_[at]) / (lengths_[at + 1] - lengths_[at]);
    constexpr int kSteps = 60;
    for (int i = 0; i < kSteps; ++i) {
        const double off = lengths_[at] + lengthBetween(breaks_[at], u) - wanted;
        if (std::abs(off) <= 1e-13 * std::max(1.0, length())) {
            break;
        }
        (off > 0.0 ? high : low) = u;
        const double speed = derivativeAt(u).length();
        const double newton = speed > 0.0 ? u - off / speed : low;
        u = newton > low && newton < high ? newton : (low + high) * 0.5;
    }
    return u;
}

double ParametricCurve::paramNearest(const geo::Vec2& point) const {
    double best = first();
    double least = std::numeric_limits<double>::max();
    const auto consider = [&](double u) {
        const double distance = (pointAt(u) - point).length();
        if (distance < least) {
            least = distance;
            best = u;
        }
    };
    const auto slope = [&](double u) {
        const auto at = place_(u);
        return (at.point - point).dot(at.derivative);
    };
    constexpr int kParts = 4;
    consider(first());
    for (std::size_t i = 1; i < breaks_.size(); ++i) {
        const double step = (breaks_[i] - breaks_[i - 1]) / kParts;
        for (int part = 0; part < kParts; ++part) {
            double low = breaks_[i - 1] + step * part;
            double high = part + 1 == kParts ? std::nextafter(breaks_[i], breaks_[i - 1]) : low + step;
            consider(low); // the slope may be exactly 0 there
            if (slope(low) < 0.0 && slope(high) > 0.0) { // the distance falls and then grows
                for (int turn = 0; turn < 60 && high > low; ++turn) {
                    const double middle = (low + high) * 0.5;
                    (slope(middle) < 0.0 ? low : high) = middle;
                }
                consider((low + high) * 0.5);
            }
        }
        consider(breaks_[i]);
    }
    return best;
}

} // namespace pongocad::core::model
