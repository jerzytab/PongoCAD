#include "TextPattern.hpp"

#include "Utf8.hpp"

#include <pongocad/lisp/Patterns.hpp>

#include <cstddef>
#include <optional>

namespace pongocad::lisp {

namespace {

bool isDigit(char32_t c) noexcept { return c >= '0' && c <= '9'; }
bool isLetter(char32_t c) noexcept { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0xC0; }

/// After the bracket that closes the one at `at`; nothing when it stays open.
std::optional<std::size_t> endOfSet(std::u32string_view pattern, std::size_t at) {
    for (auto i = at + 1; i < pattern.size(); ++i) {
        if (pattern[i] == '`') {
            ++i;
        } else if (pattern[i] == ']') {
            return i + 1;
        }
    }
    return std::nullopt;
}

bool isInSet(char32_t c, std::u32string_view set) {
    const bool other = set.starts_with(U'~');
    if (other) {
        set.remove_prefix(1);
    }
    bool found = false;
    for (std::size_t i = 0; i < set.size() && !found; ++i) {
        if (set[i] == '`' && i + 1 < set.size()) {
            ++i;
        } else if (i + 2 < set.size() && set[i + 1] == '-') {
            found = c >= set[i] && c <= set[i + 2];
            i += 2;
            continue;
        }
        found = c == set[i];
    }
    return found != other;
}

/// How much of the pattern stands for this one character; nothing when it does not.
std::optional<std::size_t> matchOne(char32_t c, std::u32string_view pattern) {
    const auto is = [](bool good, std::size_t length) { return good ? std::optional{length} : std::nullopt; };
    switch (pattern[0]) {
        case '#': return is(isDigit(c), 1);
        case '@': return is(isLetter(c), 1);
        case '.': return is(!isDigit(c) && !isLetter(c), 1);
        case '?': return 1;
        case '`': return pattern.size() > 1 ? is(c == pattern[1], 2) : is(c == '`', 1);
        case '[':
            if (const auto end = endOfSet(pattern, 0)) {
                return is(isInSet(c, pattern.substr(1, *end - 2)), *end);
            }
            return is(c == '[', 1);
        default: return is(c == pattern[0], 1);
    }
}

bool matchesOne(std::u32string_view text, std::u32string_view pattern) {
    if (pattern.starts_with(U'~')) {
        return !matchesOne(text, pattern.substr(1));
    }
    std::size_t at = 0;
    std::size_t p = 0;
    std::optional<std::size_t> star;   // after the last one
    std::size_t fromStar = 0;          // what it takes ends here
    while (at < text.size()) {
        if (p < pattern.size() && pattern[p] == '*') {
            star = ++p;
            fromStar = at;
            continue;
        }
        const auto used = p < pattern.size() ? matchOne(text[at], pattern.substr(p)) : std::nullopt;
        if (used) {
            p += *used;
            ++at;
        } else if (star) {
            p = *star;
            at = ++fromStar;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == '*') {
        ++p;
    }
    return p == pattern.size();
}

} // namespace

bool matches(std::u32string_view text, std::u32string_view patterns) {
    std::size_t begin = 0;
    for (std::size_t i = 0; begin <= patterns.size(); ++i) {
        if (i >= patterns.size() || patterns[i] == ',') {
            if (matchesOne(text, patterns.substr(begin, i - begin))) {
                return true;
            }
            begin = i + 1;
        } else if (patterns[i] == '`') {
            ++i;
        } else if (patterns[i] == '[') {
            if (const auto end = endOfSet(patterns, i)) {
                i = *end - 1;
            }
        }
    }
    return false;
}

bool matchesPattern(std::string_view text, std::string_view patterns) {
    return matches(fromUtf8(upperCase(text)), fromUtf8(upperCase(patterns)));
}

} // namespace pongocad::lisp
