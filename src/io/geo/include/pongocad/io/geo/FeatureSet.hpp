#pragma once

// What files of maps hold, read by code of our own (ADR 0150).

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/ObjectData.hpp>

#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::io::geo {

/// One plot, road or tree.
struct Feature {
    enum class Kind { Points, Lines, Areas };

    Kind kind{Kind::Points};
    /// Points: each part is one point. Areas: rings without the first point again at the end; what is within an even
    /// number of them is outside.
    std::vector<std::vector<core::geometry::Vec2>> parts{};
    std::vector<std::string> values{}; ///< as many as fields, written as in ObjectData

    [[nodiscard]] core::geometry::BoundingBox boundingBox() const noexcept;
};

/// The coordinates are as in the file, X to the east.
struct FeatureSet {
    std::vector<core::model::DataField> fields{};
    std::vector<Feature> features{};
    /// "EPSG:2178", a description in WKT, or empty when the file does not say.
    std::string system{};
    std::size_t leftOut{0}; ///< of kinds that are not read, or damaged; not those outside the area
};

using Area = std::optional<core::geometry::BoundingBox>;

/// The parts of a shapefile; only the first one has to be there.
struct ShapeFile {
    std::string_view shp{};
    std::string_view dbf{}; ///< the data
    std::string_view prj{}; ///< the coordinate system
    std::string_view cpg{}; ///< the alphabet of the data
};

/// Only features that reach into `area`, given in coordinates of the file. The error is a text for the user.
[[nodiscard]] std::expected<FeatureSet, std::string> readShapeFile(const ShapeFile& file, const Area& area = std::nullopt);
[[nodiscard]] std::expected<FeatureSet, std::string> readGeoJson(std::string_view text, const Area& area = std::nullopt);

/// More would not fit in the memory of a usual computer.
inline constexpr std::size_t kMostVertices = 20'000'000;

} // namespace pongocad::io::geo
