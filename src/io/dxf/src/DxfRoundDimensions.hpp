#pragma once

// Dimensions of arc lengths and radii with a jog. They are entities of their
// own, ARC_DIMENSION and LARGE_RADIAL_DIMENSION, which libdxfrw does not know,
// and nearly the same as an angular one and a radius, which it does.

#include <pongocad/core/geometry/Dimension.hpp>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace pongocad::io::dxf {

/// By their handles.
struct RoundDimensions {
    struct Jogged {
        core::geometry::Vec2 center{}; ///< the one shown
        core::geometry::Vec2 jog{};
    };
    std::unordered_set<std::uint64_t> arcs;
    std::unordered_map<std::uint64_t, Jogged> jogged;

    [[nodiscard]] bool empty() const noexcept { return arcs.empty() && jogged.empty(); }
};

/// The file with a DIMENSION in place of each of them.
[[nodiscard]] std::string roundDimensionsAsUsual(const std::string& dxf, RoundDimensions& found);

/// The lowest bits of group 70.
inline constexpr int kJoggedRadiusType = 9;
/// Goes in place of the line that names the subclass of a radius.
[[nodiscard]] std::string joggedRadiusGroups(const core::geometry::Dimension& d);
/// Goes at the end of the dimension of three points that stands for an arc length.
[[nodiscard]] std::string arcLengthGroups(const core::geometry::Dimension& d);
/// Names the entities and adds their classes.
[[nodiscard]] std::string withRoundDimensions(std::string dxf);

/// The X axis of an Ordinate: AutoCAD tells the direction measured by it.
[[nodiscard]] core::geometry::Angle ordinateLevel(const core::geometry::Dimension& d);

} // namespace pongocad::io::dxf
