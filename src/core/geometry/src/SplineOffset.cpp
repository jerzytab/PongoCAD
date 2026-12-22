// Curves parallel to a spline. They are not splines themselves, so cubic
// pieces with the right points and tangents stand in for them.

#include <microcad/core/geometry/Spline.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace microcad::core::geometry {

namespace {

/// Distances to the curve, for many points.
class Source {
public:
    explicit Source(const Spline& curve) : curve_{curve} {
        constexpr int kPerSpan = 16;
        breaks_ = curve.knots;
        std::erase_if(breaks_, [&](double k) { return k < curve.startParam() || k > curve.endParam(); });
        const auto [first, last] = std::ranges::unique(breaks_);
        breaks_.erase(first, last);
        for (std::size_t i = 0; i + 1 < breaks_.size(); ++i) {
            for (int j = 0; j < kPerSpan; ++j) {
                params_.push_back(std::lerp(breaks_[i], breaks_[i + 1], static_cast<double>(j) / kPerSpan));
            }
        }
        params_.push_back(breaks_.back());
        for (const double u : params_) {
            points_.push_back(curve.pointAt(u));
        }
    }

    [[nodiscard]] const Spline& curve() const noexcept { return curve_; }
    [[nodiscard]] const std::vector<double>& breaks() const noexcept { return breaks_; }

    [[nodiscard]] bool isNearerThan(const Vec2& p, double distance) const {
        std::size_t best = 0;
        double least = std::numeric_limits<double>::max();
        for (std::size_t i = 0; i < points_.size(); ++i) {
            if (const double d = points_[i].distanceSquaredTo(p); d < least) {
                least = d;
                best = i;
            }
        }
        const double wanted = distance * distance;
        if (least < wanted) {
            return true;
        }
        // Golden section between the neighbours.
        double low = params_[best > 0 ? best - 1 : 0];
        double high = params_[std::min(best + 1, params_.size() - 1)];
        constexpr double kGolden = 0.6180339887498949;
        for (int i = 0; i < 28; ++i) {
            const double a = high - kGolden * (high - low);
            const double b = low + kGolden * (high - low);
            const double da = curve_.pointAt(a).distanceSquaredTo(p);
            const double db = curve_.pointAt(b).distanceSquaredTo(p);
            if (std::min(da, db) < wanted) {
                return true;
            }
            (da < db ? high : low) = da < db ? b : a;
        }
        return false;
    }

private:
    const Spline& curve_;
    std::vector<double> breaks_;
    std::vector<double> params_;
    std::vector<Vec2> points_;
};

/// The parallel of a part of the curve without corners.
class Parallel {
public:
    Parallel(const Spline& curve, double from, double to, double distance)
        : curve_{curve}, from_{from}, to_{to}, distance_{distance}, inside_{(to - from) * 1e-9} {}

