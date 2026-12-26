#pragma once

#include <cmath>

namespace pongocad::core::model {

/// How points are drawn, all in a drawing alike (PDMODE and PDSIZE). Like in
/// AutoCAD, `mode` is one of the marks plus any of the frames.
struct PointStyle {
    enum Mark { kDot, kNothing, kPlus, kCross, kTick, kMarks };
    static constexpr int kCircle = 32;
    static constexpr int kSquare = 64;

    int mode{kCross};
    /// The whole mark: in units of the drawing; negative: in percent of the
    /// height of the screen; 0: small, whatever the zoom.
    double size{0.0};

    [[nodiscard]] constexpr int mark() const noexcept { return mode % kCircle; }
    [[nodiscard]] constexpr bool inCircle() const noexcept { return (mode & kCircle) != 0; }
    [[nodiscard]] constexpr bool inSquare() const noexcept { return (mode & kSquare) != 0; }

    [[nodiscard]] bool isValid() const noexcept {
        return mode >= 0 && mode < kCircle + kSquare + kCircle && mark() < kMarks && std::isfinite(size);
    }

    [[nodiscard]] bool operator==(const PointStyle&) const noexcept = default;
};

} // namespace pongocad::core::model
