#include <microcad/core/model/EditGeometry.hpp>

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/Intersections.hpp>
#include <microcad/core/geometry/Spline.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>
#include <type_traits>
#include <variant>

namespace microcad::core::model {

namespace {

namespace geo = geometry;
using geo::Angle;
using geo::Vec2;

constexpr double kParamEps = 1e-9; // along a segment, where 1 = whole segment
constexpr double kLengthEps = 1e-9;

std::unexpected<EditError> fail(std::string message) {
    return std::unexpected{EditError{std::move(message)}};
}

template <typename... Fs>
struct Overloaded : Fs... {
    using Fs::operator()...;
};

// ---------------------------------------------------------------------------
// Path: every object as a chain of straight or arc segments (DXF bulges).
// A position on a path is a parameter s in [0, n]: segment floor(s), and the
// fraction s - floor(s) along it (by length for lines, by angle for arcs).
// ---------------------------------------------------------------------------

struct Segment {
    Vec2 a;
    Vec2 b;
    double bulge{0.0};

    [[nodiscard]] bool isArc() const noexcept { return !geo::isZero(bulge, 1e-12); }
    /// Signed included angle: > 0 counter-clockwise.
    [[nodiscard]] double sweep() const noexcept { return 4.0 * std::atan(bulge); }

    [[nodiscard]] Vec2 center() const noexcept {
        const Vec2 chord = b - a;
        const double length = chord.length();
        return geo::midpoint(a, b) + chord.perpCcw() / length * (0.5 * length / std::tan(0.5 * sweep()));
    }
    [[nodiscard]] double radius() const noexcept { return a.distanceTo(center()); }

    [[nodiscard]] Vec2 pointAt(double t) const noexcept {
        if (!isArc()) {
            return geo::lerp(a, b, t);
        }
        const Vec2 c = center();
        return c + (a - c).rotated(Angle::fromRadians(sweep() * t));
    }

    /// Parameter of a point on the segment's line or circle. Not clamped: for
    /// lines it may be negative or above 1, for arcs it is in [0, 2π/|sweep|).
    [[nodiscard]] double paramOf(const Vec2& p) const noexcept {
        if (!isArc()) {
            return geo::LineSegment{a, b}.projectParameter(p);
        }
        const Vec2 c = center();
        const Vec2 from = a - c;
        const Vec2 to = p - c;
        double turn = std::atan2(from.cross(to), from.dot(to)); // (-π, π]
        const double s = sweep();
        if (s < 0.0) {
            turn = -turn;
        }
        if (turn < -1e-12) {
            turn += geo::kTwoPi;
        }
        return turn / std::abs(s);
    }

    [[nodiscard]] Segment sub(double t0, double t1) const noexcept {
        Segment out{pointAt(t0), pointAt(t1), 0.0};
        if (isArc()) {
            out.bulge = std::tan(sweep() * (t1 - t0) / 4.0);
        }
        return out;
    }

    [[nodiscard]] Segment reversed() const noexcept { return Segment{b, a, -bulge}; }

    [[nodiscard]] double length() const noexcept {
        return isArc() ? radius() * std::abs(sweep()) : a.distanceTo(b);
    }
};

// Ellipses only ever cut or bound other objects; they have no Path. Neither
// have splines, which are cut by parameter instead.
using Primitive = std::variant<geo::LineSegment, geo::Arc, geo::Circle, geo::Ellipse, geo::Spline>;

Primitive primitiveOf(const Segment& seg) {
    if (!seg.isArc()) {
        return geo::LineSegment{seg.a, seg.b};
    }
    const Vec2 c = seg.center();
    const double r = seg.a.distanceTo(c);
    const Angle from = (seg.a - c).angle();
    const Angle to = (seg.b - c).angle();
    return seg.sweep() > 0.0 ? geo::Arc{c, r, from, to} : geo::Arc{c, r, to, from};
}

struct Path {
    std::vector<Segment> segments;
    bool closed{false};

    [[nodiscard]] double size() const noexcept { return static_cast<double>(segments.size()); }

    [[nodiscard]] Vec2 front() const { return segments.front().a; }
    [[nodiscard]] Vec2 back() const { return segments.back().b; }

    /// Parameter of the point of the path closest to p.
    [[nodiscard]] double closestParam(const Vec2& p) const {
        double bestParam = 0.0;
        double bestDistance = std::numeric_limits<double>::max();
        for (std::size_t i = 0; i < segments.size(); ++i) {
            const auto& seg = segments[i];
            double t = 0.0;
            if (seg.isArc()) {
                const auto arc = std::get<geo::Arc>(primitiveOf(seg));
                t = std::clamp(seg.paramOf(arc.closestPoint(p)), 0.0, 1.0);
            } else {
                t = geo::LineSegment{seg.a, seg.b}.clampedParameter(p);
            }
            const double distance = seg.pointAt(t).distanceTo(p);
            if (distance < bestDistance) {
                bestDistance = distance;
                bestParam = static_cast<double>(i) + t;
            }
        }
        return bestParam;
    }

    /// The part from s0 to s1 (s0 < s1), as an open path.
    [[nodiscard]] Path extract(double s0, double s1) const {
        Path out;
        const auto first = static_cast<std::size_t>(std::max(0.0, std::floor(s0)));
        for (std::size_t i = first; i < segments.size(); ++i) {
            const double base = static_cast<double>(i);
            if (base >= s1) {
                break;
            }
            const double t0 = std::max(s0 - base, 0.0);
            const double t1 = std::min(s1 - base, 1.0);
            if (t1 - t0 > kParamEps) {
                out.segments.push_back(segments[i].sub(t0, t1));
            }
        }
        return out;
    }

