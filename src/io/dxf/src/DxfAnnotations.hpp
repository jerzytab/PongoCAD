#pragma once

// Annotative objects, which libdxfrw knows nothing about: the list of scales,
// the scales of every object with its places in them, and the current one.

#include <microcad/core/geometry/Annotation.hpp>
#include <microcad/core/model/Document.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace microcad::io::dxf {

struct RawAnnotations {
    std::unordered_map<std::uint64_t, core::geometry::Annotation> objects; ///< by handles
    std::set<std::string, std::less<>> textStyles;                        ///< names of annotative ones
    std::set<std::string, std::less<>> dimensionStyles;
    std::set<std::string, std::less<>> blocks;
    std::optional<double> current{};
    std::vector<double> scales{}; ///< those offered
};

/// ASCII DXF only.
[[nodiscard]] RawAnnotations annotationsIn(const std::string& dxf);

/// An annotative object as written.
struct WrittenAnnotation {
    core::geometry::Annotation annotation;
    std::vector<core::model::EntityGeometry> shapes; ///< the object at each of the scales
    std::vector<std::string> pictures{};               ///< of a dimension: blocks for them
};

/// A group that tells which of the written objects a record is.
[[nodiscard]] std::string annotationMark(std::size_t index);

/// Puts everything into a finished file with such marks and takes them out.
[[nodiscard]] std::string withAnnotations(
    const std::string& dxf, const core::model::Document& document, const std::vector<WrittenAnnotation>& written
);

} // namespace microcad::io::dxf
