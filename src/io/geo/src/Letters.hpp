#pragma once

#include <string>
#include <string_view>

namespace pongocad::io::geo {

enum class Letters { Windows1250, Windows1252, Iso8859_2, Utf8 };

/// `name`: from a .cpg file. `mark`: the byte for the alphabet in a .dbf file.
[[nodiscard]] Letters lettersOf(std::string_view name, unsigned char mark);
[[nodiscard]] bool isUtf8(std::string_view text) noexcept;
/// Text that is UTF-8 already stays as it is, whatever the file says about itself.
[[nodiscard]] std::string toUtf8(std::string_view text, Letters letters);
void appendUtf8(std::string& out, char32_t letter);

} // namespace pongocad::io::geo
