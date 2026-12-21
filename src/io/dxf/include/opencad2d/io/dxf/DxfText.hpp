#pragma once

// Text codes of DXF: "%%c" in TEXT and "\P", "{\H2.5;...}" in MTEXT, to and
// from the plain UTF-8 lines MicroCAD keeps.

#include <string>
#include <string_view>

namespace opencad2d::io::dxf {

/// TEXT: %%c Ø, %%d °, %%p ±, %%nnn a character; %%u and %%o are dropped.
[[nodiscard]] std::string plainFromText(std::string_view raw);
[[nodiscard]] std::string textFromPlain(std::string_view plain);

/// MTEXT: paragraphs become '\n'; fonts, colours and heights are dropped;
/// a stacked fraction becomes "1/2".
[[nodiscard]] std::string plainFromMText(std::string_view raw);
[[nodiscard]] std::string mtextFromPlain(std::string_view plain);

} // namespace opencad2d::io::dxf
