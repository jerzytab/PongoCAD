#pragma once

// Tables. libdxfrw does not know ACAD_TABLE, so a table is written as an
// INSERT of a block with its picture, which every program shows, and its cells
// go along as extended data. Reading, that data and the ACAD_TABLEs of AutoCAD
// both become a text after the INSERT, which passes through libdxfrw.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace microcad::io::dxf {

/// The application whose extended data it is.
inline constexpr std::string_view kTableApplication = "MICROCAD";

struct PackedTable {
    std::vector<double> columns{};
    std::vector<double> rows{};
    std::vector<std::string> cells{}; ///< MTEXT, row by row
    bool title{false};
    int align{0};           ///< geometry::TextAlignH
    double textHeight{0.0}; ///< 0: that of the texts in the block
    std::string style{};    ///< empty: that of the texts in the block
};

[[nodiscard]] std::string packTable(const PackedTable& table);
/// nullopt for ordinary texts.
[[nodiscard]] std::optional<PackedTable> unpackTable(std::string_view text);

/// ACAD_TABLE and our INSERTs as INSERTs followed by packed tables.
[[nodiscard]] std::string tablesAsTexts(const std::string& dxf);
/// The other way, for a file written by libdxfrw.
[[nodiscard]] std::string textsAsTables(const std::string& dxf);

} // namespace microcad::io::dxf
