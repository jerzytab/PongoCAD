#pragma once

#include <pongocad/io/geo/FeatureSet.hpp>
#include <pongocad/io/geo/GeoPackage.hpp>

#include <functional>

namespace pongocad::io::geo {

/// Whether coordinates in a file have the north first. `byStandard`: the system is named in the way for which its own order
/// holds. `first`: the first point, as it is written.
using NorthFirst = std::function<bool(const std::string& system, bool byStandard, const core::geometry::Vec2& first)>;

/// Kinds of objects that have shapes, each with the name it has in the file. The errors are texts for the user.
[[nodiscard]] std::expected<std::vector<MapTable>, std::string> tablesOfGml(std::string_view text);
/// Of objects of one kind; faster than reading them. `kind`: empty for the first one.
[[nodiscard]] std::expected<std::string, std::string> systemOfGml(std::string_view text, std::string_view kind);
/// GML of any version and of any program, without its schema. Fields are named as the innermost elements.
[[nodiscard]] std::expected<FeatureSet, std::string> readGml(std::string_view text, std::string_view kind, const NorthFirst& isNorthFirst, const Area& area = std::nullopt);

} // namespace pongocad::io::geo
