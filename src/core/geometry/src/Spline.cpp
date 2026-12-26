#include <microcad/core/geometry/Spline.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

namespace microcad::core::geometry {

namespace {

constexpr double kSamePoint = 1e-7;

/// A control point times its weight.
struct Weighted {
    Vec2 p{};
    double w{1.0};
};

Weighted mix(const Weighted& a, const Weighted& b, double t) noexcept {
    return {a.p * (1.0 - t) + b.p * t, a.w * (1.0 - t) + b.w * t};
}

Weighted weightedControl(const Spline& s, std::size_t i) noexcept {
    const double w = s.weights.empty() ? 1.0 : s.weights[i];
    return {s.controls[i] * w, w};
}

std::size_t degreeOf(const Spline& s) noexcept {
    return static_cast<std::size_t>(s.degree);
}

/// The knot span [k, k + 1) with the parameter; never an empty one.
std::size_t spanOf(const Spline& s, double u) noexcept {
    const std::size_t p = degreeOf(s);
    const std::size_t n = s.controls.size();
    const auto first = s.knots.begin() + static_cast<std::ptrdiff_t>(p);
    const auto last = s.knots.begin() + static_cast<std::ptrdiff_t>(n) + 1;
    const auto after = std::upper_bound(first, last, u);
    std::size_t k = std::clamp(static_cast<std::size_t>(after - s.knots.begin()), p + 1, n) - 1;
    while (k > p && s.knots[k + 1] <= s.knots[k]) {
        --k;
    }
    while (k + 1 < n && s.knots[k + 1] <= s.knots[k]) {
        ++k;
    }
    return k;
}

struct Sample {
    Vec2 point;
    Vec2 tangent;
};

/// De Boor's algorithm; the last step also gives the derivative.
Sample evaluate(const Spline& s, double u) noexcept {
    const std::size_t p = degreeOf(s);
    u = std::clamp(u, s.startParam(), s.endParam());
    const std::size_t k = spanOf(s, u);
    std::array<Weighted, Spline::kMaxDegree + 1> d;
    for (std::size_t j = 0; j <= p; ++j) {
        d[j] = weightedControl(s, k - p + j);
    }
    Weighted slope;
    for (std::size_t r = 1; r <= p; ++r) {
        if (r == p) {
            const double rate = static_cast<double>(p) / (s.knots[k + 1] - s.knots[k]);
            slope = {(d[p].p - d[p - 1].p) * rate, (d[p].w - d[p - 1].w) * rate};
        }
        for (std::size_t j = p; j >= r; --j) {
            const double low = s.knots[k - p + j];
            const double high = s.knots[k + 1 + j - r];
            d[j] = mix(d[j - 1], d[j], (u - low) / (high - low));
        }
    }
    const Vec2 point = d[p].p / d[p].w;
    return {point, (slope.p - point * slope.w) / d[p].w};
}

/// Both ends of every span and `perSpan` - 1 parameters between them.
std::vector<double> sampleParams(const Spline& s, int perSpan) {
    std::vector<double> out{s.startParam()};
    for (std::size_t k = degreeOf(s); k < s.controls.size(); ++k) {
        const double low = s.knots[k];
        const double step = (s.knots[k + 1] - low) / perSpan;
        if (step <= 0.0) {
            continue;
        }
        for (int i = 1; i < perSpan; ++i) {
            out.push_back(low + step * i);
        }
        out.push_back(s.knots[k + 1]);
    }
    return out;
}

/// Where f changes sign between a and b.
template <typename F>
double bisect(double a, double b, bool negativeAtA, F f) {
    for (int i = 0; i < 60; ++i) {
        const double mid = 0.5 * (a + b);
        ((f(mid) < 0.0) == negativeAtA ? a : b) = mid;
    }
    return 0.5 * (a + b);
}

void addPoint(std::vector<Vec2>& out, const Vec2& p) {
    if (std::ranges::none_of(out, [&](const Vec2& q) { return q.distanceTo(p) <= kSamePoint; })) {
        out.push_back(p);
    }
}

/// Points of the curve where f(sample) is zero.
template <typename F>
std::vector<Vec2> pointsWhereZero(const Spline& s, F f) {
    constexpr int kPerSpan = 16;
    constexpr double kZero = 1e-10;
    std::vector<Vec2> out;
    double before = 0.0;
    double valueBefore = 0.0;
    bool first = true;
    for (const double u : sampleParams(s, kPerSpan)) {
        const auto sample = evaluate(s, u);
        const double value = f(sample);
        if (std::abs(value) <= kZero) {
            addPoint(out, sample.point);
        } else if (!first && std::abs(valueBefore) > kZero && (value < 0.0) != (valueBefore < 0.0)) {
            const double at = bisect(before, u, valueBefore < 0.0, [&](double t) { return f(evaluate(s, t)); });
            addPoint(out, evaluate(s, at).point);
        }
        before = u;
        valueBefore = value;
        first = false;
    }
    return out;
}

/// Integral of f(sample) over the parameter: Gauss-Legendre, 5 points.
template <typename F>
double integral(const Spline& s, F f) {
    constexpr std::array<double, 5> kAt{0.0, -0.5384693101056831, 0.5384693101056831, -0.9061798459386640, 0.9061798459386640};
    constexpr std::array<double, 5> kWeight{
        0.5688888888888889, 0.4786286704993665, 0.4786286704993665, 0.2369268850561891, 0.2369268850561891
    };
    const auto params = sampleParams(s, 8);
    double total = 0.0;
    for (std::size_t i = 0; i + 1 < params.size(); ++i) {
        const double middle = 0.5 * (params[i] + params[i + 1]);
        const double half = 0.5 * (params[i + 1] - params[i]);
        for (std::size_t j = 0; j < kAt.size(); ++j) {
            total += kWeight[j] * half * f(evaluate(s, middle + half * kAt[j]));
        }
    }
    return total;
}

std::vector<Vec2> withoutRepeats(std::span<const Vec2> points, bool closed) {
    std::vector<Vec2> out;
    for (const auto& p : points) {
        if (out.empty() || !areClose(out.back(), p)) {
            out.push_back(p);
        }
    }
    while (closed && out.size() > 1 && areClose(out.front(), out.back())) {
        out.pop_back();
    }
    return out;
}

/// lower[i] x[i-1] + middle[i] x[i] + upper[i] x[i+1] = right[i]
std::vector<Vec2> solveTridiagonal(
    const std::vector<double>& lower,
    std::vector<double> middle,
    const std::vector<double>& upper,
    std::vector<Vec2> right
) {
    const std::size_t n = middle.size();
    for (std::size_t i = 1; i < n; ++i) {
        const double factor = lower[i] / middle[i - 1];
        middle[i] -= factor * upper[i - 1];
        right[i] -= right[i - 1] * factor;
    }
    right[n - 1] = right[n - 1] / middle[n - 1];
    for (std::size_t i = n - 1; i-- > 0;) {
        right[i] = (right[i] - right[i + 1] * upper[i]) / middle[i];
    }
    return right;
}

/// Tangents at the points of the cubic curve with a continuous curvature.
/// `at` are the parameters; a closed curve has one more of them than points.
std::vector<Vec2> smoothTangents(const std::vector<Vec2>& points, const std::vector<double>& at, bool closed) {
    const std::size_t n = points.size();
    const auto step = [&](std::size_t i) { return at[i + 1] - at[i]; };
    const auto slope = [&](std::size_t i) { return (points[(i + 1) % n] - points[i]) / step(i); };
    std::vector<double> lower(n, 1.0);
    std::vector<double> middle(n, 2.0);
    std::vector<double> upper(n, 1.0);
    std::vector<Vec2> right(n);
    for (std::size_t i = 0; i < n; ++i) {
        if (!closed && (i == 0 || i == n - 1)) {
            right[i] = slope(i == 0 ? 0 : n - 2) * 3.0; // no curvature at the ends
            continue;
        }
        const std::size_t previous = (i + n - 1) % n;
        lower[i] = step(i);
        upper[i] = step(previous);
        middle[i] = 2.0 * (lower[i] + upper[i]);
        right[i] = (slope(previous) * lower[i] + slope(i) * upper[i]) * 3.0;
    }
    if (!closed) {
        return solveTridiagonal(lower, middle, upper, right);
    }
    // The corners of the matrix (Sherman-Morrison).
    const double topRight = lower[0];
    const double bottomLeft = upper[n - 1];
    const double gamma = -middle[0];
    middle[0] -= gamma;
    middle[n - 1] -= topRight * bottomLeft / gamma;
    std::vector<Vec2> column(n);
    column[0].x = gamma;
    column[n - 1].x = bottomLeft;
    auto x = solveTridiagonal(lower, middle, upper, right);
    const auto z = solveTridiagonal(lower, middle, upper, column);
    const double ratio = topRight / gamma;
    const Vec2 factor = (x[0] + x[n - 1] * ratio) / (1.0 + z[0].x + ratio * z[n - 1].x);
    for (std::size_t i = 0; i < n; ++i) {
        x[i] -= factor * z[i].x;
    }
    return x;
}

/// Polar form of a cubic Bezier curve over 0..1.
Vec2 blossom(std::array<Vec2, 4> b, const std::array<double, 3>& at) noexcept {
    for (std::size_t r = 0; r < 3; ++r) {
        for (std::size_t i = 0; i < 3 - r; ++i) {
            b[i] = lerp(b[i], b[i + 1], at[r]);
        }
    }
    return b[0];
}

/// Control points and knots while knots are being inserted.
struct Net {
    std::size_t p;
    std::vector<Weighted> controls;
    std::vector<double> knots;

