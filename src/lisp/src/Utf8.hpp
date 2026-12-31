#pragma once

#include <string>
#include <string_view>

namespace pongocad::lisp {

inline void appendUtf8(std::string& out, char32_t c) {
    const auto put = [&](char32_t bits) { out += static_cast<char>(static_cast<unsigned char>(bits)); };
    if (c == 0 || (c >= 0xD800 && c < 0xE000) || c > 0x10FFFF) {
        return; // not a character
    }
    if (c < 0x80) {
        put(c);
    } else if (c < 0x800) {
        put(0xC0 | (c >> 6));
        put(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        put(0xE0 | (c >> 12));
        put(0x80 | ((c >> 6) & 0x3F));
        put(0x80 | (c & 0x3F));
    } else {
        put(0xF0 | (c >> 18));
        put(0x80 | ((c >> 12) & 0x3F));
        put(0x80 | ((c >> 6) & 0x3F));
        put(0x80 | (c & 0x3F));
    }
}

[[nodiscard]] inline std::string toUtf8(std::u32string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const char32_t c : text) {
        appendUtf8(out, c);
    }
    return out;
}

/// Bytes that are no UTF-8 become characters of their own number.
[[nodiscard]] inline std::u32string fromUtf8(std::string_view text) {
    std::u32string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const auto first = static_cast<unsigned char>(text[i]);
        const std::size_t more = first >= 0xF0 && first < 0xF8 ? 3 : first >= 0xE0 ? 2 : first >= 0xC0 ? 1 : 0;
        char32_t c = more == 3 ? first & 0x07U : more == 2 ? first & 0x0FU : more == 1 ? first & 0x1FU : first;
        bool good = first < 0xF8 && i + more < text.size();
        for (std::size_t k = 1; good && k <= more; ++k) {
            const auto next = static_cast<unsigned char>(text[i + k]);
            good = (next & 0xC0U) == 0x80U;
            c = (c << 6) | (next & 0x3FU);
        }
        out += good ? c : static_cast<char32_t>(first);
        i += good ? more + 1 : 1;
    }
    return out;
}

/// Capitals of the languages with Latin, Greek and Cyrillic letters.
[[nodiscard]] inline char32_t toUpper(char32_t c) noexcept {
    if ((c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7) || (c >= 0x3B1 && c <= 0x3C9 && c != 0x3C2) || (c >= 0x430 && c <= 0x44F)) {
        return c - 0x20;
    }
    if (c >= 0x450 && c <= 0x45F) {
        return c - 0x50;
    }
    const bool evenIsSmall = (c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E);
    const bool oddIsSmall = (c >= 0x100 && c <= 0x137 && c != 0x131) || (c >= 0x14A && c <= 0x177);
    return (evenIsSmall && c % 2 == 0) || (oddIsSmall && c % 2 == 1) ? c - 1 : c;
}

[[nodiscard]] inline char32_t toLower(char32_t c) noexcept {
    if ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7) || (c >= 0x391 && c <= 0x3A9) || (c >= 0x410 && c <= 0x42F)) {
        return c + 0x20;
    }
    if (c >= 0x400 && c <= 0x40F) {
        return c + 0x50;
    }
    return c < 0x17F && c >= 0x100 && toUpper(c + 1) == c ? c + 1 : c;
}

[[nodiscard]] inline std::string upperCase(std::string_view text) {
    auto wide = fromUtf8(text);
    for (auto& c : wide) {
        c = toUpper(c);
    }
    return toUtf8(wide);
}

} // namespace pongocad::lisp
