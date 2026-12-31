#pragma once

#include <string>
#include <string_view>

namespace pongocad::io::geo {

/// With "%20" and the like in place of letters that would mean something else in an address.
[[nodiscard]] std::string encodedInAddress(std::string_view text);

} // namespace pongocad::io::geo