    [[nodiscard]] double from() const noexcept { return from_; }
    [[nodiscard]] double to() const noexcept { return to_; }
    [[nodiscard]] Vec2 direction(double u) const {
        return curve_.tangentAt(std::clamp(u, from_ + inside_, to_ - inside_)).normalized(); // on this side of corners
    }
    [[nodiscard]] Vec2 pointAt(double u) const { return curve_.pointAt(u) + direction(u).perpCcw() * distance_; }
    /// By the parameter, from the points between u and u + h.
    [[nodiscard]] Vec2 slope(double u, double h) const {
        return (pointAt(u) * -3.0 + pointAt(u + 0.5 * h) * 4.0 - pointAt(u + h)) / h;
    }
    /// Past a centre of curvature it runs the other way.
    [[nodiscard]] bool runsBack(double u) const {
        const double h = (to_ - from_) * 1e-5;
        return slope(u, u + h <= to_ ? h : -h).dot(direction(u)) <= 0.0;
    }

private:
    const Spline& curve_;
    double from_;
    double to_;
    double distance_;
    double inside_;
};

/// Cubic pieces with the points and slopes of `parallel` from a to b.
Spline fitted(const Parallel& parallel, const std::vector<double>& breaks, double a, double b, double tolerance) {
    struct Node {
        double at;
        Vec2 point;
        Vec2 before; ///< slopes on both sides
        Vec2 after;
    };
    std::vector<Node> nodes;
    const auto add = [&](auto& self, double u0, double u1, int depth) -> void {
        const double h = u1 - u0;
        const Vec2 p0 = parallel.pointAt(u0);
        const Vec2 p1 = parallel.pointAt(u1);
        const Vec2 s0 = parallel.slope(u0, 1e-3 * h);
        const Vec2 s1 = parallel.slope(u1, -1e-3 * h);
        const auto off = [&](double t) {
            const double r = 1.0 - t;
            const Vec2 c = p0 * (r * r * (1.0 + 2.0 * t)) + s0 * (h * t * r * r) + p1 * (t * t * (3.0 - 2.0 * t))
                - s1 * (h * t * t * r);
            return c.distanceTo(parallel.pointAt(u0 + t * h));
        };
        constexpr int kMostHalvings = 8;
        if (depth < kMostHalvings && std::max({off(0.25), off(0.5), off(0.75)}) > tolerance) {
            self(self, u0, 0.5 * (u0 + u1), depth + 1);
            self(self, 0.5 * (u0 + u1), u1, depth + 1);
            return;
        }
        if (nodes.empty()) {
            nodes.push_back({u0, p0, s0, s0});
        } else {
            nodes.back().after = s0;
        }
        nodes.push_back({u1, p1, s1, s1});
    };
    double at = a;
    const double least = (b - a) * 1e-6;
    for (const double u : breaks) {
        if (u > at + least && u < b - least) {
            add(add, at, u, 0);
            at = u;
        }
    }
    add(add, at, b, 0);

    Spline out;
    out.degree = 3;
    out.controls = {nodes.front().point};
    out.knots.assign(4, a);
    for (std::size_t i = 0; i + 1 < nodes.size(); ++i) {
        const auto& from = nodes[i];
        const auto& to = nodes[i + 1];
        const double third = (to.at - from.at) / 3.0;
        out.controls.push_back(from.point + from.after * third);
        out.controls.push_back(to.point - to.before * third);
        if (i + 2 == nodes.size()) {
            break;
        }
        // Where the slope does not jump the point itself is not needed.
        if (const auto jump = (to.after - to.before).length(); jump > 1e-4 * to.before.length()) {
            out.controls.push_back(to.point);
            out.knots.push_back(to.at);
        }
        out.knots.insert(out.knots.end(), 2, to.at);
    }
    out.controls.push_back(nodes.back().point);
    out.knots.insert(out.knots.end(), 4, b);
    return out;
}

} // namespace

