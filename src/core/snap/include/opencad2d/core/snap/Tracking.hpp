#pragma once

// Object snap tracking (OTRACK, F11) and the Extension OSNAP mode.
//
// As in AutoCAD, a point is *acquired* by resting the cursor on an OSNAP
// point (the canvas decides when); acquired points then cast alignment rays
// (horizontal/vertical or the polar angles) and, at the ends of lines, an
// extension ray. The cursor snaps onto a ray near it, or onto the crossing of
// two rays. No Qt here.

#include <opencad2d/core/geometry/Vec2.hpp>
#include <opencad2d/core/model/Document.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace opencad2d::core::snap {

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

enum class TrackingKind { Alignment, Extension, Crossing };

struct TrackingRay {
    geometry::Vec2 origin{};
    geometry::Vec2 direction{}; ///< unit
    TrackingKind kind{TrackingKind::Alignment};
};

struct TrackingHit {
    geometry::Vec2 point{};
    TrackingKind kind{TrackingKind::Alignment};
    std::vector<TrackingRay> rays; ///< one, or two for a crossing (to draw)
    double distance{};              ///< from the ray's origin (single ray)
    double angleDegrees{};          ///< direction of the single ray
};

struct TrackingOptions {
    bool alignment{true};          ///< OTRACK rays from every acquired point
    bool extension{true};          ///< the Extension OSNAP mode
    double polarStepDegrees{0.0};  ///< 0: only 0/90/180/270
};

/// The tracked point under the cursor, if a ray passes within `aperture`.
[[nodiscard]] std::optional<TrackingHit> findTracking(
    std::span<const TrackedPoint> points,
    const geometry::Vec2& cursor,
    double aperture,
    const TrackingOptions& options
);

} // namespace opencad2d::core::snap
