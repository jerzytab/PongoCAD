#pragma once

// Tables. libdxfrw does not know ACAD_TABLE, so a table is written as an
// INSERT of a block with its picture, which every program shows, and its cells
// go along as extended data. An object holds only 16 kB of it, so what does
// not fit goes to the objects of the picture. Reading, that data and the
// ACAD_TABLEs of AutoCAD both become a text after the INSERT, which passes
// through libdxfrw.

#include <pongocad/core/geometry/Table.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::io::dxf {

/// The application whose extended data it is.
inline constexpr std::string_view kTableApplication = "PONGOCAD";
/// Its name in older files.
inline constexpr std::string_view kOldTableApplication = "MICROCAD";
[[nodiscard]] constexpr bool isOurApplication(std::string_view name) noexcept {
    return name == kTableApplication || name == kOldTableApplication;
}

struct PackedTable {
    /// Without a position. The cells are MTEXT; of the text style there is
    /// only the name.
    core::geometry::Table table{};
    bool styled{true}; ///< false: the style is to be read from the picture
};

[[nodiscard]] std::string packTable(const PackedTable& packed);
/// nullopt for ordinary texts.
[[nodiscard]] std::optional<PackedTable> unpackTable(std::string_view text);

/// ACAD_TABLE and our INSERTs as INSERTs followed by packed tables.
[[nodiscard]] std::string tablesAsTexts(const std::string& dxf);
/// The other way, for a file written by libdxfrw.
[[nodiscard]] std::string textsAsTables(const std::string& dxf);

} // namespace pongocad::io::dxf
