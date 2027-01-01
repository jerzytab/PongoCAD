#pragma once

// Places on a curve by a parameter, as AutoCAD counts them: along a line its length, on circles, arcs and ellipses an
// angle in radians, on a polyline the number of the vertex and the part of the segment after it, on a spline its own.

#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Entity.hpp>

#include <functional>
#include <optional>
#include <vector>

namespace pongocad::core::model {

class ParametricCurve {
public:
    /// nullopt for objects that are no curve or have no end. Keeps nothing of the geometry.
    [[nodiscard]] static std::optional<ParametricCurve> of(const EntityGeometry& geometry);

    [[nodiscard]] double first() const noexcept { return breaks_.front(); }
    [[nodiscard]] double last() const noexcept { return breaks_.back(); }
    [[nodiscard]] bool has(double param) const noexcept;
    [[nodiscard]] bool isClosed() const noexcept { return closed_; }
    [[nodiscard]] double length() const noexcept { return lengths_.back(); }

    // For parameters that the curve has.
    [[nodiscard]] geometry::Vec2 pointAt(double param) const { return place_(param).point; }
    [[nodiscard]] geometry::Vec2 derivativeAt(double param) const { return place_(param).derivative; }
    [[nodiscard]] double lengthTo(double param) const;

    /// nullopt when the curve is shorter.
    [[nodiscard]] std::optional<double> paramAtLength(double length) const;
    /// Of the nearest point.
    [[nodiscard]] double paramNearest(const geometry::Vec2& point) const;

private:
    struct Place {
        geometry::Vec2 point{};
        geometry::Vec2 derivative{};
    };
    ParametricCurve(std::vector<double> breaks, std::function<Place(double)> place, bool closed);
    [[nodiscard]] double lengthBetween(double from, double to) const;

    std::vector<double> breaks_; ///< between them the curve is smooth
    std::function<Place(double)> place_;
    std::vector<double> lengths_{}; ///< from the beginning to each of them
    bool closed_{false};
};

} // namespace pongocad::core::model
