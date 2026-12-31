#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Rgb.hpp>
#include <pongocad/core/model/Color.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace pongocad::core::model {

/// A map under the model: seen, snapped to and asked for data, but no object of the drawing.
struct MapLayer {
    /// A file, or a service that gives pictures over the internet: one that answers questions, or two kinds with tiles.
    enum class Source : std::uint8_t { File, Wms, Wmts, Tiles };

    std::string name{};
    std::string file{};   ///< with forward slashes; absolute, as those of pictures. Of a service its address
    std::string table{};  ///< of a file or a service with many layers; empty in others
    std::string system{}; ///< the user's word when the file does not say in what system it is: "EPSG:2178"
    geometry::Rgb color{0, 150, 136};
    bool visible{true};
    Source source{Source::File};
    std::string style{}; ///< of a service; empty: the one it proposes
    int fade{0};         ///< percent, of pictures; at most kMostFade

    static constexpr int kMostFade = 90;
    [[nodiscard]] bool isFile() const noexcept { return source == Source::File; }

    [[nodiscard]] bool operator==(const MapLayer&) const noexcept = default;
};

struct MapContents {
    std::vector<MapLayer> layers{}; ///< the first one is on top
    /// The project area: no more is read of the files. In coordinates of the drawing.
    std::optional<geometry::BoundingBox> area{};

    [[nodiscard]] bool empty() const noexcept { return layers.empty() && !area; }
};

} // namespace pongocad::core::model
