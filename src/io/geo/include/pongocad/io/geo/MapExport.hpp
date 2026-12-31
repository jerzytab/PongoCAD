#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/io/geo/PlacedMap.hpp>

#include <span>

namespace pongocad::io::geo {

/// A layer to be written: features of one kind.
struct MapSheet {
    std::string name{};
    FeatureSet set{};
};

/// Names in the language of the user.
struct ExportNames {
    std::string layer{"layer"}, text{"text"}, height{"height"}, rotation{"rotation"}, block{"block"};
    std::string points{"points"}, lines{"lines"}, areas{"areas"}; ///< after the name of a layer with several kinds
};

struct MapExport {
    std::vector<MapSheet> sheets{};
    std::size_t leftOut{0}; ///< objects of kinds that maps do not have, and those off the map
};

/// The objects by their layers and kinds, with their data. Closed lines, circles, regions and hatches become areas; texts
/// and blocks become points that say what they show. `place`: from the drawing to the map; `chordError`: in the drawing.
[[nodiscard]] MapExport mapExport(const core::model::Document& document, std::span<const core::model::Entity* const> objects, const PlacedMap::Place& place,
                                  double chordError, const ExportNames& names);

/// The coordinate system for other programs.
struct SystemText {
    int number{0}; ///< in the EPSG list
    std::string name{};
    std::string wkt{};
    std::string esri{}; ///< in the words of ArcGIS
};

struct MapFile {
    std::string ending{}; ///< "shp"
    std::string contents{};
};

/// All the sheets in one file. The errors are texts for the user.
[[nodiscard]] std::expected<std::string, std::string> geoPackageOf(const std::vector<MapSheet>& sheets, const SystemText& system);
/// All of them in one file; the coordinates have to be longitudes and latitudes, as the standard says.
[[nodiscard]] std::string geoJsonOf(const std::vector<MapSheet>& sheets, const std::string& layerField);
/// The files that make one shapefile together. Names of fields are cut to 10 bytes and texts to 254, as it has no more room.
[[nodiscard]] std::expected<std::vector<MapFile>, std::string> shapeFileOf(const MapSheet& sheet, const SystemText& system);

} // namespace pongocad::io::geo
