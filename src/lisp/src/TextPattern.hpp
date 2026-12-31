#pragma once

#include <string_view>

namespace pongocad::lisp {

/// Whether the text is like one of the patterns between commas, as (wcmatch) understands them.
[[nodiscard]] bool matches(std::u32string_view text, std::u32string_view patterns);

} // namespace pongocad::lisp
