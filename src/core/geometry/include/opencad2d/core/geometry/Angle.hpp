#pragma once

#include <opencad2d/core/geometry/Tolerance.hpp>

#include <cmath>
#include <numbers>

namespace opencad2d::core::geometry {

inline constexpr double kPi = std::numbers::pi;
inline constexpr double kTwoPi = 2.0 * std::numbers::pi;
inline constexpr double kHalfPi = 0.5 * std::numbers::pi;

class Angle {
public:
    constexpr Angle() noexcept = default;

    [[nodiscard]] static constexpr Angle fromRadians(double radians) noexcept {
        return Angle{radians};
    }

    [[nodiscard]] static constexpr Angle fromDegrees(double degrees) noexcept {
        return Angle{degrees * (kPi / 180.0)};
    }

    [[nodiscard]] constexpr double radians() const noexcept {
        return radians_;
    }

    [[nodiscard]] constexpr double degrees() const noexcept {
        return radians_ * (180.0 / kPi);
    }

    [[nodiscard]] Angle normalizedTwoPi() const noexcept {
        double r = std::fmod(radians_, kTwoPi);
        if (r < 0.0) {
            r += kTwoPi;
        }
        if (isClose(r, kTwoPi)) {
            r = 0.0;
        }
        return Angle{r};
    }

    [[nodiscard]] Angle normalizedSymmetric() const noexcept {
        double r = std::fmod(radians_ + kPi, kTwoPi);
        if (r <= 0.0) {
            r += kTwoPi;
        }
        return Angle{r - kPi};
    }

    [[nodiscard]] constexpr Angle operator+(Angle other) const noexcept {
        return Angle{radians_ + other.radians_};
    }

    [[nodiscard]] constexpr Angle operator-(Angle other) const noexcept {
        return Angle{radians_ - other.radians_};
    }

    [[nodiscard]] constexpr Angle operator*(double scalar) const noexcept {
        return Angle{radians_ * scalar};
    }

    [[nodiscard]] constexpr Angle operator-() const noexcept {
        return Angle{-radians_};
    }

private:
    explicit constexpr Angle(double radians) noexcept : radians_{radians} {}

    double radians_{0.0};
};

/// Returns the counter-clockwise angular sweep from start to end in [0, 2*pi].
[[nodiscard]] inline double ccwSweepRadians(Angle start, Angle end, double eps = kDefaultEps) noexcept {
    const double s = start.normalizedTwoPi().radians();
    const double e = end.normalizedTwoPi().radians();
    double diff = e - s;
    if (diff < -eps) {
        diff += kTwoPi;
    } else if (diff < 0.0) {
        diff = 0.0;
    }
    return diff;
}

/// Checks whether testAngle lies on the counter-clockwise arc from start to end.
[[nodiscard]] inline bool isAngleOnCcwSweep(
    Angle testAngle,
    Angle start,
    Angle end,
    double eps = kDefaultEps
) noexcept {
    const double totalSweep = ccwSweepRadians(start, end, eps);
    const double testSweep = ccwSweepRadians(start, testAngle, eps);
    return testSweep <= totalSweep + eps || isClose(testSweep, kTwoPi, eps);
}

} // namespace opencad2d::core::geometry
