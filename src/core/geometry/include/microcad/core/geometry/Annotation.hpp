#pragma once

#include <vector>

namespace microcad::core::geometry {

/// Scales are in millimetres of paper per drawing unit, 0.02 for 1:50. Files
/// round them, so they are compared loosely.
[[nodiscard]] bool isSameScale(double a, double b) noexcept;

/// What makes a text, dimension, leader or insert annotative: it keeps its size
/// on paper in every scale it has. Its place is one for all of them.
struct Annotation {
    std::vector<double> scales{}; ///< from the largest; empty: an ordinary object
    double shown{1.0};            ///< the scale its sizes in the drawing are for now

    [[nodiscard]] bool isOn() const noexcept { return !scales.empty(); }
    [[nodiscard]] bool has(double scale) const noexcept;
    /// Drawing units in a millimetre of paper; 1 for an ordinary object.
    [[nodiscard]] double unitsPerMm() const noexcept { return isOn() ? 1.0 / shown : 1.0; }

    /// Those that are not positive are left out.
    void setScales(std::vector<double> newScales);
    void add(double scale);

    [[nodiscard]] bool operator==(const Annotation& other) const noexcept;
};

} // namespace microcad::core::geometry
