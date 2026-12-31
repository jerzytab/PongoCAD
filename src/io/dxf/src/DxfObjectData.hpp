#pragma once

// What the user tells about objects: extended data of an application of our
// own. The sets of fields are XRECORDs in a dictionary of the drawing, and so
// are the coordinate system of the map and the files of maps.

#include <pongocad/core/model/Document.hpp>

#include <libdxfrw.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::io::dxf {

inline constexpr std::string_view kDataApplication = "PONGOCAD_DATA";

/// nullptr when nothing is told about the object.
[[nodiscard]] core::model::ObjectDataPtr objectDataOf(const DRW_Entity& e);
/// ASCII DXF only.
[[nodiscard]] std::vector<core::model::DataSet> dataSetsIn(const std::string& dxf);

[[nodiscard]] core::model::CoordinateSystem coordinateSystemIn(const std::string& dxf);
/// The paths are as written.
[[nodiscard]] core::model::MapContents mapContentsIn(const std::string& dxf);

/// Goes among the groups of an object until withObjectData().
[[nodiscard]] std::string objectDataMark(std::size_t index);
/// Puts the data in place of the marks, and the sets and what is told about the map at the end. It gives out new handles.
[[nodiscard]] std::string withObjectData(
    std::string dxf, const core::model::Document& document, const std::vector<core::model::ObjectDataPtr>& data
);

} // namespace pongocad::io::dxf