    /// Closed paths: from s0 forward through the seam to s1.
    [[nodiscard]] Path extractWrapping(double s0, double s1) const {
        if (s0 < s1) {
            return extract(s0, s1);
        }
        Path out = extract(s0, size());
        const Path rest = extract(0.0, s1);
        out.segments.insert(out.segments.end(), rest.segments.begin(), rest.segments.end());
        return out;
    }

    [[nodiscard]] Path reversed() const {
        Path out;
        out.closed = closed;
        for (auto it = segments.rbegin(); it != segments.rend(); ++it) {
            out.segments.push_back(it->reversed());
        }
        return out;
    }

    [[nodiscard]] double length() const {
        double total = 0.0;
        for (const auto& seg : segments) {
            total += seg.length();
        }
        return total;
    }
};

enum class SourceKind { Line, Arc, Circle, Polyline };

/// A path plus what it was made from, to turn pieces back into the same kind.
struct Shape {
    Path path;
    SourceKind kind{SourceKind::Line};
    Vec2 center{};   // arcs and circles
    double radius{}; // arcs and circles
};

Shape shapeOf(const EntityGeometry& geometry) {
    return std::visit(
        Overloaded{
            [](const geo::LineSegment& g) {
                return Shape{Path{{Segment{g.start, g.end, 0.0}}, false}, SourceKind::Line};
            },
            [](const geo::Arc& g) {
                const double sweep = g.sweepAngle().radians();
                return Shape{Path{{Segment{g.startPoint(), g.endPoint(), std::tan(sweep / 4.0)}}, false},
                             SourceKind::Arc, g.center, g.radius};
            },
            [](const geo::Circle& g) {
                // Two half circles, counter-clockwise from angle 0.
                const Vec2 east = g.center + Vec2{g.radius, 0.0};
                const Vec2 west = g.center - Vec2{g.radius, 0.0};
                return Shape{Path{{Segment{east, west, 1.0}, Segment{west, east, 1.0}}, true},
                             SourceKind::Circle, g.center, g.radius};
            },
            [](const geo::Polyline& g) {
                Shape shape{Path{{}, g.closed}, SourceKind::Polyline};
                const std::size_t n = g.vertices.size();
                const std::size_t count = g.closed ? n : (n == 0 ? 0 : n - 1);
                for (std::size_t i = 0; i < count; ++i) {
                    const auto& v = g.vertices[i];
                    shape.path.segments.push_back(Segment{v.position, g.vertices[(i + 1) % n].position, v.bulge});
                }
                return shape;
            },
            // Not edited piece by piece (yet): no path.
            [](const geo::Point&) { return Shape{}; },
            [](const geo::Ellipse&) { return Shape{}; },
            [](const geo::Text&) { return Shape{}; },
            [](const geo::Dimension&) { return Shape{}; },
            [](const geo::Leader&) { return Shape{}; },
            [](const geo::Table&) { return Shape{}; },
            [](const geo::Hatch&) { return Shape{}; },
            [](const geo::Spline&) { return Shape{}; },
            [](const Insert&) { return Shape{}; },
            [](const SheetView&) { return Shape{}; },
        },
        geometry
    );
}

/// A piece of a shape as an object of the same kind (circles give arcs).
std::optional<EntityGeometry> geometryOf(const Shape& shape, const Path& piece) {
    if (piece.segments.empty() || piece.length() <= kLengthEps) {
        return std::nullopt;
    }
    switch (shape.kind) {
        case SourceKind::Line:
            return geo::LineSegment{piece.front(), piece.back()};
        case SourceKind::Arc:
        case SourceKind::Circle:
            // Arc and circle paths run counter-clockwise.
            return geo::Arc{shape.center, shape.radius, (piece.front() - shape.center).angle(),
                            (piece.back() - shape.center).angle()};
        case SourceKind::Polyline: {
            geo::Polyline out;
            out.closed = piece.closed;
            for (const auto& seg : piece.segments) {
                out.vertices.emplace_back(seg.a, seg.bulge);
            }
            if (!piece.closed) {
                out.vertices.emplace_back(piece.back(), 0.0);
            }
            return out;
        }
    }
    return std::nullopt;
}

std::vector<Primitive> primitivesOf(const EntityGeometry& geometry) {
    if (const auto* view = std::get_if<SheetView>(&geometry)) {
        return primitivesOf(view->outline());
    }
    if (std::holds_alternative<Insert>(geometry)) {
        Entity whole;
        whole.geometry = geometry;
        std::vector<Primitive> all;
        for (const auto& part : partsOf(whole)) {
            const auto some = primitivesOf(part.geometry);
            all.insert(all.end(), some.begin(), some.end());
        }
        return all;
    }
    if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        return {*circle};
    }
    if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        return {*arc};
    }
    if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
        return {*ellipse};
    }
    if (const auto* spline = std::get_if<geo::Spline>(&geometry)) {
        return {*spline};
    }
    std::vector<Primitive> out;
    for (const auto& seg : shapeOf(geometry).path.segments) {
        if (seg.a.distanceTo(seg.b) > kLengthEps) {
            out.push_back(primitiveOf(seg));
        }
    }
    return out;
}

template <typename T>
std::vector<Vec2> intersectSpline(const T& other, const geo::Spline& spline) {
    if constexpr (std::is_same_v<T, geo::LineSegment>) {
        return geo::intersectSegmentSpline(other, spline);
    } else if constexpr (std::is_same_v<T, geo::Arc>) {
        return geo::intersectArcSpline(other, spline);
    } else if constexpr (std::is_same_v<T, geo::Circle>) {
        return geo::intersectCircleSpline(other, spline);
    } else {
        return geo::intersectEllipseSpline(other, spline);
    }
}

