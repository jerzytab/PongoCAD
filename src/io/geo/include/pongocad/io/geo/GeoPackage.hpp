#pragma once

#include <pongocad/io/geo/FeatureSet.hpp>

#include <filesystem>

namespace pongocad::io::geo {

/// A layer in a GeoPackage, which is a database with any number of them.
struct MapTable {
    std::string name{};
    std::string title{};
    std::string system{};  ///< as in FeatureSet
    std::string changed{}; ///< when, as the program that did it tells
};

/// Those with shapes, in the order of the file. The errors are texts for the user.
[[nodiscard]] std::expected<std::vector<MapTable>, std::string> tablesOfGeoPackage(const std::filesystem::path& file);
/// `table`: empty for the first one.
[[nodiscard]] std::expected<FeatureSet, std::string> readGeoPackage(const std::filesystem::path& file, std::string_view table, const Area& area = std::nullopt);

} // namespace pongocad::io::geo
