#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/model/Color.hpp>

#include <optional>
#include <string>
#include <vector>

namespace pongocad::core::model {

/// A file of a map under the model: seen, snapped to and asked for data, but no object of the drawing.
struct MapLayer {
    std::string name{};
    std::string file{};   ///< with forward slashes; absolute, as those of pictures
    std::string table{};  ///< of a file with many layers (GeoPackage); empty in others
    std::string system{}; ///< the user's word when the file does not say in what system it is: "EPSG:2178"
    geometry::Rgb color{0, 150, 136};
    bool visible{true};

    [[nodiscard]] bool operator==(const MapLayer&) const noexcept = default;
};

struct MapContents {
    std::vector<MapLayer> layers{}; ///< the first one is on top
    /// The project area: no more is read of the files. In coordinates of the drawing.
    std::optional<geometry::BoundingBox> area{};

    [[nodiscard]] bool empty() const noexcept { return layers.empty() && !area; }
};

} // namespace pongocad::core::model