std::vector<Vec2> intersect(const Primitive& first, const Primitive& second) {
    return std::visit(
        Overloaded{
            [](const geo::LineSegment& a, const geo::LineSegment& b) { return geo::intersectSegments(a, b); },
            [](const geo::LineSegment& a, const geo::Arc& b) { return geo::intersectSegmentArc(a, b); },
            [](const geo::LineSegment& a, const geo::Circle& b) { return geo::intersectSegmentCircle(a, b); },
            [](const geo::Arc& a, const geo::LineSegment& b) { return geo::intersectSegmentArc(b, a); },
            [](const geo::Arc& a, const geo::Arc& b) { return geo::intersectArcArc(a, b); },
            [](const geo::Arc& a, const geo::Circle& b) { return geo::intersectCircleArc(b, a); },
            [](const geo::Circle& a, const geo::LineSegment& b) { return geo::intersectSegmentCircle(b, a); },
            [](const geo::Circle& a, const geo::Arc& b) { return geo::intersectCircleArc(a, b); },
            [](const geo::Circle& a, const geo::Circle& b) { return geo::intersectCircleCircle(a, b); },
            [](const geo::LineSegment& a, const geo::Ellipse& b) { return geo::intersectSegmentEllipse(a, b); },
            [](const geo::Ellipse& a, const geo::LineSegment& b) { return geo::intersectSegmentEllipse(b, a); },
            [](const geo::Arc& a, const geo::Ellipse& b) { return geo::intersectArcEllipse(a, b); },
            [](const geo::Ellipse& a, const geo::Arc& b) { return geo::intersectArcEllipse(b, a); },
            [](const geo::Circle& a, const geo::Ellipse& b) { return geo::intersectCircleEllipse(a, b); },
            [](const geo::Ellipse& a, const geo::Circle& b) { return geo::intersectCircleEllipse(b, a); },
            [](const geo::Ellipse& a, const geo::Ellipse& b) { return geo::intersectEllipseEllipse(a, b); },
            [](const auto& a, const geo::Spline& b) { return intersectSpline(a, b); },
            [](const geo::Spline& a, const auto& b) { return intersectSpline(b, a); },
            [](const geo::Spline& a, const geo::Spline& b) { return geo::intersectSplineSpline(a, b); },
        },
        first,
        second
    );
}

/// Where the infinite line or full circle a segment lies on meets a primitive.
std::vector<Vec2> intersectCarrier(const Segment& seg, const Primitive& other) {
    if (seg.isArc()) {
        const geo::Circle circle{seg.center(), seg.radius()};
        return intersect(circle, other);
    }
    return std::visit(
        Overloaded{
            [&](const geo::LineSegment& s) -> std::vector<Vec2> {
                const auto hit = geo::intersectInfiniteLines(seg.a, seg.b, s.start, s.end);
                if (!hit) {
                    return {};
                }
                const double t = s.projectParameter(*hit);
                return t >= -kParamEps && t <= 1.0 + kParamEps ? std::vector<Vec2>{*hit} : std::vector<Vec2>{};
            },
            [&](const geo::Arc& arc) {
                std::vector<Vec2> out;
                for (const auto& p : geo::intersectLineCircle(seg.a, seg.b, geo::Circle{arc.center, arc.radius})) {
                    if (arc.containsAngle((p - arc.center).angle())) {
                        out.push_back(p);
                    }
                }
                return out;
            },
            [&](const geo::Circle& circle) { return geo::intersectLineCircle(seg.a, seg.b, circle); },
            [&](const geo::Ellipse& ellipse) { return geo::intersectLineEllipse(seg.a, seg.b, ellipse); },
            [&](const geo::Spline& spline) { return geo::intersectLineSpline(seg.a, seg.b, spline); },
        },
        other
    );
}

std::vector<Primitive> primitivesOf(std::span<const EntityGeometry> geometries) {
    std::vector<Primitive> out;
    for (const auto& geometry : geometries) {
        const auto prims = primitivesOf(geometry);
        out.insert(out.end(), prims.begin(), prims.end());
    }
    return out;
}

/// Sorted, without repeats.
std::vector<double> tidied(std::vector<double> params) {
    std::ranges::sort(params);
    const auto [first, last] = std::ranges::unique(params, [](double a, double b) { return b - a <= 1e-7; });
    params.erase(first, last);
    return params;
}

/// Parameters where the path is crossed by the cutters.
std::vector<double> cutParams(const Path& path, std::span<const EntityGeometry> cutters) {
    const auto cutterPrimitives = primitivesOf(cutters);
    std::vector<double> params;
    for (std::size_t i = 0; i < path.segments.size(); ++i) {
        const auto& seg = path.segments[i];
        if (seg.a.distanceTo(seg.b) <= kLengthEps) {
            continue;
        }
        const Primitive self = primitiveOf(seg);
        for (const auto& cutter : cutterPrimitives) {
            for (const auto& hit : intersect(self, cutter)) {
                const double t = seg.paramOf(hit);
                if (t >= -kParamEps && t <= 1.0 + kParamEps) {
                    double s = static_cast<double>(i) + std::clamp(t, 0.0, 1.0);
                    if (path.closed && s >= path.size() - kParamEps) {
                        s = 0.0; // the seam
                    }
                    params.push_back(s);
                }
            }
        }
    }
    return tidied(std::move(params));
}

/// A stretch of a path or spline; on a closed one `from` may be past `to`.
struct Stretch {
    double from;
    double to;
};

