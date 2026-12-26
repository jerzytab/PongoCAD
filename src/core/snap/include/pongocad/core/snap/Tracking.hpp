#pragma once

// Object snap tracking (OTRACK, F11) and the Extension OSNAP mode.
//
// As in AutoCAD, a point is *acquired* by resting the cursor on an OSNAP
// point (the canvas decides when); acquired points then cast alignment rays
// (horizontal/vertical or the polar angles) and, at the ends of lines, an
// extension ray. The cursor snaps onto a ray near it, or onto the crossing of
// two rays. No Qt here.

#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Document.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace pongocad::core::snap {

struct TrackedPoint {
    geometry::Vec2 point{};
    /// Unit directions out of the ends of straight segments that end here.
    std::vector<geometry::Vec2> extensions;
};

/// The acquired points, at most kMaxPoints (oldest dropped first).
class TrackingPoints {
public:
    static constexpr std::size_t kMaxPoints = 7;

    /// Adds the point, or removes it when it is already acquired (AutoCAD:
    /// resting on an acquired point again releases it). Returns true if added.
    bool toggle(const TrackedPoint& point, double tolerance);
    void clear() noexcept;
    [[nodiscard]] std::span<const TrackedPoint> points() const noexcept;
    [[nodiscard]] bool empty() const noexcept;

private:
    std::vector<TrackedPoint> points_;
};

/// Unit directions out of line / polyline segment ends at `endpoint`.
[[nodiscard]] std::vector<geometry::Vec2> extensionDirectionsAt(
    const model::Document& document,
    const geometry::Vec2& endpoint,
    double tolerance
);

/// A line or a circle the cursor has rested on, for the Parallel and Apparent
/// Intersection modes. A copy: a side of a polyline or an arc counts whole.
struct HeldCurve {
    std::variant<geometry::LineSegment, geometry::Circle> shape;
    geometry::Vec2 at{}; ///< where the cursor was, on it
    std::optional<geometry::Arc> arc{}; ///< the part of the circle that is drawn, if not all

    /// The same curve, wherever it was touched.
    [[nodiscard]] bool sameAs(const HeldCurve& other) const;
};

/// The visible line or arc nearest the cursor, also inside blocks and behind
/// the view of a sheet.
[[nodiscard]] std::optional<HeldCurve> curveAt(
    const model::Document& document, const geometry::Vec2& cursor, double aperture
);

/// Adds the curve as the newest; the oldest of too many is dropped.
void holdCurve(std::vector<HeldCurve>& held, const HeldCurve& curve);

enum class TrackingKind { Alignment, Extension, Parallel, Crossing, Apparent };

struct TrackingRay {
    geometry::Vec2 origin{};
    geometry::Vec2 direction{}; ///< unit
    TrackingKind kind{TrackingKind::Alignment};
};

struct TrackingHit {
    geometry::Vec2 point{};
    TrackingKind kind{TrackingKind::Alignment};
    std::vector<TrackingRay> rays; ///< to draw: one, two for a crossing, those needed to reach an apparent one
    double distance{};              ///< from the ray's origin (single ray)
    double angleDegrees{};          ///< direction of the single ray
};

struct TrackingOptions {
    bool alignment{true};          ///< OTRACK rays from every acquired point
    bool extension{true};          ///< the Extension OSNAP mode
    double polarStepDegrees{0.0};  ///< 0: only 0/90/180/270
    double axisDegrees{0.0};       ///< the X axis the steps are counted from
    /// The Parallel mode: rays from `from` along each of the lines.
    std::span<const HeldCurve> parallelTo{};
    std::optional<geometry::Vec2> from{};
};

/// The tracked point under the cursor, if a ray passes within `aperture`.
[[nodiscard]] std::optional<TrackingHit> findTracking(
    std::span<const TrackedPoint> points,
    const geometry::Vec2& cursor,
    double aperture,
    const TrackingOptions& options
);

/// Where two of the curves would cross if they were long enough, near the cursor.
[[nodiscard]] std::optional<TrackingHit> findApparentIntersection(
    std::span<const HeldCurve> curves, const geometry::Vec2& cursor, double aperture
);

} // namespace pongocad::core::snap
