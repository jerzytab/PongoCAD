#pragma once

// Services that give pictures of maps over the internet (WMS, WMTS and plain tiles). Only what they say about themselves
// and what to ask them for: nothing here connects to anything (ADR 0153).

#include <pongocad/core/model/MapContents.hpp>
#include <pongocad/core/geometry/BoundingBox.hpp>

#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pongocad::io::geo {

/// Tiles of one size: all pictures of one scale.
struct TileLevel {
    std::string name{};
    double unitsPerPixel{0.0};
    core::geometry::Vec2 corner{}; ///< the upper left one, X to the east
    int tileWidth{0};
    int tileHeight{0};
    std::int64_t columns{0};
    std::int64_t rows{0};
};

struct TileSet {
    std::string name{};
    std::string system{};
    std::vector<TileLevel> levels{}; ///< from the coarsest
};

/// The tiles of a level that a layer has; the last ones too.
struct TileRange {
    std::int64_t firstColumn{0};
    std::int64_t lastColumn{0};
    std::int64_t firstRow{0};
    std::int64_t lastRow{0};
};

struct LayerTiles {
    std::string set{};
    std::vector<std::pair<std::string, TileRange>> ranges{}; ///< by names of levels; a level that is not here is whole
};

struct ServiceStyle {
    std::string name{};
    std::string title{};
};

struct ServiceLayer {
    std::string name{}; ///< empty for a group that is only a heading
    std::string title{};
    int depth{0}; ///< within groups
    std::vector<ServiceStyle> styles{}; ///< the first one is used when none is chosen
    std::string format{};
    bool opaque{false};
    std::string attribution{};
    std::optional<core::geometry::BoundingBox> degrees{}; ///< where it lies: longitude and latitude
    std::vector<std::string> systems{};                   ///< of WMS
    std::vector<LayerTiles> tiles{};                      ///< of the others
    std::string address{};                                ///< of a tile, with names in braces; empty when it is asked for with parameters
};

struct MapService {
    using Source = core::model::MapLayer::Source;

    Source source{Source::Wms};
    std::string title{};
    std::string terms{}; ///< fees and limits of use
    std::string version{};
    std::string address{}; ///< of pictures
    int mostPixels{0};     ///< on a side; 0: it does not say
    std::vector<ServiceLayer> layers{};
    std::vector<TileSet> sets{};

    [[nodiscard]] const ServiceLayer* find(std::string_view layer) const noexcept;
};

/// Without what is asked for: "https://a.pl/wms?map=x" of "https://a.pl/wms?map=x&REQUEST=GetCapabilities&LAYERS=y".
[[nodiscard]] std::string bareAddress(std::string_view address);
/// Where a service tells about itself.
[[nodiscard]] std::string capabilitiesAddress(std::string_view address, MapService::Source source);

/// Whether a system has the north first by its own definition.
using HasNorthFirst = std::function<bool(const std::string& system)>;

/// What a WMS or WMTS says about itself; which one it is, is found out. `asked`: the address it came from.
[[nodiscard]] std::expected<MapService, std::string> readMapService(std::string_view text, std::string_view asked, const HasNorthFirst& hasNorthFirst);
/// The words of an answer that is a report of a trouble; empty when it is something else.
[[nodiscard]] std::string troubleToldBy(std::string_view answer);
/// Tiles in the way of OpenStreetMap: "https://a.pl/{z}/{x}/{y}.png".
[[nodiscard]] MapService tileService(std::string_view address);

/// One picture to be asked for, and its place in the whole.
struct PicturePiece {
    std::string address{};
    int x{0};
    int y{0};
    int width{0};
    int height{0};
};

struct PicturePlan {
    core::geometry::BoundingBox box{}; ///< in the system of the service
    int width{0};
    int height{0};
    std::vector<PicturePiece> pieces{}; ///< none where the map has nothing
};

/// `northFirst`: whether the system has the north first by its definition.
[[nodiscard]] PicturePlan planOfPicture(const MapService& service, const ServiceLayer& layer, std::string_view style, const std::string& system, bool northFirst,
                                        const core::geometry::BoundingBox& box, int width, int height);
/// `unitsPerPixel`: the wanted sharpness; the nearest one that needs at most `mostPixels` is taken.
[[nodiscard]] PicturePlan planOfTiles(const MapService& service, const ServiceLayer& layer, std::string_view style, const LayerTiles& tiles,
                                      const core::geometry::BoundingBox& box, double unitsPerPixel, double mostPixels);

} // namespace pongocad::io::geo