/// What TRIM leaves of a curve running over 0..size: `cuts` are where it is
/// crossed, `picked` is where it was pointed at.
std::expected<std::vector<Stretch>, EditError> stretchesAfterTrim(
    double size,
    bool closed,
    const std::vector<double>& cuts,
    double picked
) {
    if (!closed) {
        std::optional<double> lower;
        std::optional<double> upper;
        for (const double s : cuts) {
            if (s <= kParamEps || s >= size - kParamEps) {
                continue; // a cutter touching an end cuts nothing
            }
            if (s < picked) {
                lower = s;
            } else if (s > picked && !upper) {
                upper = s;
            }
        }
        if (!lower && !upper) {
            return fail("Ten fragment nie leży między krawędziami tnącymi.");
        }
        std::vector<Stretch> left;
        if (lower) {
            left.push_back({0.0, *lower});
        }
        if (upper) {
            left.push_back({*upper, size});
        }
        return left;
    }

    if (cuts.size() < 2) {
        return fail("Obiekt zamknięty trzeba przeciąć w co najmniej dwóch miejscach.");
    }
    // The cuts just before and after the pick, around the seam if needed.
    double lower = cuts.back();
    double upper = cuts.front();
    for (const double s : cuts) {
        if (s < picked) {
            lower = s;
        }
    }
    for (auto it = cuts.rbegin(); it != cuts.rend(); ++it) {
        if (*it > picked) {
            upper = *it;
        }
    }
    return std::vector{Stretch{upper, lower}};
}

/// What BREAK leaves between two picks (one and the same: a split there).
std::expected<std::vector<Stretch>, EditError> stretchesAfterBreak(double size, bool closed, double first, double second) {
    const bool samePoint = std::abs(first - second) <= kParamEps;
    if (closed) {
        if (samePoint) {
            return fail("Obiektu zamkniętego nie można przerwać w jednym punkcie.");
        }
        return std::vector{Stretch{second, first}};
    }
    if (samePoint && (first <= kParamEps || first >= size - kParamEps)) {
        return fail("Punkt przerwania leży na końcu obiektu.");
    }
    return std::vector{Stretch{0.0, std::min(first, second)}, Stretch{std::max(first, second), size}};
}

// Splines are cut over 0..1, whatever their knots.

double fractionAt(const geo::Spline& spline, const Vec2& p) {
    const double start = spline.startParam();
    return (spline.closestParam(p) - start) / (spline.endParam() - start);
}

std::vector<double> cutParams(const geo::Spline& spline, std::span<const EntityGeometry> cutters) {
    std::vector<double> params;
    for (const auto& cutter : primitivesOf(cutters)) {
        for (const auto& hit : intersect(spline, cutter)) {
            const double s = fractionAt(spline, hit);
            params.push_back(spline.closed && s >= 1.0 - kParamEps ? 0.0 : s);
        }
    }
    return tidied(std::move(params));
}

std::vector<EntityGeometry> piecesOf(const geo::Spline& spline, const std::vector<Stretch>& stretches) {
    const double start = spline.startParam();
    const double size = spline.endParam() - start;
    std::vector<EntityGeometry> out;
    for (const auto& [from, to] : stretches) {
        auto piece = spline.part(start + from * size, start + to * size);
        if (piece && piece->length() > kLengthEps) {
            out.emplace_back(std::move(*piece));
        }
    }
    return out;
}

std::vector<EntityGeometry> piecesOf(const Shape& shape, const std::vector<Stretch>& stretches) {
    std::vector<EntityGeometry> out;
    for (const auto& [from, to] : stretches) {
        const Path piece = shape.path.closed ? shape.path.extractWrapping(from, to) : shape.path.extract(from, to);
        if (auto geometry = geometryOf(shape, piece)) {
            out.push_back(std::move(*geometry));
        }
    }
    return out;
}

} // namespace

std::vector<Vec2> intersectGeometries(const EntityGeometry& a, const EntityGeometry& b) {
    std::vector<Vec2> out;
    const auto primsB = primitivesOf(b);
    for (const auto& primA : primitivesOf(a)) {
        for (const auto& primB : primsB) {
            for (const auto& p : intersect(primA, primB)) {
                const bool seen = std::ranges::any_of(out, [&](const Vec2& q) { return q.distanceTo(p) <= 1e-7; });
                if (!seen) {
                    out.push_back(p);
                }
            }
        }
    }
    return out;
}

// --- TRIM -------------------------------------------------------------------

std::expected<std::vector<EntityGeometry>, EditError> trimGeometry(
    const EntityGeometry& target,
    std::span<const EntityGeometry> cutters,
    const Vec2& pick
) {
    if (const auto* spline = std::get_if<geo::Spline>(&target)) {
        return stretchesAfterTrim(1.0, spline->closed, cutParams(*spline, cutters), fractionAt(*spline, pick))
            .transform([&](const auto& left) { return piecesOf(*spline, left); });
    }
    const Shape shape = shapeOf(target);
    const Path& path = shape.path;
    if (path.segments.empty()) {
        return fail("Tego obiektu nie można uciąć.");
    }
    return stretchesAfterTrim(path.size(), path.closed, cutParams(path, cutters), path.closestParam(pick))
        .transform([&](const auto& left) { return piecesOf(shape, left); });
}

// --- EXTEND -----------------------------------------------------------------

