#include <pongocad/core/model/EditGeometry.hpp>

#include <pongocad/core/model/MultilineEdit.hpp>

#include <pongocad/core/geometry/PolylineOffset.hpp>
#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/geometry/Intersections.hpp>
#include <pongocad/core/geometry/Spline.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/geometry/WidePolyline.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Measure.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <utility>
#include <type_traits>
#include <variant>

namespace pongocad::core::model {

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
    double startWidth{0.0}; // of polylines
    double endWidth{0.0};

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
        const auto widthAt = [&](double t) { return std::lerp(startWidth, endWidth, std::clamp(t, 0.0, 1.0)); };
        Segment out{pointAt(t0), pointAt(t1), 0.0, widthAt(t0), widthAt(t1)};
        if (isArc()) {
            out.bulge = std::tan(sweep() * (t1 - t0) / 4.0);
        }
        return out;
    }

    [[nodiscard]] Segment reversed() const noexcept { return Segment{b, a, -bulge, endWidth, startWidth}; }

    [[nodiscard]] double length() const noexcept {
        return isArc() ? radius() * std::abs(sweep()) : a.distanceTo(b);
    }
};

// Ellipses and splines have no Path: they are cut by parameter instead.
using Primitive = std::variant<geo::LineSegment, geo::Arc, geo::Circle, geo::Ellipse, geo::Spline,
                               geo::ConstructionLine>;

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
                    shape.path.segments.push_back(Segment{v.position, g.vertices[(i + 1) % n].position, v.bulge, v.startWidth, v.endWidth});
                }
                return shape;
            },
            // Cut by parameter, or not at all: no path.
            [](const geo::Point&) { return Shape{}; },
            [](const geo::Ellipse&) { return Shape{}; },
            [](const geo::Text&) { return Shape{}; },
            [](const geo::Dimension&) { return Shape{}; },
            [](const geo::Leader&) { return Shape{}; },
            [](const geo::Table&) { return Shape{}; },
            [](const geo::Hatch&) { return Shape{}; },
            [](const geo::Region&) { return Shape{}; },
            [](const geo::ConstructionLine&) { return Shape{}; },
            [](const geo::Spline&) { return Shape{}; },
            [](const Insert&) { return Shape{}; },
            [](const SheetView&) { return Shape{}; },
            [](const RasterImage&) { return Shape{}; },
            [](const Multiline&) { return Shape{}; },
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
                out.vertices.emplace_back(seg.a, seg.bulge, seg.startWidth, seg.endWidth);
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
    if (std::holds_alternative<Multiline>(geometry)) {
        std::vector<Primitive> all;
        for (const auto& part : explodeGeometry(geometry)) {
            const auto some = primitivesOf(part);
            all.insert(all.end(), some.begin(), some.end());
        }
        return all;
    }
    if (const auto* region = std::get_if<geo::Region>(&geometry)) {
        std::vector<Primitive> all;
        for (const auto& loop : region->loops) {
            const auto some = primitivesOf(loop);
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
    if (const auto* line = std::get_if<geo::ConstructionLine>(&geometry)) {
        return {*line};
    }
    if (const auto* spline = std::get_if<geo::Spline>(&geometry)) {
        return {*spline};
    }
    std::vector<Primitive> out;
    for (const auto shape = shapeOf(geometry); const auto& seg : shape.path.segments) {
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
    const auto* endless = std::get_if<geo::ConstructionLine>(&first);
    const auto* other = std::get_if<geo::ConstructionLine>(&second);
    if (endless != nullptr && other != nullptr) {
        const auto p = geo::intersect(*endless, *other);
        return p ? std::vector{*p} : std::vector<Vec2>{};
    }
    if (endless != nullptr || other != nullptr) {
        const auto& curve = endless != nullptr ? second : first;
        const auto box = std::visit([](const auto& g) { return g.boundingBox(); }, curve);
        const auto part = (endless != nullptr ? endless : other)->near(box);
        return part ? intersect(*part, curve) : std::vector<Vec2>{};
    }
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
            // Seen to above.
            [](const geo::ConstructionLine&, const auto&) { return std::vector<Vec2>{}; },
            [](const auto&, const geo::ConstructionLine&) { return std::vector<Vec2>{}; },
            [](const geo::ConstructionLine&, const geo::ConstructionLine&) { return std::vector<Vec2>{}; },
            [](const geo::ConstructionLine&, const geo::Spline&) { return std::vector<Vec2>{}; },
            [](const geo::Spline&, const geo::ConstructionLine&) { return std::vector<Vec2>{}; },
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
            [&](const geo::ConstructionLine& line) {
                const auto hit = geo::intersectInfiniteLines(seg.a, seg.b, line.base, line.pointAt(1.0));
                return hit && line.distanceToPoint(*hit) <= kLengthEps * (1.0 + line.base.distanceTo(*hit))
                    ? std::vector<Vec2>{*hit} : std::vector<Vec2>{};
            },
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
    double picked,
    double start = 0.0
) {
    if (!closed) {
        std::optional<double> lower;
        std::optional<double> upper;
        for (const double s : cuts) {
            if (s <= start + kParamEps || s >= size - kParamEps) {
                continue; // a cutter touching an end cuts nothing
            }
            if (s < picked) {
                lower = s;
            } else if (s > picked && !upper) {
                upper = s;
            }
        }
        if (!lower && !upper) {
            return fail("This part is not between cutting edges.");
        }
        std::vector<Stretch> left;
        if (lower) {
            left.push_back({start, *lower});
        }
        if (upper) {
            left.push_back({*upper, size});
        }
        return left;
    }

    if (cuts.size() < 2) {
        return fail("A closed object must be cut in at least two places.");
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
std::expected<std::vector<Stretch>, EditError> stretchesAfterBreak(
    double size, bool closed, double first, double second, double start = 0.0
) {
    const bool samePoint = std::abs(first - second) <= kParamEps;
    if (closed) {
        if (samePoint) {
            return fail("A closed object cannot be broken at one point.");
        }
        return std::vector{Stretch{second, first}};
    }
    if (samePoint && (first <= start + kParamEps || first >= size - kParamEps)) {
        return fail("The break point is at the end of the object.");
    }
    return std::vector{Stretch{start, std::min(first, second)}, Stretch{std::max(first, second), size}};
}

// Construction lines are cut by the distance from their base.

std::vector<double> cutParams(const geo::ConstructionLine& line, std::span<const EntityGeometry> cutters) {
    std::vector<double> params;
    for (const auto& cutter : primitivesOf(cutters)) {
        for (const auto& hit : intersect(line, cutter)) {
            params.push_back(line.along(hit));
        }
    }
    return tidied(std::move(params));
}

constexpr double kEndless = std::numeric_limits<double>::infinity();

double startOf(const geo::ConstructionLine& line) {
    return line.ray ? 0.0 : -kEndless;
}

/// The part between two distances from the base, either of which may be endless.
EntityGeometry partOf(const geo::ConstructionLine& line, double from, double to) {
    const bool endlessBack = !std::isfinite(from);
    const bool endlessAhead = !std::isfinite(to);
    if (endlessBack && endlessAhead) {
        return line;
    }
    if (endlessBack) {
        return geo::ConstructionLine{line.pointAt(to), -line.direction, true};
    }
    if (endlessAhead) {
        return geo::ConstructionLine{line.pointAt(from), line.direction, true};
    }
    return geo::LineSegment{line.pointAt(from), line.pointAt(to)};
}

std::vector<EntityGeometry> piecesOf(const geo::ConstructionLine& line, const std::vector<Stretch>& stretches) {
    std::vector<EntityGeometry> out;
    for (const auto& [from, to] : stretches) {
        if (to - from > kLengthEps) {
            out.push_back(partOf(line, from, to));
        }
    }
    return out;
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

// So are ellipses, over the angle they take.

double fractionAt(const geo::Ellipse& ellipse, const Vec2& p) {
    const Angle at = ellipse.paramTowards(ellipse.closestPoint(p));
    const double sweep = ellipse.sweepRadians();
    const double turn = geo::ccwSweepRadians(ellipse.startParam, at);
    if (ellipse.isFull()) {
        return turn >= sweep - kParamEps ? 0.0 : turn / sweep;
    }
    // Rounding may put an end of an arc just outside of it.
    return turn <= sweep ? turn / sweep : turn - sweep <= geo::kTwoPi - turn ? 1.0 : 0.0;
}

std::vector<double> cutParams(const geo::Ellipse& ellipse, std::span<const EntityGeometry> cutters) {
    std::vector<double> params;
    for (const auto& cutter : primitivesOf(cutters)) {
        for (const auto& hit : intersect(ellipse, cutter)) {
            params.push_back(fractionAt(ellipse, hit));
        }
    }
    return tidied(std::move(params));
}

std::vector<EntityGeometry> piecesOf(const geo::Ellipse& ellipse, const std::vector<Stretch>& stretches) {
    const double sweep = ellipse.sweepRadians();
    std::vector<EntityGeometry> out;
    for (const auto& [from, to] : stretches) {
        const double part = to > from ? to - from : 1.0 + to - from;
        if (part * sweep * ellipse.minorRadius() > kLengthEps) {
            auto piece = ellipse;
            piece.startParam = (ellipse.startParam + Angle::fromRadians(from * sweep)).normalizedTwoPi();
            piece.endParam = (ellipse.startParam + Angle::fromRadians(to * sweep)).normalizedTwoPi();
            out.emplace_back(piece);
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

struct Touchable {
    std::vector<Primitive> curves;
    std::vector<Vec2> ends;
};

geo::Polyline frameThrough(std::span<const Vec2> corners) {
    geo::Polyline out;
    out.closed = true;
    for (const auto& corner : corners) {
        out.vertices.emplace_back(corner);
    }
    return out;
}

void addTouchable(Touchable& out, const EntityGeometry& geometry) {
    const auto addAll = [&](const auto& parts) {
        for (const auto& part : parts) {
            addTouchable(out, part);
        }
    };
    if (const auto* point = std::get_if<geo::Point>(&geometry)) {
        out.ends.push_back(point->position);
    } else if (const auto* text = std::get_if<geo::Text>(&geometry)) {
        addTouchable(out, frameThrough(text->corners()));
    } else if (const auto* hatch = std::get_if<geo::Hatch>(&geometry)) {
        addAll(hatch->loops);
    } else if (const auto* image = std::get_if<RasterImage>(&geometry)) {
        addTouchable(out, frameThrough(image->outline()));
    } else if (std::holds_alternative<geo::Dimension>(geometry) || std::holds_alternative<geo::Leader>(geometry)
               || std::holds_alternative<geo::Table>(geometry)) {
        addAll(explodeGeometry(geometry));
    } else if (std::holds_alternative<Insert>(geometry)) {
        Entity whole;
        whole.geometry = geometry;
        for (const auto& part : partsOf(whole)) {
            addTouchable(out, part.geometry);
        }
    } else {
        std::ranges::copy(primitivesOf(geometry), std::back_inserter(out.curves));
    }
}

Touchable touchableOf(const EntityGeometry& geometry) {
    Touchable out;
    addTouchable(out, geometry);
    for (const auto& curve : out.curves) {
        std::visit([&]<typename T>(const T& shape) {
            if constexpr (std::is_same_v<T, geo::LineSegment>) {
                out.ends.insert(out.ends.end(), {shape.start, shape.end});
            } else if constexpr (std::is_same_v<T, geo::Arc> || std::is_same_v<T, geo::Spline>) {
                out.ends.insert(out.ends.end(), {shape.startPoint(), shape.endPoint()});
            } else if constexpr (std::is_same_v<T, geo::Circle>) {
                out.ends.push_back(shape.center + Vec2{shape.radius, 0.0}); // finds a circle on another one
            } else if constexpr (std::is_same_v<T, geo::Ellipse>) {
                out.ends.insert(out.ends.end(), {shape.pointAt(shape.startParam), shape.pointAt(shape.endParam)});
            }
        }, curve);
    }
    return out;
}

/// Of `one` on `other`; also points on points.
bool endsLieOn(const Touchable& one, const Touchable& other, double reach) {
    return std::ranges::any_of(one.ends, [&](const Vec2& end) {
        return std::ranges::any_of(other.ends, [&](const Vec2& p) { return p.distanceTo(end) <= reach; })
            || std::ranges::any_of(other.curves, [&](const Primitive& curve) {
                   return std::visit([&](const auto& shape) { return shape.closestPoint(end).distanceTo(end) <= reach; }, curve);
               });
    });
}

} // namespace

bool touches(const EntityGeometry& a, const EntityGeometry& b, double reach) {
    const auto one = touchableOf(a);
    const auto other = touchableOf(b);
    return endsLieOn(one, other, reach) || endsLieOn(other, one, reach)
        || std::ranges::any_of(one.curves, [&](const Primitive& curve) {
               return std::ranges::any_of(other.curves, [&](const Primitive& each) { return !intersect(curve, each).empty(); });
           });
}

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
    if (const auto* line = std::get_if<geo::ConstructionLine>(&target)) {
        const double at = std::max(line->along(pick), startOf(*line));
        return stretchesAfterTrim(kEndless, false, cutParams(*line, cutters), at, startOf(*line))
            .transform([&](const auto& left) { return piecesOf(*line, left); });
    }
    if (const auto* spline = std::get_if<geo::Spline>(&target)) {
        return stretchesAfterTrim(1.0, spline->closed, cutParams(*spline, cutters), fractionAt(*spline, pick))
            .transform([&](const auto& left) { return piecesOf(*spline, left); });
    }
    if (const auto* ellipse = std::get_if<geo::Ellipse>(&target)) {
        return stretchesAfterTrim(1.0, ellipse->isFull(), cutParams(*ellipse, cutters), fractionAt(*ellipse, pick))
            .transform([&](const auto& left) { return piecesOf(*ellipse, left); });
    }
    if (const auto* lines = std::get_if<Multiline>(&target)) {
        return trimmed(*lines, cutters, pick).transform([](const auto& left) {
            return std::vector<EntityGeometry>(left.begin(), left.end());
        });
    }
    const Shape shape = shapeOf(target);
    const Path& path = shape.path;
    if (path.segments.empty()) {
        return fail("This object cannot be trimmed.");
    }
    return stretchesAfterTrim(path.size(), path.closed, cutParams(path, cutters), path.closestParam(pick))
        .transform([&](const auto& left) { return piecesOf(shape, left); });
}

// --- OFFSET -----------------------------------------------------------------

std::vector<EntityGeometry> offsetObject(const EntityGeometry& target, double distance, const Vec2& sidePoint) {
    if (const auto* line = std::get_if<geo::Polyline>(&target)) {
        auto moved = geo::offsetPolyline(*line, distance, sidePoint);
        if (const double width = geo::commonWidth(*line).value_or(0.0); width > 0.0) {
            std::ranges::for_each(moved, [&](auto& part) { geo::setWidth(part, width); });
        }
        return {std::make_move_iterator(moved.begin()), std::make_move_iterator(moved.end())};
    }
    if (const auto* lines = std::get_if<Multiline>(&target)) {
        const auto moved = offsetMultiline(*lines, distance, sidePoint);
        return {moved.begin(), moved.end()};
    }
    if (const auto* region = std::get_if<geo::Region>(&target)) {
        auto moved = region->offset(region->contains(sidePoint) ? -std::abs(distance) : std::abs(distance));
        return moved.loops.empty() ? std::vector<EntityGeometry>{} : std::vector<EntityGeometry>{std::move(moved)};
    }
    std::optional<geo::Spline> curve;
    if (const auto* spline = std::get_if<geo::Spline>(&target)) {
        curve = *spline;
    } else if (const auto* ellipse = std::get_if<geo::Ellipse>(&target)) {
        curve = geo::Spline::fromEllipse(*ellipse);
    }
    std::vector<EntityGeometry> out;
    if (!curve) {
        if (auto single = offsetGeometry(target, distance, sidePoint)) {
            out.push_back(std::move(*single));
        }
        return out;
    }
    const double at = curve->closestParam(sidePoint);
    const bool left = curve->tangentAt(at).cross(sidePoint - curve->pointAt(at)) >= 0.0;
    for (auto& parallel : curve->offset(left ? std::abs(distance) : -std::abs(distance))) {
        out.emplace_back(std::move(parallel));
    }
    return out;
}

// --- EXTEND -----------------------------------------------------------------

namespace {

/// The spline with a straight piece to `target` at its end.
std::expected<EntityGeometry, EditError> goneOn(const geo::Spline& spline, const Vec2& target, bool atStart) {
    auto longer = atStart ? geo::Spline::chained(std::array{geo::Spline::fromLine(target, spline.startPoint()), spline})
                          : geo::Spline::chained(std::array{spline, geo::Spline::fromLine(spline.endPoint(), target)});
    if (!longer) {
        return fail("The object could not be extended.");
    }
    return std::move(*longer);
}

/// A spline goes on along the tangent at its end.
std::expected<EntityGeometry, EditError> extendSpline(
    const geo::Spline& spline, std::span<const EntityGeometry> boundaries, bool atStart
) {
    const Vec2 end = atStart ? spline.startPoint() : spline.endPoint();
    const Vec2 slope = spline.tangentAt(atStart ? spline.startParam() : spline.endParam()).normalized();
    const Segment last{end - (atStart ? -slope : slope), end, 0.0};
    std::optional<double> best;
    for (const auto& prim : primitivesOf(boundaries)) {
        for (const auto& hit : intersectCarrier(last, prim)) {
            const double t = last.paramOf(hit);
            if (t > 1.0 + kParamEps && (!best || t < *best)) {
                best = t;
            }
        }
    }
    if (!best) {
        return fail("There is no edge to extend to in this direction.");
    }
    return goneOn(spline, last.pointAt(*best), atStart);
}

/// A ray goes on backwards; the other way it has no end.
std::expected<EntityGeometry, EditError> extendRay(
    const geo::ConstructionLine& line, std::span<const EntityGeometry> boundaries
) {
    if (!line.ray) {
        return fail("A construction line has no end to extend.");
    }
    const geo::ConstructionLine behind{line.base, -line.direction, true};
    for (const double s : cutParams(behind, boundaries)) {
        if (s > kLengthEps) {
            return geo::ConstructionLine{behind.pointAt(s), line.direction, true};
        }
    }
    return fail("There is no edge to extend to in this direction.");
}

std::expected<EntityGeometry, EditError> extendEllipse(
    const geo::Ellipse& ellipse, std::span<const EntityGeometry> boundaries, bool atStart
) {
    auto whole = ellipse;
    whole.startParam = whole.endParam = Angle{};
    const double free = geo::kTwoPi - ellipse.sweepRadians();
    std::optional<double> best; // how far the end goes
    for (const auto& prim : primitivesOf(boundaries)) {
        for (const auto& hit : intersect(whole, prim)) {
            const Angle at = whole.paramTowards(hit);
            const double turn = atStart ? geo::ccwSweepRadians(at, ellipse.startParam) : geo::ccwSweepRadians(ellipse.endParam, at);
            if (turn > 1e-9 && turn < free - 1e-9 && (!best || turn < *best)) {
                best = turn;
            }
        }
    }
    if (!best) {
        return fail("There is no edge to extend to in this direction.");
    }
    auto longer = ellipse;
    auto& end = atStart ? longer.startParam : longer.endParam;
    end = (end + Angle::fromRadians(atStart ? -*best : *best)).normalizedTwoPi();
    return longer;
}

} // namespace

std::expected<EntityGeometry, EditError> extendGeometry(
    const EntityGeometry& target,
    std::span<const EntityGeometry> boundaries,
    const Vec2& pick
) {
    if (const auto* line = std::get_if<geo::ConstructionLine>(&target)) {
        return extendRay(*line, boundaries);
    }
    if (const auto* lines = std::get_if<Multiline>(&target)) {
        return extended(*lines, boundaries, pick);
    }
    if (const auto* spline = std::get_if<geo::Spline>(&target); spline != nullptr && !spline->closed) {
        return extendSpline(*spline, boundaries, fractionAt(*spline, pick) < 0.5);
    }
    if (const auto* ellipse = std::get_if<geo::Ellipse>(&target); ellipse != nullptr && !ellipse->isFull()) {
        return extendEllipse(*ellipse, boundaries, fractionAt(*ellipse, pick) < 0.5);
    }
    if (std::holds_alternative<geo::Spline>(target) || std::holds_alternative<geo::Ellipse>(target)) {
        return fail("A closed object cannot be extended.");
    }
    const Shape shape = shapeOf(target);
    if (shape.path.segments.empty()) {
        return fail("This object cannot be extended.");
    }
    if (shape.path.closed) {
        return fail("A closed object cannot be extended.");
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
        return fail("There is no edge to extend to in this direction.");
    }
    last = last.sub(0.0, *best);
    if (atStart) {
        path = path.reversed();
    }
    auto geometry = geometryOf(shape, path);
    if (!geometry) {
        return fail("The object could not be extended.");
    }
    return std::move(*geometry);
}

// --- BREAK ------------------------------------------------------------------

std::expected<std::vector<EntityGeometry>, EditError> breakGeometry(
    const EntityGeometry& target,
    const Vec2& first,
    const Vec2& second
) {
    if (const auto* lines = std::get_if<Multiline>(&target)) {
        return broken(*lines, first, second).transform([](const auto& left) {
            return std::vector<EntityGeometry>(left.begin(), left.end());
        });
    }
    std::expected<std::vector<EntityGeometry>, EditError> pieces;
    if (const auto* line = std::get_if<geo::ConstructionLine>(&target)) {
        const double from = startOf(*line);
        pieces = stretchesAfterBreak(kEndless, false, std::max(line->along(first), from), std::max(line->along(second), from), from)
                     .transform([&](const auto& left) { return piecesOf(*line, left); });
    } else if (const auto* spline = std::get_if<geo::Spline>(&target)) {
        pieces = stretchesAfterBreak(1.0, spline->closed, fractionAt(*spline, first), fractionAt(*spline, second))
                     .transform([&](const auto& left) { return piecesOf(*spline, left); });
    } else if (const auto* ellipse = std::get_if<geo::Ellipse>(&target)) {
        pieces = stretchesAfterBreak(1.0, ellipse->isFull(), fractionAt(*ellipse, first), fractionAt(*ellipse, second))
                     .transform([&](const auto& left) { return piecesOf(*ellipse, left); });
    } else {
        const Shape shape = shapeOf(target);
        const Path& path = shape.path;
        if (path.segments.empty()) {
            return fail("This object cannot be broken.");
        }
        pieces = stretchesAfterBreak(path.size(), path.closed, path.closestParam(first), path.closestParam(second))
                     .transform([&](const auto& left) { return piecesOf(shape, left); });
    }
    if (pieces && pieces->empty()) {
        return fail("The break would remove the whole object.");
    }
    return pieces;
}

// --- LENGTHEN ---------------------------------------------------------------

namespace {

constexpr const char* kNoLength = "The object would have no length left.";
constexpr const char* kFullTurn = "The arc would become a whole circle.";

/// The new end is so far along the object, or beside this point.
using NewEnd = std::variant<double, Vec2>;

/// Where on the path, that ends with the end to move, the new end is. Beyond the
/// path when it grows: its last segment goes on.
double endOn(const Path& path, const NewEnd& end) {
    const double lastBegins = path.size() - 1.0;
    const Segment& last = path.segments.back();
    if (const auto* point = std::get_if<Vec2>(&end)) {
        const double t = last.paramOf(*point);
        return t > 1.0 || path.segments.size() == 1 ? lastBegins + t : path.closestParam(*point);
    }
    double left = std::get<double>(end);
    for (std::size_t i = 0; i + 1 < path.segments.size(); ++i) {
        const double length = path.segments[i].length();
        if (left < length) {
            return static_cast<double>(i) + left / length;
        }
        left -= length;
    }
    return lastBegins + left / last.length();
}

std::expected<EntityGeometry, EditError> movedEnd(Shape shape, const NewEnd& end, bool atStart) {
    Path path = atStart ? shape.path.reversed() : shape.path;
    const double s = endOn(path, end);
    if (s <= kParamEps) {
        return fail(kNoLength);
    }
    if (s > path.size()) {
        Segment& last = path.segments.back();
        const double t = s - (path.size() - 1.0);
        if (last.isArc() && t * std::abs(last.sweep()) >= geo::kTwoPi - 1e-6) {
            return fail(kFullTurn);
        }
        last = last.sub(0.0, t);
    } else {
        path = path.extract(0.0, s);
    }
    auto geometry = geometryOf(shape, atStart ? path.reversed() : path);
    if (!geometry) {
        return fail(kNoLength);
    }
    return std::move(*geometry);
}

/// The part of an open curve without what is past `point`.
std::expected<EntityGeometry, EditError> cutAt(const EntityGeometry& curve, const Vec2& point, const Vec2& end) {
    auto left = breakGeometry(curve, point, end);
    if (!left) {
        return fail(kNoLength);
    }
    return std::move(left->front());
}

std::expected<EntityGeometry, EditError> movedEnd(const geo::Spline& spline, const NewEnd& end, bool atStart) {
    const Vec2 old = atStart ? spline.startPoint() : spline.endPoint();
    const Vec2 other = atStart ? spline.endPoint() : spline.startPoint();
    const Vec2 slope = spline.tangentAt(atStart ? spline.startParam() : spline.endParam()).normalized();
    const Vec2 ahead = atStart ? -slope : slope;
    if (const auto* point = std::get_if<Vec2>(&end)) {
        const double grows = (*point - old).dot(ahead);
        return grows > kLengthEps ? goneOn(spline, old + ahead * grows, atStart) : cutAt(spline, *point, old);
    }
    const double length = std::get<double>(end);
    const double grows = length - curveLength(spline).value_or(0.0);
    if (geo::isZero(grows, kLengthEps)) {
        return spline;
    }
    if (grows > 0.0) {
        return goneOn(spline, old + ahead * grows, atStart);
    }
    const auto steps = measuredAt(spline, length, other);
    return steps.empty() ? fail(kNoLength) : cutAt(spline, steps.front().point, old);
}

std::expected<EntityGeometry, EditError> movedEnd(const geo::Ellipse& ellipse, const NewEnd& end, bool atStart) {
    const auto turnedBy = [&](double sweep) {
        auto out = ellipse;
        (atStart ? out.startParam : out.endParam) =
            (atStart ? ellipse.endParam - Angle::fromRadians(sweep) : ellipse.startParam + Angle::fromRadians(sweep)).normalizedTwoPi();
        return out;
    };
    constexpr double kLeast = 1e-6;
    if (const auto* point = std::get_if<Vec2>(&end)) {
        const Angle at = ellipse.paramTowards(*point);
        const double sweep = atStart ? geo::ccwSweepRadians(at, ellipse.endParam) : geo::ccwSweepRadians(ellipse.startParam, at);
        return sweep > kLeast && sweep < geo::kTwoPi - kLeast ? std::expected<EntityGeometry, EditError>{turnedBy(sweep)}
                                                              : fail(kNoLength);
    }
    // There is no formula for the length of an elliptical arc: halve until it is right.
    const double length = std::get<double>(end);
    double low = kLeast;
    double high = geo::kTwoPi - kLeast;
    if (curveLength(turnedBy(high)).value_or(0.0) <= length) {
        return fail(kFullTurn);
    }
    if (curveLength(turnedBy(low)).value_or(0.0) >= length) {
        return fail(kNoLength);
    }
    for (int i = 0; i < 48; ++i) {
        const double middle = 0.5 * (low + high);
        (curveLength(turnedBy(middle)).value_or(0.0) < length ? low : high) = middle;
    }
    return turnedBy(0.5 * (low + high));
}

std::expected<EntityGeometry, EditError> withEnd(const EntityGeometry& target, const NewEnd& end, const Vec2& pick) {
    constexpr const char* kClosed = "A closed object has no end to move.";
    if (const auto* spline = std::get_if<geo::Spline>(&target)) {
        return spline->closed ? fail(kClosed) : movedEnd(*spline, end, fractionAt(*spline, pick) < 0.5);
    }
    if (const auto* ellipse = std::get_if<geo::Ellipse>(&target)) {
        return ellipse->isFull() ? fail(kClosed) : movedEnd(*ellipse, end, fractionAt(*ellipse, pick) < 0.5);
    }
    Shape shape = shapeOf(target);
    if (shape.path.closed) {
        return fail(kClosed);
    }
    if (shape.path.length() <= kLengthEps) {
        return fail("The length of this object cannot be changed.");
    }
    const bool atStart = shape.path.closestParam(pick) < shape.path.size() / 2.0;
    return movedEnd(std::move(shape), end, atStart);
}

} // namespace

std::expected<EntityGeometry, EditError> withLength(const EntityGeometry& target, double length, const Vec2& pick) {
    if (const auto* lines = std::get_if<Multiline>(&target)) {
        return withMiddleLength(*lines, length, pick);
    }
    return length > kLengthEps ? withEnd(target, length, pick) : fail(kNoLength);
}

std::expected<EntityGeometry, EditError> withEndAt(const EntityGeometry& target, const Vec2& point, const Vec2& pick) {
    if (const auto* lines = std::get_if<Multiline>(&target)) {
        return withMiddleEndAt(*lines, point, pick);
    }
    return withEnd(target, point, pick);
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
        return fail("The line has no length.");
    }
    const auto point = geo::intersectInfiniteLines(first.start, first.end, second.start, second.end);
    if (!point) {
        return fail("The lines are parallel.");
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
        return fail("The radius cannot be negative.");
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
        return fail("The lines are collinear.");
    }
    const double tangentDistance = radius / std::tan(phi / 2.0);
    if (tangentDistance > corner->firstReach + kLengthEps || tangentDistance > corner->secondReach + kLengthEps) {
        return fail("The radius is too large for these lines.");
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
        return fail("The chamfer distance cannot be negative.");
    }
    const auto corner = cornerOf(first, firstPick, second, secondPick);
    if (!corner) {
        return std::unexpected{corner.error()};
    }
    if (firstDistance > corner->firstReach + kLengthEps || secondDistance > corner->secondReach + kLengthEps) {
        return fail("The chamfer is longer than the line.");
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

    const bool isWide = std::ranges::any_of(segs, [](const Segment& s) { return s.startWidth > 0.0 || s.endWidth > 0.0; });
    if (!closed && !isWide) {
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
        poly.vertices.emplace_back(s.a, s.bulge, s.startWidth, s.endWidth);
    }
    if (!closed) {
        poly.vertices.emplace_back(chain.back(), 0.0);
    }
    return poly;
}

} // namespace

namespace {

/// The same curve, for chains with one that is not made of lines and arcs.
std::vector<geo::Spline> splinesOf(const EntityGeometry& geometry) {
    if (const auto* spline = std::get_if<geo::Spline>(&geometry)) {
        return {*spline};
    }
    if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
        return {geo::Spline::fromEllipse(*ellipse)};
    }
    std::vector<geo::Spline> out;
    for (const auto shape = shapeOf(geometry); const auto& seg : shape.path.segments) {
        if (seg.a.distanceTo(seg.b) <= kLengthEps) {
            continue;
        }
        if (!seg.isArc()) {
            out.push_back(geo::Spline::fromLine(seg.a, seg.b));
            continue;
        }
        const Vec2 c = seg.center();
        const bool ccw = seg.sweep() > 0.0;
        const auto arc = geo::Spline::fromEllipse(
            {c, (ccw ? seg.a : seg.b) - c, 1.0, Angle{}, Angle::fromRadians(std::abs(seg.sweep()))}
        );
        out.push_back(ccw ? arc : arc.reversed());
    }
    return out;
}

/// Something with two ends that others can meet.
struct Link {
    std::size_t source;
    Vec2 front;
    Vec2 back;
    bool turned{false};

    [[nodiscard]] Link reversed() const { return {source, back, front, !turned}; }
};

std::optional<Link> linkOf(const EntityGeometry& geometry, std::size_t source) {
    if (const auto* spline = std::get_if<geo::Spline>(&geometry)) {
        return spline->closed ? std::nullopt : std::optional{Link{source, spline->startPoint(), spline->endPoint()}};
    }
    if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
        return ellipse->isFull() ? std::nullopt : std::optional{Link{source, ellipse->startPoint(), ellipse->endPoint()}};
    }
    const Shape shape = shapeOf(geometry);
    const bool joinable = shape.kind != SourceKind::Circle && !shape.path.closed && !shape.path.segments.empty();
    return joinable ? std::optional{Link{source, shape.path.front(), shape.path.back()}} : std::nullopt;
}

/// Arcs of one ellipse, one after another, as a longer one.
std::optional<EntityGeometry> oneEllipse(
    std::span<const EntityGeometry> pieces, const std::vector<Link>& chain, double tolerance
) {
    const auto* first = std::get_if<geo::Ellipse>(&pieces[chain.front().source]);
    const auto* last = std::get_if<geo::Ellipse>(&pieces[chain.back().source]);
    if (first == nullptr || last == nullptr) {
        return std::nullopt;
    }
    double sweep = 0.0;
    for (const auto& link : chain) {
        const auto* e = std::get_if<geo::Ellipse>(&pieces[link.source]);
        if (e == nullptr || link.turned != chain.front().turned || e->center.distanceTo(first->center) > tolerance
            || e->majorAxis.distanceTo(first->majorAxis) > tolerance || !geo::isClose(e->ratio, first->ratio, 1e-9)) {
            return std::nullopt;
        }
        sweep += e->sweepRadians();
    }
    if (sweep > geo::kTwoPi + 1e-9) {
        return std::nullopt;
    }
    auto whole = *first;
    (chain.front().turned ? whole.startParam : whole.endParam) = chain.front().turned ? last->startParam : last->endParam;
    if (sweep > geo::kTwoPi - 1e-9) {
        whole.startParam = whole.endParam = Angle{};
    }
    return whole;
}

std::optional<EntityGeometry> chainOf(
    std::span<const EntityGeometry> pieces, const std::vector<Link>& chain, double tolerance
) {
    const bool curved = std::ranges::any_of(chain, [&](const Link& link) {
        return std::holds_alternative<geo::Spline>(pieces[link.source])
            || std::holds_alternative<geo::Ellipse>(pieces[link.source]);
    });
    if (!curved) {
        Path path;
        for (const auto& link : chain) {
            const Path whole = shapeOf(pieces[link.source]).path;
            const Path part = link.turned ? whole.reversed() : whole;
            path.segments.insert(path.segments.end(), part.segments.begin(), part.segments.end());
        }
        return chainGeometry(path, tolerance);
    }
    if (auto ellipse = oneEllipse(pieces, chain, tolerance)) {
        return ellipse;
    }
    std::vector<geo::Spline> parts;
    for (const auto& link : chain) {
        auto some = splinesOf(pieces[link.source]);
        if (link.turned) {
            std::ranges::reverse(some);
            std::ranges::for_each(some, [](geo::Spline& s) { s = s.reversed(); });
        }
        parts.insert(parts.end(), some.begin(), some.end());
    }
    auto whole = geo::Spline::chained(parts);
    if (!whole) {
        return std::nullopt;
    }
    if (chain.front().front.distanceTo(chain.back().back) <= tolerance) {
        whole->controls.back() = whole->controls.front();
        whole->closed = true;
    }
    return std::move(*whole);
}

} // namespace

std::vector<JoinedChain> joinGeometries(std::span<const EntityGeometry> pieces, double tolerance) {
    std::vector<std::optional<Link>> links;
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        links.push_back(linkOf(pieces[i], i));
    }
    std::vector<JoinedChain> out;
    const auto near = [tolerance](const Vec2& a, const Vec2& b) { return a.distanceTo(b) <= tolerance; };
    for (auto& seed : links) {
        if (!seed) {
            continue;
        }
        std::vector<Link> chain{*std::exchange(seed, std::nullopt)};
        for (bool grew = true; grew;) {
            grew = false;
            for (auto& other : links) {
                if (!other) {
                    continue;
                }
                const Vec2 front = chain.front().front;
                const Vec2 back = chain.back().back;
                if (near(back, other->front)) {
                    chain.push_back(*other);
                } else if (near(back, other->back)) {
                    chain.push_back(other->reversed());
                } else if (near(front, other->back)) {
                    chain.insert(chain.begin(), *other);
                } else if (near(front, other->front)) {
                    chain.insert(chain.begin(), other->reversed());
                } else {
                    continue;
                }
                other.reset();
                grew = true;
            }
        }
        if (chain.size() < 2) {
            continue;
        }
        if (auto geometry = chainOf(pieces, chain, tolerance)) {
            std::vector<std::size_t> sources;
            std::ranges::transform(chain, std::back_inserter(sources), &Link::source);
            std::ranges::sort(sources);
            out.push_back(JoinedChain{std::move(*geometry), std::move(sources)});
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

// --- FILLET of ellipses and splines -----------------------------------------

namespace {

/// A curve by parameter. Lines, arcs and arcs of ellipses go on past their
/// ends, as FILLET may lengthen them.
struct Track {
    std::function<Vec2(double)> point;
    std::function<Vec2(double)> direction; // unit
    std::vector<double> samples;           // from one end to the other
    bool wraps{false};                     // comes round to its start

    [[nodiscard]] Vec2 beside(double t, double distance) const {
        return point(t) + direction(t).perpCcw() * distance;
    }
    [[nodiscard]] double inside(double t) const { return wraps ? t : std::clamp(t, samples.front(), samples.back()); }
};

std::vector<double> evenly(double from, double to, int steps) {
    std::vector<double> out;
    for (int i = 0; i <= steps; ++i) {
        out.push_back(std::lerp(from, to, static_cast<double>(i) / steps));
    }
    return out;
}

/// `reach`: how far lines go on.
std::optional<Track> trackOf(const EntityGeometry& geometry, double reach) {
    constexpr int kTurnSteps = 180;
    if (const auto* spline = std::get_if<geo::Spline>(&geometry)) {
        Track out{[spline](double t) { return spline->pointAt(t); },
                  [spline](double t) { return spline->tangentAt(t).normalized(); }, {}};
        constexpr int kPerSpan = 16;
        const auto& knots = spline->knots;
        for (std::size_t i = 0; i + 1 < knots.size(); ++i) {
            if (knots[i] < knots[i + 1] && knots[i] >= spline->startParam() && knots[i + 1] <= spline->endParam()) {
                const auto some = evenly(knots[i], knots[i + 1], kPerSpan);
                out.samples.insert(out.samples.end(), some.begin() + (out.samples.empty() ? 0 : 1), some.end());
            }
        }
        return out;
    }
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        if (line->length() <= kLengthEps) {
            return std::nullopt;
        }
        const Vec2 along = line->direction();
        return Track{[start = line->start, along](double t) { return start + along * t; }, [along](double) { return along; },
                     {-reach, line->length() + reach}};
    }
    geo::Ellipse round;
    if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
        round = *ellipse;
    } else if (const auto carrier = carrierOf(geometry)) {
        round.center = carrier->center;
        round.majorAxis = {carrier->radius, 0.0};
    } else {
        return std::nullopt;
    }
    return Track{
        [round](double t) { return round.pointAt(Angle::fromRadians(t)); },
        [round](double t) { return (round.minorAxis() * std::cos(t) - round.majorAxis * std::sin(t)).normalized(); },
        evenly(0.0, geo::kTwoPi, kTurnSteps), true
    };
}

struct Meeting {
    double first;
    double second;
};

/// Parameters where the parallels at these distances cross.
std::vector<Meeting> meetings(const Track& a, double besideA, const Track& b, double besideB, double scale) {
    const auto pointsOf = [](const Track& track, double beside) {
        std::vector<Vec2> out;
        for (const double t : track.samples) {
            out.push_back(track.beside(t, beside));
        }
        return out;
    };
    const auto pa = pointsOf(a, besideA);
    const auto pb = pointsOf(b, besideB);
    std::vector<Meeting> out;
    for (std::size_t i = 0; i + 1 < pa.size(); ++i) {
        const Vec2 da = pa[i + 1] - pa[i];
        for (std::size_t j = 0; j + 1 < pb.size(); ++j) {
            const Vec2 db = pb[j + 1] - pb[j];
            const double det = da.cross(db);
            if (det == 0.0) {
                continue;
            }
            const Vec2 between = pb[j] - pa[i];
            const double s = between.cross(db) / det;
            const double t = between.cross(da) / det;
            constexpr double kBeyond = 0.05; // the curves are not quite the chords
            if (s < -kBeyond || s > 1.0 + kBeyond || t < -kBeyond || t > 1.0 + kBeyond) {
                continue;
            }
            // Newton, from the crossing of the chords.
            Meeting m{std::lerp(a.samples[i], a.samples[i + 1], s), std::lerp(b.samples[j], b.samples[j + 1], t)};
            const double ha = (a.samples[i + 1] - a.samples[i]) * 1e-4;
            const double hb = (b.samples[j + 1] - b.samples[j]) * 1e-4;
            bool met = false;
            for (int step = 0; step < 30 && !met; ++step) {
                m = {a.inside(m.first), b.inside(m.second)};
                const Vec2 off = b.beside(m.second, besideB) - a.beside(m.first, besideA);
                met = off.length() <= 1e-10 * scale;
                const Vec2 ua = (a.beside(m.first + ha, besideA) - a.beside(m.first - ha, besideA)) / (2.0 * ha);
                const Vec2 ub = (b.beside(m.second + hb, besideB) - b.beside(m.second - hb, besideB)) / (2.0 * hb);
                const double turn = ua.cross(ub);
                if (met || turn == 0.0) {
                    break;
                }
                m.first += off.cross(ub) / turn;
                m.second += off.cross(ua) / turn;
            }
            if (met) {
                out.push_back(m);
            }
        }
    }
    return out;
}

/// The curve cut at `t`, a point on it, as keepSide() does it.
std::optional<EntityGeometry> keepCurveSide(const EntityGeometry& g, const Vec2& t, const Vec2& pick) {
    if (const auto* spline = std::get_if<geo::Spline>(&g)) {
        if (spline->closed) {
            return g;
        }
        const double at = spline->closestParam(t);
        auto kept = spline->closestParam(pick) >= at ? spline->part(at, spline->endParam()) : spline->part(spline->startParam(), at);
        return kept ? std::optional<EntityGeometry>{std::move(*kept)} : std::nullopt;
    }
    if (const auto* ellipse = std::get_if<geo::Ellipse>(&g)) {
        if (ellipse->isFull()) {
            return g;
        }
        // An ellipse is a circle by its parameters.
        const geo::Arc arc{{}, 1.0, ellipse->startParam, ellipse->endParam};
        const auto onCircle = [&](const Vec2& p) { return Vec2::fromPolar(1.0, ellipse->paramTowards(p)); };
        const auto kept = std::get<geo::Arc>(keepSide(arc, onCircle(t), onCircle(ellipse->closestPoint(pick))));
        auto out = *ellipse;
        out.startParam = kept.startAngle.normalizedTwoPi();
        out.endParam = kept.endAngle.normalizedTwoPi();
        return out.isFull() ? std::nullopt : std::optional<EntityGeometry>{out};
    }
    return keepSide(g, t, pick);
}

std::expected<CurveCornerEdit, EditError> filletTracks(
    const EntityGeometry& first, const Vec2& firstPick, const EntityGeometry& second, const Vec2& secondPick, double radius
) {
    auto box = searchBounds(first);
    box.expandToInclude(searchBounds(second));
    const double scale = box.min.distanceTo(box.max) + radius;
    const auto a = trackOf(first, 2.0 * scale);
    const auto b = trackOf(second, 2.0 * scale);
    if (!a || !b) {
        return fail("FILLET works on lines, arcs, circles, ellipses and splines.");
    }
    struct Candidate {
        Vec2 center;
        Vec2 t1;
        Vec2 t2;
        double score;
    };
    std::optional<Candidate> best;
    const bool sharp = geo::isZero(radius);
    for (const double sideA : {1.0, -1.0}) {
        for (const double sideB : {1.0, -1.0}) {
            if (sharp && (sideA < 0.0 || sideB < 0.0)) {
                continue;
            }
            for (const auto& m : meetings(*a, sideA * radius, *b, sideB * radius, scale)) {
                const Vec2 t1 = a->point(m.first);
                const Vec2 t2 = b->point(m.second);
                const double score = t1.distanceTo(firstPick) + t2.distanceTo(secondPick);
                if (!best || score < best->score) {
                    best = Candidate{a->beside(m.first, sideA * radius), t1, t2, score};
                }
            }
        }
    }
    if (!best) {
        return fail(sharp ? "These objects do not meet anywhere." : "The radius is too large for these objects.");
    }
    auto kept1 = keepCurveSide(first, best->t1, firstPick);
    auto kept2 = keepCurveSide(second, best->t2, secondPick);
    if (!kept1 || !kept2) {
        return fail("Nothing would be left of the object.");
    }
    CurveCornerEdit edit{std::move(*kept1), std::move(*kept2), std::nullopt};
    if (!sharp) {
        edit.bridge = shortArc(best->center, radius, best->t1, best->t2);
    }
    return edit;
}

} // namespace

namespace {

/// Works out a corner with lines in place of the construction lines, long
/// enough for it, and gives back what is left of these.
template <typename MakeCorner>
std::expected<CurveCornerEdit, EditError> cornerWithEndless(
    const EntityGeometry& first,
    const Vec2& firstPick,
    const EntityGeometry& second,
    const Vec2& secondPick,
    double size,
    MakeCorner makeCorner
) {
    const auto lineOf = [](const EntityGeometry& g) -> std::optional<geo::ConstructionLine> {
        if (const auto* line = std::get_if<geo::ConstructionLine>(&g)) {
            return *line;
        }
        const auto* segment = std::get_if<geo::LineSegment>(&g);
        return segment != nullptr ? geo::ConstructionLine::through(segment->start, segment->end) : std::nullopt;
    };
    double reach = firstPick.distanceTo(secondPick) + size + 1.0;
    const auto a = lineOf(first);
    const auto b = lineOf(second);
    if (a && b) {
        const auto p = geo::intersectInfiniteLines(a->base, a->pointAt(1.0), b->base, b->pointAt(1.0));
        if (!p) {
            return fail("The lines are parallel.");
        }
        // In a sharp corner an arc lies far from it.
        reach += p->distanceTo(firstPick) + p->distanceTo(secondPick)
            + 4.0 * size / std::abs(a->direction.cross(b->direction));
    } else {
        const auto box = searchBounds(a ? second : first);
        reach += box.min.distanceTo(box.max) + box.center().distanceTo(a ? firstPick : secondPick);
    }
    reach *= 4.0;

    struct StandIn {
        const geo::ConstructionLine* line{nullptr};
        double from{};
        double to{};
        EntityGeometry geometry{};
    };
    const auto standIn = [&](const EntityGeometry& g, const Vec2& pick) {
        StandIn out{std::get_if<geo::ConstructionLine>(&g), 0.0, 0.0, g};
        if (out.line != nullptr) {
            const double at = std::max(out.line->along(pick), startOf(*out.line));
            out.from = std::max(at - reach, startOf(*out.line));
            out.to = at + reach;
            out.geometry = geo::LineSegment{out.line->pointAt(out.from), out.line->pointAt(out.to)};
        }
        return out;
    };
    const auto one = standIn(first, firstPick);
    const auto two = standIn(second, secondPick);
    auto corner = makeCorner(one.geometry, two.geometry);
    if (!corner) {
        return corner;
    }
    const auto giveBack = [&](const StandIn& in, EntityGeometry& g) {
        const auto* left = std::get_if<geo::LineSegment>(&g);
        if (in.line == nullptr || left == nullptr) {
            return;
        }
        double from = in.line->along(left->start);
        double to = in.line->along(left->end);
        if (from > to) {
            std::swap(from, to);
        }
        const double near = 1e-9 * reach;
        const bool cutBehind = from > in.from + near || in.line->ray;
        g = partOf(*in.line, cutBehind ? from : -kEndless, to < in.to - near ? to : kEndless);
    };
    giveBack(one, corner->first);
    giveBack(two, corner->second);
    return corner;
}

bool isEndless(const EntityGeometry& g) {
    return std::holds_alternative<geo::ConstructionLine>(g);
}

} // namespace

namespace {

/// A line as a multiline of one element, so that it can meet others.
std::optional<Multiline> asMultiline(const EntityGeometry& g) {
    if (const auto* multiline = std::get_if<Multiline>(&g)) {
        return *multiline;
    }
    const auto* line = std::get_if<geo::LineSegment>(&g);
    if (line == nullptr || line->length() <= kLengthEps) {
        return std::nullopt;
    }
    Multiline out;
    out.points = {line->start, line->end};
    out.style.elements = {MultilineElement{0.0}};
    return out;
}

EntityGeometry likeBefore(const EntityGeometry& before, Multiline after) {
    if (std::holds_alternative<Multiline>(before)) {
        return after;
    }
    return geo::LineSegment{after.points.front(), after.points.back()};
}

/// One of them at least is a multiline; it gets the slanted segment.
std::expected<CurveCornerEdit, EditError> cornerWithMultiline(
    const EntityGeometry& first,
    const Vec2& firstPick,
    const EntityGeometry& second,
    const Vec2& secondPick,
    double firstDistance,
    double secondDistance
) {
    if (!std::holds_alternative<Multiline>(first)) {
        auto swapped = cornerWithMultiline(second, secondPick, first, firstPick, secondDistance, firstDistance);
        if (swapped) {
            std::swap(swapped->first, swapped->second);
        }
        return swapped;
    }
    const auto one = asMultiline(first);
    const auto two = asMultiline(second);
    if (!one || !two) {
        return fail("A multiline makes a corner only with a line or another multiline.");
    }
    auto both = chamfered(*one, firstPick, *two, secondPick, firstDistance, secondDistance);
    if (!both) {
        return std::unexpected{both.error()};
    }
    return CurveCornerEdit{std::move(both->first), likeBefore(second, std::move(both->second)), std::nullopt};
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
        return fail("The radius cannot be negative.");
    }
    const auto* m1 = std::get_if<Multiline>(&first);
    const auto* m2 = std::get_if<Multiline>(&second);
    if (m1 != nullptr || m2 != nullptr) {
        if (!geo::isZero(radius)) {
            return fail("Multilines have straight segments only, so their corner cannot be round. Set the radius to 0.");
        }
        return cornerWithMultiline(first, firstPick, second, secondPick, 0.0, 0.0);
    }
    if (isEndless(first) || isEndless(second)) {
        return cornerWithEndless(first, firstPick, second, secondPick, radius, [&](const auto& a, const auto& b) {
            return filletCurves(a, firstPick, b, secondPick, radius);
        });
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
        return filletTracks(first, firstPick, second, secondPick, radius);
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
        return fail(geo::isZero(radius) ? "These objects do not meet anywhere." : "The radius is too large for these objects.");
    }
    CurveCornerEdit edit{keepSide(first, best->t1, firstPick), keepSide(second, best->t2, secondPick), std::nullopt};
    if (!geo::isZero(radius)) {
        edit.bridge = shortArc(best->center, radius, best->t1, best->t2);
    }
    return edit;
}

// --- CHAMFER of arcs --------------------------------------------------------

namespace {

/// The line or arc without the last `distance` before its end at `corner`, and
/// the new end. Nothing when it is not that long.
struct Shortened {
    EntityGeometry rest;
    Vec2 end;
};

std::optional<Shortened> shortened(const EntityGeometry& g, const Vec2& corner, double distance) {
    if (const auto* line = std::get_if<geo::LineSegment>(&g)) {
        if (distance > line->length() + kLengthEps) {
            return std::nullopt;
        }
        const bool atStart = line->start.distanceTo(corner) < line->end.distanceTo(corner);
        const Vec2 end = atStart ? line->start + line->direction() * distance : line->end - line->direction() * distance;
        return Shortened{atStart ? geo::LineSegment{end, line->end} : geo::LineSegment{line->start, end}, end};
    }
    auto arc = std::get<geo::Arc>(g);
    if (distance > arc.length() + kLengthEps) {
        return std::nullopt;
    }
    const Angle turn = Angle::fromRadians(distance / arc.radius);
    if (arc.startPoint().distanceTo(corner) < arc.endPoint().distanceTo(corner)) {
        arc.startAngle = arc.startAngle + turn;
        return Shortened{arc, arc.startPoint()};
    }
    arc.endAngle = arc.endAngle - turn;
    return Shortened{arc, arc.endPoint()};
}

} // namespace

std::expected<CurveCornerEdit, EditError> chamferCurves(
    const EntityGeometry& first,
    const Vec2& firstPick,
    const EntityGeometry& second,
    const Vec2& secondPick,
    double firstDistance,
    double secondDistance
) {
    if (std::holds_alternative<Multiline>(first) || std::holds_alternative<Multiline>(second)) {
        return cornerWithMultiline(first, firstPick, second, secondPick, firstDistance, secondDistance);
    }
    if (isEndless(first) || isEndless(second)) {
        const double size = std::max({firstDistance, secondDistance, 0.0});
        return cornerWithEndless(first, firstPick, second, secondPick, size, [&](const auto& a, const auto& b) {
            return chamferCurves(a, firstPick, b, secondPick, firstDistance, secondDistance);
        });
    }
    const auto* l1 = std::get_if<geo::LineSegment>(&first);
    const auto* l2 = std::get_if<geo::LineSegment>(&second);
    if (l1 != nullptr && l2 != nullptr) {
        auto lines = chamferLines(*l1, firstPick, *l2, secondPick, firstDistance, secondDistance);
        if (!lines) {
            return std::unexpected{lines.error()};
        }
        return CurveCornerEdit{lines->first, lines->second, lines->bridge};
    }
    if (firstDistance < 0.0 || secondDistance < 0.0) {
        return fail("The chamfer distance cannot be negative.");
    }
    if ((l1 == nullptr && !std::holds_alternative<geo::Arc>(first))
        || (l2 == nullptr && !std::holds_alternative<geo::Arc>(second))) {
        return fail("CHAMFER works on lines and arcs.");
    }
    const auto c1 = carrierOf(first);
    const auto c2 = carrierOf(second);
    if (!c1 || !c2) {
        return fail("The line has no length.");
    }
    const auto corners = meet(*c1, *c2);
    if (corners.empty()) {
        return fail("These objects do not meet anywhere.");
    }
    const Vec2 corner = std::ranges::min(corners, {}, [&](const Vec2& p) {
        return p.distanceTo(firstPick) + p.distanceTo(secondPick);
    });
    const auto cut1 = shortened(keepSide(first, corner, firstPick), corner, firstDistance);
    const auto cut2 = shortened(keepSide(second, corner, secondPick), corner, secondDistance);
    if (!cut1 || !cut2) {
        return fail("The chamfer is longer than the object.");
    }
    CurveCornerEdit edit{cut1->rest, cut2->rest, std::nullopt};
    if (cut1->end.distanceTo(cut2->end) > kLengthEps) {
        edit.bridge = geo::LineSegment{cut1->end, cut2->end};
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
        out.vertices.emplace_back(in, cuts[i]->bulge, poly.vertices[(i + n - 1) % n].endWidth, v.startWidth);
        out.vertices.emplace_back(outPoint, v.bulge, v.startWidth, v.endWidth);
    }
    result.polyline = std::move(out);
    return result;
}

} // namespace

std::expected<PolylineCornerResult, EditError> filletPolyline(const geo::Polyline& polyline, double radius) {
    if (radius < 0.0) {
        return fail("The radius cannot be negative.");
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

namespace {

/// By the law of sines; `corner` is the angle between what is kept.
std::optional<double> reachAcross(double distance, double angle, double corner) {
    if (angle <= 0.0 || corner <= 1e-9 || angle + corner >= geo::kPi - 1e-9) {
        return std::nullopt;
    }
    return distance * std::sin(angle) / std::sin(angle + corner);
}

} // namespace

std::optional<double> chamferReach(
    const geo::LineSegment& first, const Vec2& firstPick, const geo::LineSegment& second, const Vec2& secondPick, double distance,
    geo::Angle angle
) {
    const Vec2 a = (first.end - first.start).normalized();
    const Vec2 b = (second.end - second.start).normalized();
    const double across = a.cross(b);
    if (std::abs(across) <= 1e-9) {
        return std::nullopt;
    }
    const Vec2 corner = first.start + a * ((second.start - first.start).cross(b) / across);
    const Vec2 u = (firstPick - corner).dot(a) < 0.0 ? -a : a;
    const Vec2 v = (secondPick - corner).dot(b) < 0.0 ? -b : b;
    return reachAcross(distance, angle.radians(), std::acos(std::clamp(u.dot(v), -1.0, 1.0)));
}

std::expected<PolylineCornerResult, EditError> chamferPolylineByAngle(const geo::Polyline& polyline, double distance, geo::Angle angle) {
    if (distance < 0.0) {
        return fail("The chamfer distance cannot be negative.");
    }
    return cutCorners(polyline, [&](const Vec2& back, const Vec2& forward) -> std::optional<CornerCut> {
        const double corner = std::acos(std::clamp(back.dot(forward), -1.0, 1.0));
        const auto reach = corner < geo::kPi - 1e-9 ? reachAcross(distance, angle.radians(), corner) : std::nullopt;
        return reach ? std::optional{CornerCut{distance, *reach, 0.0}} : std::nullopt;
    });
}

std::expected<PolylineCornerResult, EditError> chamferPolyline(
    const geo::Polyline& polyline,
    double firstDistance,
    double secondDistance
) {
    if (firstDistance < 0.0 || secondDistance < 0.0) {
        return fail("The chamfer distance cannot be negative.");
    }
    const std::size_t n = polyline.vertices.size();
    PolylineCornerResult result{polyline, 0, 0};
    if (n < (polyline.closed ? 2U : 3U)) {
        return result;
    }
    struct Side {
        Segment segment;
        double length{0.0};
        double fromStart{0.0}; // cut off, by length
        double fromEnd{0.0};
    };
    std::vector<Side> sides;
    for (std::size_t i = 0; i < polyline.segmentCount(); ++i) {
        const auto& from = polyline.vertices[i];
        Side side{{from.position, polyline.vertices[(i + 1) % n].position, from.bulge}};
        side.length = side.segment.a.distanceTo(side.segment.b) > kLengthEps ? side.segment.length() : 0.0;
        sides.push_back(side);
    }
    std::vector<bool> isCut(n, false);
    for (std::size_t i = polyline.closed ? 0 : 1; i < sides.size(); ++i) {
        auto& in = sides[(i + n - 1) % n];
        auto& out = sides[i];
        if (in.length <= 0.0 || out.length <= 0.0) {
            continue;
        }
        const auto direction = [](const Segment& s, double halfTurns) {
            return (s.b - s.a).normalized().rotated(Angle::fromRadians(halfTurns * 0.5 * s.sweep()));
        };
        if (std::abs(direction(in.segment, 1.0).cross(direction(out.segment, -1.0))) <= 1e-9) {
            continue; // smooth: no corner
        }
        if (in.fromStart + firstDistance > in.length + kLengthEps
            || out.fromEnd + secondDistance > out.length + kLengthEps) {
            ++result.skipped;
            continue;
        }
        in.fromEnd = firstDistance;
        out.fromStart = secondDistance;
        isCut[i] = true;
        ++result.corners;
    }
    const auto rest = [](const Side& side) {
        const bool whole = side.length <= 0.0 || (geo::isZero(side.fromStart) && geo::isZero(side.fromEnd));
        return whole ? side.segment : side.segment.sub(side.fromStart / side.length, 1.0 - side.fromEnd / side.length);
    };
    geo::Polyline out;
    out.closed = polyline.closed;
    for (std::size_t i = 0; i < n; ++i) {
        if (i == sides.size()) {
            out.vertices.push_back(polyline.vertices[i]); // the end of an open one
            break;
        }
        const Segment next = rest(sides[i]);
        if (isCut[i]) {
            const Segment before = rest(sides[(i + n - 1) % n]);
            if (before.b.distanceTo(next.a) > kLengthEps) {
                out.vertices.emplace_back(before.b, 0.0, before.endWidth, next.startWidth);
            }
        }
        out.vertices.emplace_back(next.a, next.bulge, next.startWidth, next.endWidth);
    }
    result.polyline = std::move(out);
    return result;
}

} // namespace pongocad::core::model
