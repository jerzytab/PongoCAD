#pragma once

#include <string>
#include <string_view>

namespace pongocad::io::geo {

/// "EPSG:2178" of all the ways in which programs write it, and "OGC:CRS84". Others stay as they are.
[[nodiscard]] std::string systemNamed(std::string_view name);

/// "urn:ogc:def:crs:EPSG::2178" and "http://www.opengis.net/def/crs/EPSG/0/2178", but not "EPSG:2178".
[[nodiscard]] bool isByStandard(std::string_view name) noexcept;

} // namespace pongocad::io::geo