std::expected<EntityGeometry, EditError> extendGeometry(
    const EntityGeometry& target,
    std::span<const EntityGeometry> boundaries,
    const Vec2& pick
) {
    const Shape shape = shapeOf(target);
    if (shape.path.segments.empty()) {
        return fail("Tego obiektu nie można wydłużyć.");
    }
    if (shape.path.closed) {
        return fail("Obiektu zamkniętego nie można wydłużyć.");
    }
    // Work on the end nearer the pick: the start is extended on the reversed path.
    const bool atStart = shape.path.closestParam(pick) < shape.path.size() / 2.0;
    Path path = atStart ? shape.path.reversed() : shape.path;

    Segment& last = path.segments.back();
    const double fullTurn = last.isArc() ? geo::kTwoPi / std::abs(last.sweep()) : 0.0;
    std::optional<double> best;
    for (const auto& boundary : boundaries) {
        for (const auto& prim : primitivesOf(boundary)) {
            for (const auto& hit : intersectCarrier(last, prim)) {
                const double t = last.paramOf(hit);
                const bool ahead = t > 1.0 + kParamEps && (!last.isArc() || t < fullTurn - kParamEps);
                if (ahead && (!best || t < *best)) {
                    best = t;
                }
            }
        }
    }
    if (!best) {
        return fail("W tym kierunku nie ma krawędzi, do której można wydłużyć.");
    }
    last = last.sub(0.0, *best);
    if (atStart) {
        path = path.reversed();
    }
    auto geometry = geometryOf(shape, path);
    if (!geometry) {
        return fail("Nie udało się wydłużyć obiektu.");
    }
    return std::move(*geometry);
}

// --- BREAK ------------------------------------------------------------------

std::expected<std::vector<EntityGeometry>, EditError> breakGeometry(
    const EntityGeometry& target,
    const Vec2& first,
    const Vec2& second
) {
    std::expected<std::vector<EntityGeometry>, EditError> pieces;
    if (const auto* spline = std::get_if<geo::Spline>(&target)) {
        pieces = stretchesAfterBreak(1.0, spline->closed, fractionAt(*spline, first), fractionAt(*spline, second))
                     .transform([&](const auto& left) { return piecesOf(*spline, left); });
    } else {
        const Shape shape = shapeOf(target);
        const Path& path = shape.path;
        if (path.segments.empty()) {
            return fail("Tego obiektu nie można przerwać.");
        }
        pieces = stretchesAfterBreak(path.size(), path.closed, path.closestParam(first), path.closestParam(second))
                     .transform([&](const auto& left) { return piecesOf(shape, left); });
    }
    if (pieces && pieces->empty()) {
        return fail("Przerwanie usunęłoby cały obiekt.");
    }
    return pieces;
}

// --- FILLET / CHAMFER -------------------------------------------------------

namespace {

struct Corner {
    Vec2 point;    // where the infinite lines cross
    Vec2 firstDir; // unit, from the corner towards the kept part of the first line
    Vec2 secondDir;
    double firstReach; // how far the kept part reaches from the corner
    double secondReach;
};

std::expected<Corner, EditError> cornerOf(
    const geo::LineSegment& first,
    const Vec2& firstPick,
    const geo::LineSegment& second,
    const Vec2& secondPick
) {
    if (first.length() <= kLengthEps || second.length() <= kLengthEps) {
        return fail("Linia ma zerową długość.");
    }
    const auto point = geo::intersectInfiniteLines(first.start, first.end, second.start, second.end);
    if (!point) {
        return fail("Linie są równoległe.");
    }
    const auto keptDirection = [&](const geo::LineSegment& line, const Vec2& pick) {
        Vec2 dir = line.direction();
        // The pick, or failing that the farther end, says which side stays.
        Vec2 probe = pick - *point;
        if (probe.length() <= kLengthEps) {
            probe = (line.start.distanceTo(*point) > line.end.distanceTo(*point) ? line.start : line.end) - *point;
        }
        return probe.dot(dir) < 0.0 ? -dir : dir;
    };
    Corner corner{*point, keptDirection(first, firstPick), keptDirection(second, secondPick), 0.0, 0.0};
    corner.firstReach = std::max((first.start - *point).dot(corner.firstDir), (first.end - *point).dot(corner.firstDir));
    corner.secondReach =
        std::max((second.start - *point).dot(corner.secondDir), (second.end - *point).dot(corner.secondDir));
    return corner;
}

/// The line from its far end on the kept side to `newEnd`, keeping the
/// original direction of the line.
geo::LineSegment cutBack(const geo::LineSegment& line, const Vec2& corner, const Vec2& keptDir, const Vec2& newEnd) {
    const bool startIsFar = (line.start - corner).dot(keptDir) >= (line.end - corner).dot(keptDir);
    return startIsFar ? geo::LineSegment{line.start, newEnd} : geo::LineSegment{newEnd, line.end};
}

} // namespace

std::expected<CornerEdit, EditError> filletLines(
    const geo::LineSegment& first,
    const Vec2& firstPick,
    const geo::LineSegment& second,
    const Vec2& secondPick,
    double radius
) {
    if (radius < 0.0) {
        return fail("Promień nie może być ujemny.");
    }
    const auto corner = cornerOf(first, firstPick, second, secondPick);
    if (!corner) {
        return std::unexpected{corner.error()};
    }
    const Vec2 p = corner->point;
    if (geo::isZero(radius)) {
        return CornerEdit{cutBack(first, p, corner->firstDir, p), cutBack(second, p, corner->secondDir, p), std::nullopt};
    }
    const double cosPhi = std::clamp(corner->firstDir.dot(corner->secondDir), -1.0, 1.0);
    const double phi = std::acos(cosPhi);
    if (phi <= 1e-9 || phi >= geo::kPi - 1e-9) {
        return fail("Linie są współliniowe.");
    }
    const double tangentDistance = radius / std::tan(phi / 2.0);
    if (tangentDistance > corner->firstReach + kLengthEps || tangentDistance > corner->secondReach + kLengthEps) {
        return fail("Promień jest za duży dla tych linii.");
    }
    const Vec2 t1 = p + corner->firstDir * tangentDistance;
    const Vec2 t2 = p + corner->secondDir * tangentDistance;
    const Vec2 center = p + (corner->firstDir + corner->secondDir).normalized() * (radius / std::sin(phi / 2.0));

    // The fillet is the short arc between the tangent points (π - φ).
    const Angle a1 = (t1 - center).angle();
    const Angle a2 = (t2 - center).angle();
    const bool ccwFromFirst = geo::isClose(geo::ccwSweepRadians(a1, a2), geo::kPi - phi, 1e-6);
    const geo::Arc arc = ccwFromFirst ? geo::Arc{center, radius, a1, a2} : geo::Arc{center, radius, a2, a1};

    return CornerEdit{cutBack(first, p, corner->firstDir, t1), cutBack(second, p, corner->secondDir, t2), arc};
}

