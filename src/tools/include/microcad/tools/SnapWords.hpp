#pragma once

// Short names of the points of objects, as in -OSNAP: END, MID, CEN...
// Typed when a command asks for a point, one holds for that point only.

#include <microcad/core/snap/SnapEngine.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace microcad::tools {

/// The switch of one kind of points; nullptr stands for "None".
using SnapFlag = bool core::snap::SnapSettings::*;

/// Only for the short name itself: the whole words are also names of commands.
/// "_END" is always English.
[[nodiscard]] std::optional<SnapFlag> snapOfWord(std::string_view typed);
/// The short name in the language of the program.
[[nodiscard]] std::string wordOfSnap(SnapFlag flag);
/// Snapping to these points alone, whatever is chosen in `usual`.
[[nodiscard]] core::snap::SnapSettings onlySnap(SnapFlag flag, core::snap::SnapSettings usual);

} // namespace microcad::tools
