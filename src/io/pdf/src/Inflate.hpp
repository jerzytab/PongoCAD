#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace pongocad::io::pdf {

/// Unpacks data packed by zlib. Of damaged data, or data longer than `most`
/// when unpacked, gives the beginning.
[[nodiscard]] std::string inflated(std::string_view packed, std::size_t most);

} // namespace pongocad::io::pdf