std::expected<CornerEdit, EditError> chamferLines(
    const geo::LineSegment& first,
    const Vec2& firstPick,
    const geo::LineSegment& second,
    const Vec2& secondPick,
    double firstDistance,
    double secondDistance
) {
    if (firstDistance < 0.0 || secondDistance < 0.0) {
        return fail("Odległość fazy nie może być ujemna.");
    }
    const auto corner = cornerOf(first, firstPick, second, secondPick);
    if (!corner) {
        return std::unexpected{corner.error()};
    }
    if (firstDistance > corner->firstReach + kLengthEps || secondDistance > corner->secondReach + kLengthEps) {
        return fail("Faza jest dłuższa niż linia.");
    }
    const Vec2 p = corner->point;
    const Vec2 c1 = p + corner->firstDir * firstDistance;
    const Vec2 c2 = p + corner->secondDir * secondDistance;
    std::optional<EntityGeometry> bevel;
    if (c1.distanceTo(c2) > kLengthEps) {
        bevel = geo::LineSegment{c1, c2};
    }
    return CornerEdit{cutBack(first, p, corner->firstDir, c1), cutBack(second, p, corner->secondDir, c2), bevel};
}

// --- JOIN -------------------------------------------------------------------

namespace {

EntityGeometry chainGeometry(const Path& chain, double tolerance) {
    const auto& segs = chain.segments;
    const bool closed = segs.size() > 1 && chain.front().distanceTo(chain.back()) <= tolerance;

    if (!closed) {
        // Collinear lines -> one line.
        const Vec2 overall = chain.back() - chain.front();
        const bool straight = std::ranges::all_of(segs, [&](const Segment& s) {
            const Vec2 d = s.b - s.a;
            return !s.isArc() && std::abs(d.normalized().cross(overall.normalized())) <= 1e-9 && d.dot(overall) > 0.0;
        });
        if (straight && overall.length() > kLengthEps) {
            return geo::LineSegment{chain.front(), chain.back()};
        }
        // Arcs of one circle, all the same way round -> one arc.
        const Segment& head = segs.front();
        if (head.isArc()) {
            const Vec2 c = head.center();
            const double r = head.radius();
            double totalSweep = 0.0;
            const bool oneCircle = std::ranges::all_of(segs, [&](const Segment& s) {
                totalSweep += s.sweep();
                return s.isArc() && (s.sweep() > 0.0) == (head.sweep() > 0.0) && s.center().distanceTo(c) <= tolerance
                    && geo::isClose(s.radius(), r, tolerance);
            });
            if (oneCircle && std::abs(totalSweep) < geo::kTwoPi - 1e-9) {
                const Angle from = (chain.front() - c).angle();
                const Angle to = (chain.back() - c).angle();
                return head.sweep() > 0.0 ? geo::Arc{c, r, from, to} : geo::Arc{c, r, to, from};
            }
        }
    }

    geo::Polyline poly;
    poly.closed = closed;
    for (const auto& s : segs) {
        poly.vertices.emplace_back(s.a, s.bulge);
    }
    if (!closed) {
        poly.vertices.emplace_back(chain.back(), 0.0);
    }
    return poly;
}

} // namespace

std::vector<JoinedChain> joinGeometries(std::span<const EntityGeometry> pieces, double tolerance) {
    std::vector<std::optional<Path>> paths;
    for (const auto& piece : pieces) {
        Shape shape = shapeOf(piece);
        const bool joinable = shape.kind != SourceKind::Circle && !shape.path.closed && !shape.path.segments.empty();
        paths.push_back(joinable ? std::optional{std::move(shape.path)} : std::nullopt);
    }

    std::vector<JoinedChain> out;
    std::vector<bool> used(paths.size(), false);
    const auto near = [tolerance](const Vec2& a, const Vec2& b) { return a.distanceTo(b) <= tolerance; };

    for (std::size_t seed = 0; seed < paths.size(); ++seed) {
        if (used[seed] || !paths[seed]) {
            continue;
        }
        used[seed] = true;
        Path chain = *paths[seed];
        std::vector<std::size_t> sources{seed};

        bool grew = true;
        while (grew) {
            grew = false;
            for (std::size_t j = 0; j < paths.size(); ++j) {
                if (used[j] || !paths[j]) {
                    continue;
                }
                const Path& other = *paths[j];
                std::optional<Path> append;
                std::optional<Path> prepend;
                if (near(chain.back(), other.front())) {
                    append = other;
                } else if (near(chain.back(), other.back())) {
                    append = other.reversed();
                } else if (near(chain.front(), other.back())) {
                    prepend = other;
                } else if (near(chain.front(), other.front())) {
                    prepend = other.reversed();
                }
                if (append) {
                    chain.segments.insert(chain.segments.end(), append->segments.begin(), append->segments.end());
                } else if (prepend) {
                    chain.segments.insert(chain.segments.begin(), prepend->segments.begin(), prepend->segments.end());
                } else {
                    continue;
                }
                used[j] = true;
                sources.push_back(j);
                grew = true;
            }
        }
        if (sources.size() > 1) {
            std::ranges::sort(sources);
            out.push_back(JoinedChain{chainGeometry(chain, tolerance), std::move(sources)});
        }
    }
    return out;
}

// --- FILLET of arcs and circles ---------------------------------------------

