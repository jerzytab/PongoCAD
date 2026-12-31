#pragma once

#include <string>

namespace pongocad::core::model {

/// On what map the drawing lies. The model of the drawing has the coordinates of the map, in the units of the drawing:
/// X to the east and Y to the north.
struct CoordinateSystem {
    std::string code{}; ///< "EPSG:2178"; empty: the drawing lies on no map
    std::string name{}; ///< for those who do not have the list

    [[nodiscard]] bool isSet() const noexcept { return !code.empty(); }
    [[nodiscard]] bool operator==(const CoordinateSystem&) const noexcept = default;
};

} // namespace pongocad::core::model
