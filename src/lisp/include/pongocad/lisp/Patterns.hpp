#pragma once

#include <string_view>

namespace pongocad::lisp {

/// As (wcmatch), whatever the case of the letters.
[[nodiscard]] bool matchesPattern(std::string_view text, std::string_view patterns);

} // namespace pongocad::lisp