namespace {

/// A curve FILLET can work on: its carrier (infinite line or full circle).
struct Carrier {
    bool isLine{true};
    Vec2 a;          // line: two points on it
    Vec2 b;
    Vec2 center;     // circle
    double radius{}; // circle
};

std::optional<Carrier> carrierOf(const EntityGeometry& g) {
    if (const auto* l = std::get_if<geo::LineSegment>(&g)) {
        if (l->length() <= kLengthEps) {
            return std::nullopt;
        }
        return Carrier{true, l->start, l->end, {}, 0.0};
    }
    if (const auto* a = std::get_if<geo::Arc>(&g)) {
        return Carrier{false, {}, {}, a->center, a->radius};
    }
    if (const auto* c = std::get_if<geo::Circle>(&g)) {
        return Carrier{false, {}, {}, c->center, c->radius};
    }
    return std::nullopt;
}

/// Carriers at distance `d` from `c` (both sides of a line; r ± d for a circle).
std::vector<Carrier> offsetsOf(const Carrier& c, double d) {
    if (c.isLine) {
        const Vec2 n = (c.b - c.a).perpCcw().normalized() * d;
        return {Carrier{true, c.a + n, c.b + n, {}, 0.0}, Carrier{true, c.a - n, c.b - n, {}, 0.0}};
    }
    std::vector<Carrier> out{Carrier{false, {}, {}, c.center, c.radius + d}};
    if (c.radius - d > kLengthEps) {
        out.push_back(Carrier{false, {}, {}, c.center, c.radius - d});
    }
    return out;
}

std::vector<Vec2> meet(const Carrier& p, const Carrier& q) {
    if (p.isLine && q.isLine) {
        const auto hit = geo::intersectInfiniteLines(p.a, p.b, q.a, q.b);
        return hit ? std::vector<Vec2>{*hit} : std::vector<Vec2>{};
    }
    if (p.isLine) {
        return geo::intersectLineCircle(p.a, p.b, geo::Circle{q.center, q.radius});
    }
    if (q.isLine) {
        return geo::intersectLineCircle(q.a, q.b, geo::Circle{p.center, p.radius});
    }
    return geo::intersectCircleCircle(geo::Circle{p.center, p.radius}, geo::Circle{q.center, q.radius});
}

/// The point of the carrier nearest to p.
Vec2 footOn(const Carrier& c, const Vec2& p) {
    if (c.isLine) {
        return geo::lerp(c.a, c.b, geo::LineSegment{c.a, c.b}.projectParameter(p));
    }
    const Vec2 dir = p - c.center;
    return c.center + (dir.length() <= kLengthEps ? Vec2{c.radius, 0.0} : dir.normalized() * c.radius);
}

/// The curve cut (or extended) at `t`, keeping the part on the pick's side.
/// Circles are kept whole.
EntityGeometry keepSide(const EntityGeometry& g, const Vec2& t, const Vec2& pick) {
    if (const auto* l = std::get_if<geo::LineSegment>(&g)) {
        const double tt = l->projectParameter(t);
        const double tp = l->projectParameter(pick);
        return tp >= tt ? geo::LineSegment{t, l->end} : geo::LineSegment{l->start, t};
    }
    if (const auto* a = std::get_if<geo::Arc>(&g)) {
        const double total = a->sweepAngle().radians();
        const Angle at = (t - a->center).angle();
        double st = geo::ccwSweepRadians(a->startAngle, at);
        if (st > total + 1e-9) {
            // Off the arc: past its end or before its start, whichever is nearer.
            st = (st - total) <= (geo::kTwoPi - st) ? st : st - geo::kTwoPi;
        }
        double sp = geo::ccwSweepRadians(a->startAngle, (pick - a->center).angle());
        if (sp > total + 1e-9) {
            sp = (sp - total) <= (geo::kTwoPi - sp) ? total : 0.0;
        }
        return sp >= st ? geo::Arc{a->center, a->radius, at, a->endAngle}
                        : geo::Arc{a->center, a->radius, a->startAngle, at};
    }
    return g;
}

/// The shorter arc of the circle (c, r) between p and q.
geo::Arc shortArc(const Vec2& c, double r, const Vec2& p, const Vec2& q) {
    const Angle ap = (p - c).angle();
    const Angle aq = (q - c).angle();
    return geo::ccwSweepRadians(ap, aq) <= geo::kPi ? geo::Arc{c, r, ap, aq} : geo::Arc{c, r, aq, ap};
}

} // namespace

std::expected<CurveCornerEdit, EditError> filletCurves(
    const EntityGeometry& first,
    const Vec2& firstPick,
    const EntityGeometry& second,
    const Vec2& secondPick,
    double radius
) {
    if (radius < 0.0) {
        return fail("Promień nie może być ujemny.");
    }
    const auto* l1 = std::get_if<geo::LineSegment>(&first);
    const auto* l2 = std::get_if<geo::LineSegment>(&second);
    if (l1 != nullptr && l2 != nullptr) {
        auto lines = filletLines(*l1, firstPick, *l2, secondPick, radius);
        if (!lines) {
            return std::unexpected{lines.error()};
        }
        return CurveCornerEdit{lines->first, lines->second, lines->bridge};
    }
    const auto c1 = carrierOf(first);
    const auto c2 = carrierOf(second);
    if (!c1 || !c2) {
        return fail("ZAOKRĄGL działa na linie, łuki i okręgi.");
    }

    struct Candidate {
        Vec2 center;
        Vec2 t1;
        Vec2 t2;
        double score;
    };
    std::optional<Candidate> best;
    const auto consider = [&](const Vec2& center, const Vec2& t1, const Vec2& t2) {
        const double score = t1.distanceTo(firstPick) + t2.distanceTo(secondPick);
        if (!best || score < best->score) {
            best = Candidate{center, t1, t2, score};
        }
    };
    if (geo::isZero(radius)) {
        for (const auto& p : meet(*c1, *c2)) {
            consider(p, p, p);
        }
    } else {
        for (const auto& o1 : offsetsOf(*c1, radius)) {
            for (const auto& o2 : offsetsOf(*c2, radius)) {
                for (const auto& center : meet(o1, o2)) {
                    consider(center, footOn(*c1, center), footOn(*c2, center));
                }
            }
        }
    }
    if (!best) {
        return fail(geo::isZero(radius) ? "Te obiekty nigdzie się nie spotykają." : "Promień jest za duży dla tych obiektów.");
    }
    CurveCornerEdit edit{keepSide(first, best->t1, firstPick), keepSide(second, best->t2, secondPick), std::nullopt};
    if (!geo::isZero(radius)) {
        edit.bridge = shortArc(best->center, radius, best->t1, best->t2);
    }
    return edit;
}

