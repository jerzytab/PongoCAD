#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace pongocad::io::dxf {

/// The file with a marked TEXT in place of every object that libdxfrw would pass over without a word, such as solids,
/// so that the user is told of them.
[[nodiscard]] std::string unknownAsTexts(const std::string& dxf);

/// The type of the object that such a text stands for.
[[nodiscard]] std::optional<std::string> unknownType(std::string_view text);

} // namespace pongocad::io::dxf
