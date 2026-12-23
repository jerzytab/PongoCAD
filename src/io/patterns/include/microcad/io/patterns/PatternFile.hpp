#pragma once

// Linetypes (.lin) and hatch patterns (.pat) as AutoCAD keeps them: texts,
// given here in UTF-8.

#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/core/model/LineStyle.hpp>
#include <microcad/io/patterns/ShapeFile.hpp>

#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace microcad::io::patterns {

/// Gives the shape `name` of the file, e.g. "BOX" of "ltypeshp.shx"; nullptr
/// when there is none.
using FindShape = std::function<const Shape*(const std::string& file, const std::string& name)>;

struct LinetypeEntry {
    core::model::Linetype linetype{};
    std::string missing{}; ///< the shape file without which its symbols are not drawn
};

struct LinetypeFile {
    std::vector<LinetypeEntry> linetypes{};
    std::vector<std::string> broken{}; ///< names of those that make no sense
};

struct HatchFile {
    std::vector<core::geometry::HatchPattern> patterns{};
    std::vector<std::string> broken{};
};

/// Of two with the same name the later one holds, as in AutoCAD.
[[nodiscard]] LinetypeFile readLinetypes(std::string_view text, const FindShape& findShape);
/// SOLID is left out: it is not made of lines.
[[nodiscard]] HatchFile readHatchPatterns(std::string_view text);
[[nodiscard]] std::string writeHatchPatterns(std::span<const core::geometry::HatchPattern> patterns);

/// For files with sizes in inches.
void scale(core::geometry::LinePattern& pattern, double factor);
void scale(core::geometry::HatchPattern& pattern, double factor);

} // namespace microcad::io::patterns