// --- Polyline corners -------------------------------------------------------

namespace {

/// Shared walk over the corners of a polyline. `corner` gets the corner point,
/// unit directions back along the incoming and forward along the outgoing
/// segment, and returns how far it cuts back on each (nullopt: leave it).
struct CornerCut {
    double back;     // along the incoming segment
    double forward;  // along the outgoing segment
    double bulge;    // of the new piece between the two cut points
};

template <typename CornerFn>
PolylineCornerResult cutCorners(const geo::Polyline& poly, CornerFn corner) {
    const std::size_t n = poly.vertices.size();
    PolylineCornerResult result{poly, 0, 0};
    if (n < 3) {
        return result;
    }
    const std::size_t segments = poly.segmentCount();
    std::vector<double> consumed(segments, 0.0);
    std::vector<std::optional<CornerCut>> cuts(n);

    for (std::size_t i = 0; i < n; ++i) {
        if (!poly.closed && (i == 0 || i == n - 1)) {
            continue;
        }
        const std::size_t prev = (i + n - 1) % n;
        const std::size_t next = (i + 1) % n;
        const std::size_t segIn = prev;  // segment prev -> i
        const std::size_t segOut = i;    // segment i -> next
        if (!geo::isZero(poly.vertices[prev].bulge) || !geo::isZero(poly.vertices[i].bulge)) {
            continue; // only between straight segments
        }
        const Vec2 p = poly.vertices[i].position;
        const Vec2 back = poly.vertices[prev].position - p;
        const Vec2 forward = poly.vertices[next].position - p;
        const double lengthIn = back.length();
        const double lengthOut = forward.length();
        if (lengthIn <= kLengthEps || lengthOut <= kLengthEps) {
            continue;
        }
        const auto cut = corner(back / lengthIn, forward / lengthOut);
        if (!cut) {
            continue; // collinear: no corner
        }
        if (consumed[segIn] + cut->back > lengthIn + kLengthEps
            || consumed[segOut] + cut->forward > lengthOut + kLengthEps) {
            ++result.skipped;
            continue;
        }
        consumed[segIn] += cut->back;
        consumed[segOut] += cut->forward;
        cuts[i] = cut;
        ++result.corners;
    }

    geo::Polyline out;
    out.closed = poly.closed;
    for (std::size_t i = 0; i < n; ++i) {
        const auto& v = poly.vertices[i];
        if (!cuts[i]) {
            out.vertices.push_back(v);
            continue;
        }
        const Vec2 p = v.position;
        const Vec2 prevPos = poly.vertices[(i + n - 1) % n].position;
        const Vec2 nextPos = poly.vertices[(i + 1) % n].position;
        const Vec2 in = p + (prevPos - p).normalized() * cuts[i]->back;
        const Vec2 outPoint = p + (nextPos - p).normalized() * cuts[i]->forward;
        if (in.distanceTo(outPoint) <= kLengthEps) {
            out.vertices.push_back(v);
            continue;
        }
        out.vertices.emplace_back(in, cuts[i]->bulge);
        out.vertices.emplace_back(outPoint, v.bulge);
    }
    result.polyline = std::move(out);
    return result;
}

} // namespace

std::expected<PolylineCornerResult, EditError> filletPolyline(const geo::Polyline& polyline, double radius) {
    if (radius < 0.0) {
        return fail("Promień nie może być ujemny.");
    }
    if (geo::isZero(radius)) {
        return PolylineCornerResult{polyline, 0, 0};
    }
    return cutCorners(polyline, [radius](const Vec2& back, const Vec2& forward) -> std::optional<CornerCut> {
        const double phi = std::acos(std::clamp(back.dot(forward), -1.0, 1.0)); // interior angle
        if (phi <= 1e-9 || phi >= geo::kPi - 1e-9) {
            return std::nullopt;
        }
        const double t = radius / std::tan(phi / 2.0);
        // Turning left (incoming direction = -back) gives a counter-clockwise arc.
        const double turn = (-back).cross(forward);
        const double bulge = std::tan((geo::kPi - phi) / 4.0);
        return CornerCut{t, t, turn > 0.0 ? bulge : -bulge};
    });
}

std::expected<PolylineCornerResult, EditError> chamferPolyline(
    const geo::Polyline& polyline,
    double firstDistance,
    double secondDistance
) {
    if (firstDistance < 0.0 || secondDistance < 0.0) {
        return fail("Odległość fazy nie może być ujemna.");
    }
    return cutCorners(polyline, [&](const Vec2& back, const Vec2& forward) -> std::optional<CornerCut> {
        if (std::abs(back.cross(forward)) <= 1e-12) {
            return std::nullopt;
        }
        return CornerCut{firstDistance, secondDistance, 0.0};
    });
}

} // namespace microcad::core::model