std::vector<Spline> Spline::offset(double distance) const {
    const double d = std::abs(distance);
    if (d <= kDefaultEps) {
        return {};
    }
    const Source source{*this};
    const auto& breaks = source.breaks();
    const double range = endParam() - startParam();
    const auto box = boundingBox();
    const double size = d + box.min.distanceTo(box.max);
    const double far = d - 1e-7 * d;

    // Runs that keep their distance, in order.
    std::vector<Spline> runs;
    const auto addRuns = [&](double from, double to, const std::vector<double>& params, auto isGood, auto make) {
        const auto edge = [&](double good, double bad) {
            for (int i = 0; i < 40; ++i) {
                const double middle = 0.5 * (good + bad);
                (isGood(middle) ? good : bad) = middle;
            }
            return good;
        };
        std::optional<double> start;
        double before = from;
        const double least = (to - from) * 1e-7;
        const auto finish = [&](double end) {
            if (end - *start > least) {
                runs.push_back(make(*start, end));
            }
            start.reset();
        };
        for (const double u : params) {
            const bool good = isGood(u);
            if (good && !start) {
                start = u > from ? edge(u, before) : from;
            } else if (!good && start) {
                finish(edge(before, u));
            }
            before = u;
        }
        if (start) {
            finish(to);
        }
    };
    const auto addSmooth = [&](double from, double to) {
        const Parallel parallel{*this, from, to, distance};
        std::vector<double> params{from};
        constexpr int kPerSpan = 24;
        for (std::size_t i = 0; i + 1 < breaks.size(); ++i) {
            for (int j = 1; j <= kPerSpan; ++j) {
                const double u = std::lerp(breaks[i], breaks[i + 1], static_cast<double>(j) / kPerSpan);
                if (u > from && u <= to) {
                    params.push_back(u);
                }
            }
        }
        addRuns(
            from, to, params,
            [&](double u) { return !parallel.runsBack(u) && !source.isNearerThan(parallel.pointAt(u), far); },
            [&](double a, double b) { return fitted(parallel, breaks, a, b, 1e-6 * size); }
        );
    };
    // Round an outer corner, from one direction to the other.
    const auto addCorner = [&](const Vec2& corner, const Vec2& in, const Vec2& out) {
        const double turn = std::atan2(in.cross(out), in.dot(out));
        if (turn * distance >= 0.0) {
            return; // an inner one: its sides are cut where they meet
        }
        const Vec2 first = in.perpCcw() * distance;
        const auto at = [&](double t) { return corner + first.rotated(Angle::fromRadians(turn * t)); };
        std::vector<double> params;
        constexpr int kSteps = 24;
        for (int i = 0; i <= kSteps; ++i) {
            params.push_back(static_cast<double>(i) / kSteps);
        }
        addRuns(0.0, 1.0, params, [&](double t) { return !source.isNearerThan(at(t), far); }, [&](double a, double b) {
            const bool ccw = turn > 0.0;
            const Vec2 begin = at(ccw ? a : b) - corner;
            const auto arc = Spline::fromEllipse(
                {corner, begin, 1.0, Angle{}, Angle::fromRadians(std::abs(turn) * (b - a))}
            );
            return ccw ? arc : arc.reversed();
        });
    };

    const double beside = range * 1e-7;
    const auto before = [&](double u) { return tangentAt(u - beside).normalized(); };
    const auto after = [&](double u) { return tangentAt(u + beside).normalized(); };
    const auto isCorner = [](const Vec2& in, const Vec2& out) { return in.dot(out) <= 0.0 || std::abs(in.cross(out)) > 1e-3; };
    double from = breaks.front();
    for (std::size_t i = 1; i + 1 < breaks.size(); ++i) {
        if (const Vec2 in = before(breaks[i]), out = after(breaks[i]); isCorner(in, out)) {
            addSmooth(from, breaks[i]);
            addCorner(pointAt(breaks[i]), in, out);
            from = breaks[i];
        }
    }
    addSmooth(from, breaks.back());
    const bool ring = areClose(startPoint(), endPoint(), 1e-6);
    if (ring) {
        if (const Vec2 in = before(breaks.back()), out = after(breaks.front()); isCorner(in, out)) {
            addCorner(startPoint(), in, out);
        }
    }

    // Runs that meet belong together, whatever was cut out between them.
    const double near = 1e-4 * size;
    std::vector<Spline> result;
    std::vector<bool> used(runs.size());
    for (std::size_t seed = 0; seed < runs.size(); ++seed) {
        if (used[seed]) {
            continue;
        }
        used[seed] = true;
        std::vector<Spline> chain{runs[seed]};
        for (bool grew = true; grew;) {
            grew = false;
            const Vec2 head = chain.front().controls.front();
            const Vec2 tail = chain.back().controls.back();
            if (tail.distanceTo(head) <= near && (chain.size() > 1 || ring)) {
                break; // closed
            }
            for (std::size_t j = 0; j < runs.size() && !grew; ++j) {
                if (used[j]) {
                    continue;
                }
                if (runs[j].controls.front().distanceTo(tail) <= near) {
                    chain.push_back(runs[j]);
                } else if (runs[j].controls.back().distanceTo(head) <= near) {
                    chain.insert(chain.begin(), runs[j]);
                } else {
                    continue;
                }
                used[j] = true;
                grew = true;
            }
        }
        const Vec2 head = chain.front().controls.front();
        const bool closes = chain.back().controls.back().distanceTo(head) <= near;
        for (std::size_t i = 0; i + 1 < chain.size(); ++i) {
            const Vec2 meeting = midpoint(chain[i].controls.back(), chain[i + 1].controls.front());
            chain[i].controls.back() = chain[i + 1].controls.front() = meeting;
        }
        auto whole = chained(chain);
        if (!whole || whole->length() <= near) {
            continue;
        }
        if (closes) {
            whole->controls.back() = whole->controls.front();
            whole->closed = true;
        }
        result.push_back(std::move(*whole));
    }
    return result;
}

} // namespace microcad::core::geometry