    /// Boehm: raises the multiplicity of u to the degree.
    void split(double u) {
        while (static_cast<std::size_t>(std::ranges::count(knots, u)) < p) {
            const auto multiplicity = static_cast<std::size_t>(std::ranges::count(knots, u));
            const auto after = std::ranges::upper_bound(knots, u);
            const auto k = static_cast<std::size_t>(after - knots.begin()) - 1;
            std::vector<Weighted> next;
            next.reserve(controls.size() + 1);
            for (std::size_t i = 0; i <= controls.size(); ++i) {
                if (i + p <= k) {
                    next.push_back(controls[i]);
                } else if (i + multiplicity <= k) {
                    next.push_back(mix(controls[i - 1], controls[i], (u - knots[i]) / (knots[i + p] - knots[i])));
                } else {
                    next.push_back(controls[i - 1]);
                }
            }
            controls = std::move(next);
            knots.insert(after, u);
        }
    }
};

double knotStep(const Vec2& a, const Vec2& b, KnotSpacing spacing) noexcept {
    const double chord = a.distanceTo(b);
    return spacing == KnotSpacing::Chord ? chord : spacing == KnotSpacing::SquareRoot ? std::sqrt(chord) : 1.0;
}

/// Two clamped curves of one degree, the second starting where the first ends.
Spline joined(Spline a, const Spline& b) {
    const std::size_t p = degreeOf(a);
    const double shift = a.knots.back() - b.knots.front();
    a.knots.pop_back();
    for (std::size_t i = p + 1; i < b.knots.size(); ++i) {
        a.knots.push_back(b.knots[i] + shift);
    }
    a.controls.insert(a.controls.end(), b.controls.begin() + 1, b.controls.end());
    if (!a.weights.empty()) {
        const double ratio = a.weights.back() / b.weights.front();
        for (std::size_t i = 1; i < b.weights.size(); ++i) {
            a.weights.push_back(b.weights[i] * ratio);
        }
    }
    return a;
}

} // namespace

KnotSpacing Spline::knotSpacing() const noexcept {
    const std::size_t pieces = closed ? fitPoints.size() : fitPoints.size() - 1;
    if (fitPoints.size() < 2 || knots.size() != pieces + 7) {
        return KnotSpacing::Chord;
    }
    for (const auto spacing : {KnotSpacing::Chord, KnotSpacing::SquareRoot, KnotSpacing::Uniform}) {
        double unit = 0.0;
        bool fits = true;
        for (std::size_t i = 0; i < pieces && fits; ++i) {
            const double ratio = (knots[i + 4] - knots[i + 3]) / knotStep(fitPoints[i], fitPoints[(i + 1) % fitPoints.size()], spacing);
            unit = i == 0 ? ratio : unit;
            fits = std::abs(ratio - unit) <= 1e-6 * unit;
        }
        if (fits) {
            return spacing;
        }
    }
    return KnotSpacing::Chord;
}

std::optional<Spline> Spline::throughPoints(std::span<const Vec2> points, bool closed, KnotSpacing spacing) {
    Spline out;
    out.closed = closed;
    out.fitPoints = withoutRepeats(points, closed);
    const auto& fit = out.fitPoints;
    const std::size_t n = fit.size();
    if (n < (closed ? 3U : 2U)) {
        return std::nullopt;
    }
    const std::size_t pieces = closed ? n : n - 1;
    std::vector<double> at{0.0};
    for (std::size_t i = 0; i < pieces; ++i) {
        at.push_back(at.back() + knotStep(fit[i], fit[(i + 1) % n], spacing));
    }
    const auto tangents = smoothTangents(fit, at, closed);

    out.knots.assign(3, at.front());
    out.knots.insert(out.knots.end(), at.begin(), at.end());
    out.knots.insert(out.knots.end(), 3, at.back());
    for (std::size_t j = 0; j < pieces + 3; ++j) {
        // Control point j is the polar form of any piece near it.
        const std::size_t i = std::min(j > 0 ? j - 1 : 0, pieces - 1);
        const double step = at[i + 1] - at[i];
        const Vec2 a = fit[i];
        const Vec2 b = fit[(i + 1) % n];
        const std::array bezier{a, a + tangents[i] * (step / 3.0), b - tangents[(i + 1) % n] * (step / 3.0), b};
        const auto local = [&](std::size_t knot) { return (out.knots[knot] - at[i]) / step; };
        out.controls.push_back(blossom(bezier, {local(j + 1), local(j + 2), local(j + 3)}));
    }
    return out;
}

Spline Spline::fromLine(const Vec2& start, const Vec2& end) {
    Spline out;
    out.degree = 1;
    out.controls = {start, end};
    out.knots = {0.0, 0.0, 1.0, 1.0};
    return out;
}

Spline Spline::fromEllipse(const Ellipse& ellipse) {
    // Rational quadratics, a quarter each at most.
    const double sweep = ellipse.sweepRadians();
    const int pieces = std::max(1, static_cast<int>(std::ceil(sweep / (0.5 * kPi) - 1e-9)));
    const double step = sweep / pieces;
    const double from = ellipse.startParam.radians();
    const double w = std::cos(0.5 * step);
    const auto at = [&](double t) { return ellipse.pointAt(Angle::fromRadians(from + t)); };
    Spline out;
    out.degree = 2;
    out.closed = ellipse.isFull();
    out.controls = {at(0.0)};
    out.weights = {1.0};
    out.knots.assign(3, 0.0);
    for (int i = 0; i < pieces; ++i) {
        out.controls.push_back(ellipse.center + (at((i + 0.5) * step) - ellipse.center) / w);
        out.controls.push_back(i + 1 == pieces && out.closed ? out.controls.front() : at((i + 1) * step));
        out.weights.push_back(w);
        out.weights.push_back(1.0);
        out.knots.insert(out.knots.end(), i + 1 == pieces ? 3 : 2, (i + 1) * step);
    }
    return out;
}

Spline Spline::reversed() const {
    Spline out = *this;
    std::ranges::reverse(out.controls);
    std::ranges::reverse(out.weights);
    std::ranges::reverse(out.fitPoints);
    std::ranges::reverse(out.knots);
    const double sum = knots.front() + knots.back();
    for (auto& k : out.knots) {
        k = sum - k;
    }
    return out;
}

std::optional<Spline> Spline::chained(std::span<const Spline> pieces) {
    if (pieces.empty()) {
        return std::nullopt;
    }
    const int top = std::ranges::max(pieces, {}, &Spline::degree).degree;
    const bool weighted = std::ranges::any_of(pieces, [](const Spline& s) { return !s.weights.empty(); });
    std::optional<Spline> out;
    const auto add = [&](Spline piece) {
        if (weighted && piece.weights.empty()) {
            piece.weights.assign(piece.controls.size(), 1.0);
        }
        out = out ? joined(std::move(*out), piece) : std::move(piece);
    };
    for (const auto& piece : pieces) {
        if (piece.degree == top) {
            if (auto whole = piece.part(piece.startParam(), piece.endParam())) { // with its ends clamped
                add(std::move(*whole));
            }
            continue;
        }
        // The degree goes up one Bezier curve at a time.
        const auto params = sampleParams(piece, 1);
        for (std::size_t i = 0; i + 1 < params.size(); ++i) {
            const auto bezier = piece.part(params[i], params[i + 1]);
            if (!bezier) {
                continue;
            }
            std::vector<Weighted> net;
            for (std::size_t j = 0; j < bezier->controls.size(); ++j) {
                net.push_back(weightedControl(*bezier, j));
            }
            for (int p = piece.degree; p < top; ++p) {
                auto next = net;
                next.push_back(net.back());
                for (std::size_t j = 1; j < net.size(); ++j) {
                    next[j] = mix(net[j], net[j - 1], static_cast<double>(j) / (p + 1));
                }
                net = std::move(next);
            }
            Spline raised;
            raised.degree = top;
            for (const auto& c : net) {
                raised.controls.push_back(c.p / c.w);
                if (weighted) {
                    raised.weights.push_back(c.w);
                }
            }
            raised.knots.assign(net.size(), params[i]);
            raised.knots.insert(raised.knots.end(), net.size(), params[i + 1]);
            add(std::move(raised));
        }
    }
    return out;
}

std::optional<Spline> Spline::fromControls(std::span<const Vec2> points, bool closed) {
    Spline out;
    out.closed = closed;
    out.controls = withoutRepeats(points, closed);
    const std::size_t n = out.controls.size();
    if (n < (closed ? 3U : 2U)) {
        return std::nullopt;
    }
    const std::size_t p = closed ? 3 : std::min<std::size_t>(3, n - 1);
    out.degree = static_cast<int>(p);
    if (closed) {
        // Even knots, and the first points once more at the end.
        for (std::size_t i = 0; i < p; ++i) {
            out.controls.push_back(out.controls[i]);
        }
        for (std::size_t i = 0; i < n + 2 * p + 1; ++i) {
            out.knots.push_back(static_cast<double>(i) - static_cast<double>(p));
        }
        return out;
    }
    for (std::size_t i = 0; i < n + p + 1; ++i) {
        out.knots.push_back(static_cast<double>(std::clamp(i, p, n) - p));
    }
    return out;
}

bool Spline::isValid() const noexcept {
    const auto finite = [](const Vec2& v) { return std::isfinite(v.x) && std::isfinite(v.y); };
    return degree >= 1 && degree <= kMaxDegree && controls.size() > degreeOf(*this)
        && knots.size() == controls.size() + degreeOf(*this) + 1 && std::ranges::all_of(controls, finite)
        && std::ranges::all_of(fitPoints, finite)
        && std::ranges::all_of(knots, [](double k) { return std::isfinite(k); }) && std::ranges::is_sorted(knots)
        && startParam() < endParam()
        && (weights.empty()
            || (weights.size() == controls.size()
                && std::ranges::all_of(weights, [](double w) { return std::isfinite(w) && w > 0.0; })));
}

double Spline::startParam() const noexcept {
    return knots[degreeOf(*this)];
}

double Spline::endParam() const noexcept {
    return knots[controls.size()];
}

Vec2 Spline::pointAt(double param) const noexcept {
    return evaluate(*this, param).point;
}

Vec2 Spline::tangentAt(double param) const noexcept {
    return evaluate(*this, param).tangent;
}

Vec2 Spline::startPoint() const noexcept {
    return pointAt(startParam());
}

Vec2 Spline::endPoint() const noexcept {
    return pointAt(endParam());
}

double Spline::length() const {
    return integral(*this, [](const Sample& s) { return s.tangent.length(); });
}

double Spline::area() const {
    const Vec2 origin = startPoint();
    return 0.5 * std::abs(integral(*this, [&](const Sample& s) { return (s.point - origin).cross(s.tangent); }));
}

std::vector<Vec2> Spline::flattened(double tolerance) const {
    constexpr int kMostHalvings = 8;
    std::vector<Vec2> out{startPoint()};
    const auto add = [&](auto& self, double u0, const Vec2& a, double u1, const Vec2& b, int depth) -> void {
        const double middle = 0.5 * (u0 + u1);
        const Vec2 m = pointAt(middle);
        if (depth < kMostHalvings && LineSegment{a, b}.distanceToPoint(m) > tolerance) {
            self(self, u0, a, middle, m, depth + 1);
            self(self, middle, m, u1, b, depth + 1);
        } else {
            out.push_back(b);
        }
    };
    // Two pieces to start with, so an S inside a span is not taken for a line.
    const auto params = sampleParams(*this, degree == 1 ? 1 : 2);
    for (std::size_t i = 0; i + 1 < params.size(); ++i) {
        add(add, params[i], out.back(), params[i + 1], pointAt(params[i + 1]), 0);
    }
    return out;
}

Polyline arcChain(
    std::vector<double> params,
    std::span<const double> alsoAt,
    bool closed,
    const std::function<Vec2(double)>& pointAt
) {
    const double least = (params.back() - params.front()) * 1e-9;
    for (const double u : alsoAt) {
        const auto next = std::ranges::lower_bound(params, u);
        if (next == params.end() || next == params.begin()) {
            continue; // the ends are there already
        }
        if (*next - u > least && u - *std::prev(next) > least) {
            params.insert(next, u);
        }
    }
    Polyline out;
    const Vec2 end = pointAt(params.back());
    out.closed = closed && areClose(pointAt(params.front()), end, 1e-6);
    for (std::size_t i = 0; i + 1 < params.size(); ++i) {
        const Vec2 a = pointAt(params[i]);
        const Vec2 b = pointAt(params[i + 1]);
        if (a.distanceSquaredTo(b) <= 0.0) {
            continue;
        }
        // Seen from any point of the arc, its chord takes an angle that is
        // half a turn less half the sweep.
        const Vec2 m = pointAt(0.5 * (params[i] + params[i + 1]));
        const double seen = std::abs(std::atan2((a - m).cross(b - m), (a - m).dot(b - m)));
        out.vertices.emplace_back(a, std::copysign(std::tan(0.5 * (kPi - seen)), -(b - a).cross(m - a)));
    }
    if (!out.closed) {
        out.vertices.emplace_back(end);
    }
    return out;
}

std::vector<double> refinedForArcs(
    std::span<const double> params, double tolerance, const std::function<Vec2(double)>& pointAt
) {
    constexpr int kMostHalvings = 12;
    std::vector<double> out;
    const auto add = [&](auto& self, double from, double to, int depth) -> void {
        const Polyline arc = arcChain({from, to}, {}, false, pointAt);
        const auto isOff = [&](double at) {
            return arc.distanceToPoint(pointAt(from + (to - from) * at)) > tolerance;
        };
        if (depth < kMostHalvings && arc.vertices.size() == 2 && (isOff(0.25) || isOff(0.75))) {
            const double middle = 0.5 * (from + to);
            self(self, from, middle, depth + 1);
            self(self, middle, to, depth + 1);
        } else {
            out.push_back(to);
        }
    };
    out.push_back(params.front());
    for (std::size_t i = 0; i + 1 < params.size(); ++i) {
        add(add, params[i], params[i + 1], 0);
    }
    return out;
}

Polyline Spline::toArcsWithin(double tolerance, std::span<const double> alsoAt) const {
    const auto at = [this](double u) { return pointAt(u); };
    return arcChain(refinedForArcs(sampleParams(*this, degree == 1 ? 1 : 2), tolerance, at), alsoAt, closed, at);
}

Polyline Spline::toArcs(std::span<const double> alsoAt) const {
    // Fewer per span when there are many: those bend little.
    const int perSpan = degree == 1 ? 1 : controls.size() > 200 ? 4 : 12;
    return arcChain(sampleParams(*this, perSpan), alsoAt, closed, [this](double u) { return pointAt(u); });
}

BoundingBox Spline::boundingBox() const noexcept {
    const auto params = sampleParams(*this, 8);
    auto before = evaluate(*this, params.front());
    BoundingBox box = BoundingBox::fromTwoPoints(before.point, before.point);
    for (std::size_t i = 1; i < params.size(); ++i) {
        const auto sample = evaluate(*this, params[i]);
        box.expandToInclude(sample.point);
        const auto turn = [&](double Vec2::* axis) {
            if (before.tangent.*axis * (sample.tangent.*axis) < 0.0) {
                box.expandToInclude(pointAt(bisect(
                    params[i - 1], params[i], before.tangent.*axis < 0.0,
                    [&](double u) { return tangentAt(u).*axis; }
                )));
            }
        };
        turn(&Vec2::x);
        turn(&Vec2::y);
        before = sample;
    }
    return box;
}

double Spline::closestParam(const Vec2& point) const noexcept {
    const auto params = sampleParams(*this, 8);
    std::size_t best = 0;
    double nearest = std::numeric_limits<double>::max();
    for (std::size_t i = 0; i < params.size(); ++i) {
        const double d = pointAt(params[i]).distanceSquaredTo(point);
        if (d < nearest) {
            nearest = d;
            best = i;
        }
    }
    double result = params[best];
    // Down the slope to a neighbour; bisecting the slope is more exact than
    // comparing distances.
    const auto slope = [&](double u) {
        const auto s = evaluate(*this, u);
        return (s.point - point).dot(s.tangent);
    };
    const auto refine = [&](std::size_t from, std::size_t to) {
        const double low = params[from];
        const double high = params[to];
        if (slope(low) < 0.0 && slope(high) > 0.0) {
            const double u = bisect(low, high, true, slope);
            const double d = pointAt(u).distanceSquaredTo(point);
            if (d < nearest) {
                nearest = d;
                result = u;
            }
        }
    };
    const std::size_t last = params.size() - 1;
    if (best > 0) {
        refine(best - 1, best);
    }
    if (best < last) {
        refine(best, best + 1);
    }
    if (closed && best == 0) {
        refine(last - 1, last); // the other side of the seam
    }
    return result;
}

Vec2 Spline::closestPoint(const Vec2& point) const noexcept {
    return pointAt(closestParam(point));
}

double Spline::distanceToPoint(const Vec2& point) const noexcept {
    return closestPoint(point).distanceTo(point);
}

std::vector<Vec2> Spline::perpendicularPointsFrom(const Vec2& from) const {
    return pointsWhereZero(*this, [&](const Sample& s) { return (s.point - from).dot(s.tangent.normalized()); });
}

std::vector<Vec2> Spline::tangentPointsFrom(const Vec2& from) const {
    return pointsWhereZero(*this, [&](const Sample& s) { return (s.point - from).cross(s.tangent.normalized()); });
}

std::optional<Spline> Spline::part(double from, double to) const {
    const double start = startParam();
    const double end = endParam();
    const double least = (end - start) * 1e-10;
    if (closed && from > to) {
        auto head = part(from, end);
        const auto tail = part(start, to);
        if (!head || !tail) {
            return head ? head : tail;
        }
        return joined(std::move(*head), *tail);
    }
    // Cut exactly at a knot when one is there already.
    const auto snapped = [&](double u) {
        u = std::clamp(u, start, end);
        const auto near = std::ranges::find_if(knots, [&](double k) { return std::abs(k - u) <= least; });
        return near != knots.end() ? std::clamp(*near, start, end) : u;
    };
    from = snapped(from);
    to = snapped(to);
    if (to - from <= least) {
        return std::nullopt;
    }
    const std::size_t p = degreeOf(*this);
    Net net{p, {}, knots};
    for (std::size_t i = 0; i < controls.size(); ++i) {
        net.controls.push_back(weightedControl(*this, i));
    }
    net.split(from);
    net.split(to);
    const auto lastFrom = static_cast<std::size_t>(std::ranges::upper_bound(net.knots, from) - net.knots.begin()) - 1;
    const auto firstTo = static_cast<std::size_t>(std::ranges::lower_bound(net.knots, to) - net.knots.begin());

    Spline out;
    out.degree = degree;
    for (std::size_t i = lastFrom - p; i < firstTo; ++i) {
        const auto& c = net.controls[i];
        out.controls.push_back(c.p / c.w);
        if (!weights.empty()) {
            out.weights.push_back(c.w);
        }
    }
    out.knots.assign(p + 1, from);
    for (std::size_t i = lastFrom + 1; i < firstTo; ++i) {
        out.knots.push_back(net.knots[i]);
    }
    out.knots.insert(out.knots.end(), p + 1, to);
    return out;
}

namespace {

/// How far on the repeated control points of a closed curve are: the first
/// ones again (even knots), or only the first at the end. 0 when none are.
std::size_t repeatOf(const Spline& s) {
    if (!s.closed) {
        return 0;
    }
    const std::size_t n = s.controls.size();
    const std::size_t p = degreeOf(s);
    if (n > 2 * p) {
        const auto wrapped = std::span{s.controls}.last(p);
        if (std::ranges::equal(std::span{s.controls}.first(p), wrapped, [](const Vec2& a, const Vec2& b) {
                return areClose(a, b);
            })) {
            return n - p;
        }
    }
    return areClose(s.controls.front(), s.controls.back()) ? n - 1 : 0;
}

} // namespace

std::vector<Vec2> Spline::gripPoints() const {
    if (!fitPoints.empty()) {
        return fitPoints;
    }
    const std::size_t repeat = repeatOf(*this);
    auto grips = controls;
    if (repeat > 0) {
        grips.resize(repeat);
    }
    return grips;
}

Spline Spline::withGripMoved(std::size_t grip, const Vec2& to) const {
    if (!fitPoints.empty()) {
        if (grip >= fitPoints.size()) {
            return *this;
        }
        auto points = fitPoints;
        points[grip] = to;
        auto moved = throughPoints(points, closed, knotSpacing());
        // A point dragged onto its neighbour would vanish for good.
        return moved && moved->fitPoints.size() == points.size() ? std::move(*moved) : *this;
    }
    const std::size_t repeat = repeatOf(*this);
    Spline result = *this;
    for (std::size_t i = grip; i < result.controls.size(); i += repeat) {
        result.controls[i] = to;
        if (repeat == 0) {
            break;
        }
    }
    return result;
}

std::vector<Vec2> intersectLineSpline(const Vec2& a, const Vec2& b, const Spline& spline) {
    const Vec2 along = (b - a).normalized();
    if (along.lengthSquared() <= 0.0) {
        return {};
    }
    return pointsWhereZero(spline, [&](const Sample& s) { return along.cross(s.point - a); });
}

std::vector<Vec2> intersectSegmentSpline(const LineSegment& segment, const Spline& spline) {
    if (!segment.boundingBox().inflated(kSamePoint).intersects(spline.boundingBox())) {
        return {};
    }
    auto hits = intersectLineSpline(segment.start, segment.end, spline);
    std::erase_if(hits, [&](const Vec2& p) { return segment.distanceToPoint(p) > kSamePoint; });
    return hits;
}

std::vector<Vec2> intersectCircleSpline(const Circle& circle, const Spline& spline) {
    if (!circle.boundingBox().inflated(kSamePoint).intersects(spline.boundingBox())) {
        return {};
    }
    return pointsWhereZero(spline, [&](const Sample& s) { return s.point.distanceTo(circle.center) - circle.radius; });
}

std::vector<Vec2> intersectArcSpline(const Arc& arc, const Spline& spline) {
    auto hits = intersectCircleSpline(Circle{arc.center, arc.radius}, spline);
    std::erase_if(hits, [&](const Vec2& p) { return arc.distanceToPoint(p) > kSamePoint; });
    return hits;
}

std::vector<Vec2> intersectEllipseSpline(const Ellipse& ellipse, const Spline& spline) {
    if (!ellipse.boundingBox().inflated(kSamePoint).intersects(spline.boundingBox())) {
        return {};
    }
    const Vec2 major = ellipse.majorAxis / ellipse.majorAxis.lengthSquared();
    const Vec2 minor = ellipse.minorAxis() / ellipse.minorAxis().lengthSquared();
    auto hits = pointsWhereZero(spline, [&](const Sample& s) {
        const Vec2 d = s.point - ellipse.center;
        return (Vec2{d.dot(major), d.dot(minor)}.length() - 1.0) * ellipse.minorRadius();
    });
    std::erase_if(hits, [&](const Vec2& p) { return ellipse.distanceToPoint(p) > kSamePoint; });
    return hits;
}

std::vector<Vec2> intersectSplineSpline(const Spline& a, const Spline& b) {
    if (!a.boundingBox().inflated(kSamePoint).intersects(b.boundingBox())) {
        return {};
    }
    std::vector<Vec2> out;
    // An end lying on the other curve crosses no chord of it.
    for (const Vec2& p : {a.startPoint(), a.endPoint()}) {
        if (b.distanceToPoint(p) <= kSamePoint) {
            addPoint(out, p);
        }
    }
    for (const Vec2& p : {b.startPoint(), b.endPoint()}) {
        if (a.distanceToPoint(p) <= kSamePoint) {
            addPoint(out, p);
        }
    }

    // Chords in bundles, so long curves are not compared chord by chord.
    constexpr int kPerSpan = 16;
    struct Bundle {
        std::array<double, kPerSpan + 1> at;
        std::array<Vec2, kPerSpan + 1> points;
        BoundingBox box;
    };
    const auto bundlesOf = [](const Spline& s) {
        const auto params = sampleParams(s, kPerSpan);
        std::vector<Bundle> bundles;
        for (std::size_t i = 0; i + kPerSpan < params.size(); i += kPerSpan) {
            Bundle bundle;
            for (std::size_t j = 0; j <= kPerSpan; ++j) {
                bundle.at[j] = params[i + j];
                bundle.points[j] = s.pointAt(params[i + j]);
                bundle.box.expandToInclude(bundle.points[j]);
            }
            bundle.box = bundle.box.inflated(0.05 * std::max(bundle.box.width(), bundle.box.height()));
            bundles.push_back(bundle);
        }
        return bundles;
    };
    const auto refine = [&](double u, double v) {
        for (int i = 0; i < 12; ++i) {
            const auto p = evaluate(a, u);
            const auto q = evaluate(b, v);
            const Vec2 gap = q.point - p.point;
            const double det = p.tangent.cross(q.tangent);
            if (std::abs(det) <= 1e-14 * p.tangent.length() * q.tangent.length()) {
                break;
            }
            u = std::clamp(u + gap.cross(q.tangent) / det, a.startParam(), a.endParam());
            v = std::clamp(v + gap.cross(p.tangent) / det, b.startParam(), b.endParam());
        }
        const Vec2 p = a.pointAt(u);
        if (p.distanceTo(b.pointAt(v)) <= kSamePoint) {
            addPoint(out, p);
        }
    };
    const auto second = bundlesOf(b);
    for (const auto& f : bundlesOf(a)) {
        for (const auto& g : second) {
            if (!f.box.intersects(g.box)) {
                continue;
            }
            for (std::size_t i = 0; i < kPerSpan; ++i) {
                const Vec2 r = f.points[i + 1] - f.points[i];
                for (std::size_t j = 0; j < kPerSpan; ++j) {
                    const Vec2 s = g.points[j + 1] - g.points[j];
                    const double det = r.cross(s);
                    if (det == 0.0) {
                        continue;
                    }
                    const Vec2 between = g.points[j] - f.points[i];
                    const double t = between.cross(s) / det;
                    const double w = between.cross(r) / det;
                    constexpr double kSlack = 0.1; // the curves leave their chords a little
                    if (t >= -kSlack && t <= 1.0 + kSlack && w >= -kSlack && w <= 1.0 + kSlack) {
                        refine(f.at[i] + t * (f.at[i + 1] - f.at[i]), g.at[j] + w * (g.at[j + 1] - g.at[j]));
                    }
                }
            }
        }
    }
    return out;
}

} // namespace microcad::core::geometry
