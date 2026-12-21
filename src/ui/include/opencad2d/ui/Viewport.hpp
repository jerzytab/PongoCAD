#pragma once

#include <opencad2d/core/geometry/BoundingBox.hpp>
#include <opencad2d/core/geometry/Vec2.hpp>

#include <QPointF>
#include <QSizeF>

#include <cstdint>

namespace opencad2d::ui {

/// World <-> screen transform of the model-space canvas.
///
/// World units have Y up; screen pixels have Y down. The view can be rotated
/// in 90 degree steps. This is the only place that converts between the two
/// (see docs/architecture.md). Depends on QtCore only, so it is unit-tested
/// without a QApplication.
class Viewport {
public:
    static constexpr double kMinPixelsPerUnit = 1e-12;
    static constexpr double kMaxPixelsPerUnit = 1e12;

    void setScreenSize(const QSizeF& size) noexcept;
    [[nodiscard]] QSizeF screenSize() const noexcept;

    [[nodiscard]] core::geometry::Vec2 screenToWorld(const QPointF& screenPos) const noexcept;
    [[nodiscard]] QPointF worldToScreen(const core::geometry::Vec2& worldPos) const noexcept;

    [[nodiscard]] double pixelsPerUnit() const noexcept;
    /// World length of `pixels` screen pixels (pick boxes, snap aperture).
    [[nodiscard]] double pixelsToWorld(double pixels) const noexcept;
    /// Normalised quarter turns in [0, 3].
    [[nodiscard]] int quarterTurns() const noexcept;

    void panByScreenDelta(double dx, double dy) noexcept;
    /// Zooms by `factor`, keeping the world point under `anchorScreen` fixed.
    void zoomAt(const QPointF& anchorScreen, double factor) noexcept;
    /// Fits `box` into the screen with a margin and resets the rotation.
    void zoomToBox(const core::geometry::BoundingBox& box) noexcept;
    /// Fits any box, however small, into the screen less a margin in pixels.
    void fitBox(const core::geometry::BoundingBox& box, double margin) noexcept;
    /// Puts a world point at a screen point, at a zoom, unrotated.
    void showAt(const core::geometry::Vec2& world, const QPointF& screen, double pixelsPerUnit) noexcept;
    /// Rotates by quarter turns around the screen centre.
    void rotateQuarterTurns(int delta) noexcept;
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
    void keepWorldPointAt(const core::geometry::Vec2& world, const QPointF& screen) noexcept;

    core::geometry::Vec2 panOffsetWorld_{50.0, 15.0};
    double pixelsPerUnit_{2.4};
    int quarterTurns_{0};
    QSizeF screenSize_{};
    std::uint64_t revision_{0};
};

} // namespace opencad2d::ui
