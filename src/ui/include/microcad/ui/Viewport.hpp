#pragma once

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/View.hpp>

#include <QPointF>
#include <QSizeF>

#include <cstdint>

namespace microcad::ui {

/// World <-> screen transform of the model-space canvas.
///
/// World units have Y up; screen pixels have Y down. The view can be turned
/// by any angle. This is the only place that converts between the two
/// (see docs/architecture.md). Depends on QtCore only, so it is unit-tested
/// without a QApplication.
class Viewport {
public:
    static constexpr double kMinPixelsPerUnit = 1e-12;
    static constexpr double kMaxPixelsPerUnit = 1e12;

    void setScreenSize(const QSizeF& size) noexcept;
    /// What was in the middle stays there.
    void resizeAroundMiddle(const QSizeF& size) noexcept;
    /// The same, showing as much of the drawing from top to bottom as before.
    void resizeKeepingHeight(const QSizeF& size) noexcept;
    [[nodiscard]] QSizeF screenSize() const noexcept;

    [[nodiscard]] core::geometry::Vec2 screenToWorld(const QPointF& screenPos) const noexcept;
    [[nodiscard]] QPointF worldToScreen(const core::geometry::Vec2& worldPos) const noexcept;

    [[nodiscard]] double pixelsPerUnit() const noexcept;
    /// World length of `pixels` screen pixels (pick boxes, snap aperture).
    [[nodiscard]] double pixelsToWorld(double pixels) const noexcept;
    /// The direction in the drawing that is level on the screen, in [0, 360).
    [[nodiscard]] core::geometry::Angle rotation() const noexcept;
    /// The same as a unit vector; exact when the view is turned by right angles.
    [[nodiscard]] const core::geometry::Vec2& levelDirection() const noexcept;

    void panByScreenDelta(double dx, double dy) noexcept;
    /// Zooms by `factor`, keeping the world point under `anchorScreen` fixed.
    void zoomAt(const QPointF& anchorScreen, double factor) noexcept;
    /// Fits `box` into the screen with a margin; the rotation stays.
    void zoomToBox(const core::geometry::BoundingBox& box) noexcept;
    /// Fits any box, however small, into the screen less a margin in pixels, unrotated.
    void fitBox(const core::geometry::BoundingBox& box, double margin) noexcept;
    /// Fits an area turned as this view is into the screen, to its edges.
    void showArea(const core::model::ViewArea& area) noexcept;
    /// What is on the screen now.
    [[nodiscard]] core::model::ViewArea area() const noexcept;
    /// Puts a world point at a screen point, at a zoom, unrotated.
    void showAt(const core::geometry::Vec2& world, const QPointF& screen, double pixelsPerUnit) noexcept;
    /// Rotates by quarter turns around the screen centre.
    void rotateQuarterTurns(int delta) noexcept;
    /// Makes a direction of the drawing level, around the screen centre.
    void turnTo(core::geometry::Angle level) noexcept;
    /// The first pan and zoom; the rotation stays.
    void resetView() noexcept;

    /// Spacing of minor grid lines: 10 * 5^k world units, the smallest such
    /// step that is at least `minPixels` apart on screen.
    [[nodiscard]] double gridMinorStep(double minPixels = 14.0) const noexcept;

    /// World-space box covering the whole screen (any rotation).
    [[nodiscard]] core::geometry::BoundingBox visibleWorldBounds() const noexcept;

    /// Changes on every pan, zoom, rotation or resize (cache key for rendering).
    [[nodiscard]] std::uint64_t revision() const noexcept;

private:
    [[nodiscard]] QPointF originScreen() const noexcept;
    void turnToDirection(const core::geometry::Vec2& level) noexcept;
    void keepWorldPointAt(const core::geometry::Vec2& world, const QPointF& screen) noexcept;

    core::geometry::Vec2 panOffsetWorld_{50.0, 15.0};
    double pixelsPerUnit_{2.4};
    core::geometry::Vec2 level_{1.0, 0.0}; ///< a unit vector
    QSizeF screenSize_{};
    std::uint64_t revision_{0};
};

} // namespace microcad::ui
