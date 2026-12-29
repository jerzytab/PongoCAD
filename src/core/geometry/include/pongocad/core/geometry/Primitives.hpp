#pragma once

#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/geometry/Vec2.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace pongocad::core::geometry {

/// POINT object: a node other geometry can snap to.
struct Point {
    Vec2 position{};

    [[nodiscard]] constexpr BoundingBox boundingBox() const noexcept {
        return BoundingBox{position, position};
    }
    [[nodiscard]] constexpr Vec2 closestPoint(const Vec2& /*point*/) const noexcept { return position; }
    [[nodiscard]] double distanceToPoint(const Vec2& point) const noexcept { return position.distanceTo(point); }
};

struct LineSegment {
    Vec2 start{};
    Vec2 end{};

    constexpr LineSegment() noexcept = default;
    constexpr LineSegment(const Vec2& s, const Vec2& e) noexcept
        : start{s}, end{e} {}

    [[nodiscard]] double length() const noexcept;
    [[nodiscard]] constexpr double lengthSquared() const noexcept {
        return start.distanceSquaredTo(end);
    }

    [[nodiscard]] constexpr Vec2 midpoint() const noexcept {
        return geometry::midpoint(start, end);
    }

    [[nodiscard]] Vec2 direction() const noexcept;

    [[nodiscard]] constexpr Vec2 pointAt(double t) const noexcept {
        return lerp(start, end, t);
    }

    [[nodiscard]] constexpr BoundingBox boundingBox() const noexcept {
        return BoundingBox::fromTwoPoints(start, end);
    }

    /// Unclamped parameter t along the infinite line through start and end.
    [[nodiscard]] double projectParameter(const Vec2& point) const noexcept;

    /// Clamped parameter t in [0, 1] along the segment.
    [[nodiscard]] double clampedParameter(const Vec2& point) const noexcept;

    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const noexcept;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const noexcept;
};

struct Circle {
    Vec2 center{};
    double radius{1.0};

    constexpr Circle() noexcept = default;
    constexpr Circle(const Vec2& c, double r) noexcept
        : center{c}, radius{r} {}

    [[nodiscard]] constexpr double circumference() const noexcept {
        return kTwoPi * radius;
    }

    [[nodiscard]] constexpr double area() const noexcept {
        return kPi * radius * radius;
    }

    [[nodiscard]] Vec2 pointAt(Angle angle) const noexcept;

    /// Returns the 4 quadrant points (0, 90, 180, 270 degrees) for OSNAP Quadrant.
    [[nodiscard]] constexpr std::array<Vec2, 4> quadrantPoints() const noexcept {
        return {
            Vec2{center.x + radius, center.y},
            Vec2{center.x, center.y + radius},
            Vec2{center.x - radius, center.y},
            Vec2{center.x, center.y - radius}
        };
    }

    [[nodiscard]] constexpr BoundingBox boundingBox() const noexcept {
        return BoundingBox{
            Vec2{center.x - radius, center.y - radius},
            Vec2{center.x + radius, center.y + radius}
        };
    }

    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const noexcept;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const noexcept;
};

/// Circular arc defined counter-clockwise from startAngle to endAngle (DXF / AutoCAD convention).
struct Arc {
    Vec2 center{};
    double radius{1.0};
    Angle startAngle{};
    Angle endAngle{};

    constexpr Arc() noexcept = default;
    constexpr Arc(
        const Vec2& c,
        double r,
        Angle start,
        Angle end
    ) noexcept
        : center{c}, radius{r}, startAngle{start}, endAngle{end} {}

    /// Creates an Arc passing through 3 non-collinear points (p1 -> p2 -> p3).
    [[nodiscard]] static std::optional<Arc> fromThreePoints(
        const Vec2& p1,
        const Vec2& p2,
        const Vec2& p3,
        double eps = kDefaultEps
    ) noexcept;

    [[nodiscard]] Angle sweepAngle() const noexcept;
    [[nodiscard]] Angle midAngle() const noexcept;

    [[nodiscard]] Vec2 startPoint() const noexcept;
    [[nodiscard]] Vec2 endPoint() const noexcept;
    [[nodiscard]] Vec2 midPoint() const noexcept;
    [[nodiscard]] double length() const noexcept;

    [[nodiscard]] bool containsAngle(Angle angle, double eps = kDefaultEps) const noexcept;
    [[nodiscard]] BoundingBox boundingBox() const noexcept;

    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const noexcept;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const noexcept;
};

struct PolylineVertex {
    Vec2 position{};
    /// DXF bulge = tan(included_angle / 4). 0.0 means straight segment; >0 CCW arc; <0 CW arc.
    double bulge{0.0};
    /// Of the segment beginning here, in units of the drawing: see WidePolyline.hpp.
    double startWidth{0.0};
    double endWidth{0.0};

    constexpr PolylineVertex() noexcept = default;
    constexpr PolylineVertex(const Vec2& pos, double b = 0.0, double start = 0.0, double end = 0.0) noexcept
        : position{pos}, bulge{b}, startWidth{start}, endWidth{end} {}
};

/// Converts a segment with non-zero bulge from p1 to p2 into a CCW Arc.
[[nodiscard]] std::optional<Arc> bulgeToArc(
    const Vec2& p1,
    const Vec2& p2,
    double bulge,
    double eps = kDefaultEps
) noexcept;

struct Polyline {
    std::vector<PolylineVertex> vertices{};
    bool closed{false};

    [[nodiscard]] std::size_t segmentCount() const noexcept;
    /// With the width of the segments.
    [[nodiscard]] BoundingBox boundingBox() const noexcept;
    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const noexcept;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const noexcept;

    [[nodiscard]] static Polyline makeRectangle(const Vec2& cornerA, const Vec2& cornerB);
    [[nodiscard]] static Polyline makeRegularPolygon(
        const Vec2& center,
        double radius,
        int sides,
        Angle rotation = Angle::fromRadians(0.0),
        bool inscribed = true
    );
};

} // namespace pongocad::core::geometry
