#pragma once

// Texts and symbols in linetypes, which libdxfrw neither reads nor writes.
//
// DXF knows texts in a linetype, but symbols only as shapes from a separate
// .shx file. So that other programs show them, symbols are written as inserts
// along the lines, of blocks whose names begin with kMarkBlock; when reading,
// these are left out. The whole pattern is in the extended data of the
// linetype.
//
// AutoCAD refuses a file with more than 12 dashes in a linetype. Of a longer
// pattern only the part that repeats is written, and its texts become inserts too.

#include <pongocad/core/geometry/Dashes.hpp>
#include <pongocad/core/model/Document.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::io::dxf {

inline constexpr std::string_view kMarkBlock = "PONGO_ZNAK_";
inline constexpr std::string_view kOldMarkBlock = "MCAD_ZNAK_"; ///< in older files
[[nodiscard]] bool isMarkBlock(std::string_view name) noexcept;

/// The drawing with inserts of the symbols of its lines; nullopt when there are none.
[[nodiscard]] std::optional<core::model::Document> withSymbolsOfLines(const core::model::Document& document);

/// The dashes other programs get: always at least two, at most 12.
[[nodiscard]] std::vector<double> writtenDashes(const core::geometry::LinePattern& pattern);
/// What replaces group 74 (no shape) of the dash `index`. `style` is the
/// handle of the text style "Standard".
[[nodiscard]] std::string dashGroups(const core::geometry::LinePattern& pattern, std::size_t index, std::string_view style);
/// The pattern as extended data; empty when the dashes say everything.
[[nodiscard]] std::string patternData(const core::geometry::LinePattern& pattern);

/// Collects the pattern of one LTYPE from its groups.
class RawLinetype {
public:
    std::string name;

    void read(std::string_view code, std::string_view value);
    /// nullopt when the dashes say everything.
    [[nodiscard]] std::optional<core::geometry::LinePattern> pattern() const;

private:
    struct Element {
        double length{0.0};
        int flags{0};
        double height{0.0};
        double x{0.0};
        double y{0.0};
        std::string text{};
    };
    std::vector<Element> elements_;
    bool ours_{false};
    core::geometry::LinePattern own_{}; ///< from the extended data
};

} // namespace pongocad::io::dxf
