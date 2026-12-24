#pragma once

// The user coordinate system in DXF: libdxfrw skips the table of the named
// ones, always writes an unturned view of the world and hides group 51 of dimensions.

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/model/Ucs.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace microcad::io::dxf {

struct RawUcs {
    core::model::UcsState state{};
    std::size_t tilted{0}; ///< how many were left out, as they are not in the plane of the drawing
};

/// ASCII DXF only. `decoded` turns a name of the file into UTF-8.
[[nodiscard]] RawUcs ucsIn(const std::string& dxf, const std::function<std::string(std::string_view)>& decoded);

/// Dimension::level of the dimensions that have one, by handles.
[[nodiscard]] std::unordered_map<std::uint64_t, core::geometry::Angle> dimensionLevelsIn(const std::string& dxf);
/// The group for the common part of a DIMENSION; empty for the world.
[[nodiscard]] std::string dimensionLevelGroup(core::geometry::Angle level);

/// The records of the table UCS; the first one gets the handle `first`.
[[nodiscard]] std::string ucsRecords(const std::vector<core::model::NamedUcs>& named, std::uint64_t first);

/// Document::viewRotation() from the active VPORT.
[[nodiscard]] core::geometry::Angle viewRotationIn(const std::string& dxf);

/// The group of the active VPORT as it should be for the drawing; none for
/// those that libdxfrw writes well.
[[nodiscard]] std::optional<std::string> viewportGroup(
    std::string_view code, const core::model::Ucs& ucs, core::geometry::Angle viewRotation
);

} // namespace microcad::io::dxf
