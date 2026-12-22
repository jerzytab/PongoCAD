#pragma once

// Text codes of DXF: "%%c" in TEXT and "\P", "{\H2.5;...}" in MTEXT, to and
// from the UTF-8 lines and formats MicroCAD keeps. Fonts too: DXF names a
// file, MicroCAD a font family.

#include <microcad/core/geometry/Text.hpp>

#include <string>
#include <string_view>

namespace microcad::io::dxf {

/// The first file known for the family, else the family with ".ttf".
[[nodiscard]] std::string fontFileOf(std::string_view family);
/// An unknown .shx, which only AutoCAD can draw, becomes Simplex, AutoCAD's
/// own stand-in for missing fonts.
[[nodiscard]] std::string familyOfFontFile(std::string_view path);
/// DXF writes a slant to the left as 345 degrees.
[[nodiscard]] core::geometry::Angle obliqueFrom(double degrees);

/// TEXT: %%c Ø, %%d °, %%p ±, %%nnn a character; %%u, %%o and %%k are dropped.
[[nodiscard]] std::string plainFromText(std::string_view raw);
[[nodiscard]] std::string textFromPlain(std::string_view plain);

/// The same with %%u, %%o and %%k as formats: sets the content and the runs.
void readText(std::string_view raw, core::geometry::Text& text);
[[nodiscard]] std::string writeText(const core::geometry::Text& text);
/// Whether TEXT can say everything: one line with no formats but those above.
[[nodiscard]] bool fitsText(const core::geometry::Text& text) noexcept;

/// MTEXT: paragraphs become '\n'; fonts, colours and heights are dropped;
/// a stacked fraction becomes "1/2".
[[nodiscard]] std::string plainFromMText(std::string_view raw);
[[nodiscard]] std::string mtextFromPlain(std::string_view plain);

/// The same with formats: sets the content and the runs. Height and style are
/// to be set before; a height, width factor or slant that the whole MTEXT has
/// goes to the text itself.
void readMText(std::string_view raw, core::geometry::Text& text);
[[nodiscard]] std::string writeMText(const core::geometry::Text& text);

} // namespace microcad::io::dxf
