#pragma once

// Going through an ASCII DXF record by record, for what libdxfrw leaves out.

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pongocad::io::dxf {

// Control characters, which DXF texts cannot hold, mark texts that carry
// something else through libdxfrw.
inline constexpr char kMark = '\x1e';
inline constexpr char kSeparator = '\x1f';

/// The number in a text made of kMark, `kind` and a number.
inline std::optional<std::size_t> markedIndex(std::string_view text, char kind) {
    std::size_t index = 0;
    if (text.size() < 3 || text[0] != kMark || text[1] != kind) {
        return std::nullopt;
    }
    const auto read = std::from_chars(text.data() + 2, text.data() + text.size(), index);
    return read.ec == std::errc{} ? std::optional{index} : std::nullopt;
}

/// Views into the file.
struct Group {
    std::string_view code;
    std::string_view value;
    std::string_view source; ///< both lines as they are
};

inline std::string_view trimmed(std::string_view s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    return first == std::string_view::npos ? std::string_view{} : s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}

/// Without the end of the line: spaces belong to texts.
inline std::string_view withoutEnd(std::string_view s) {
    while (s.ends_with('\n') || s.ends_with('\r')) {
        s.remove_suffix(1);
    }
    return s;
}

inline bool holdsText(std::string_view code) {
    return code == "1" || code == "2" || code == "3" || code == "302" || code == "303" || code == "1000";
}

inline std::string group(int code, std::string_view value) {
    return std::format("{:3}\n{}\n", code, value);
}

/// Calls visit(groups) for every record: a group 0 and what follows it.
template <typename Visit>
void eachRecord(const std::string& dxf, Visit visit) {
    const std::string_view all{dxf};
    std::size_t at = 0;
    const auto nextLine = [&] {
        const auto end = std::min(all.find('\n', at), all.size() - 1);
        const auto line = all.substr(at, end - at + 1);
        at = end + 1;
        return line;
    };
    std::vector<Group> record;
    while (at < all.size()) {
        const std::size_t start = at;
        const auto code = trimmed(nextLine());
        const auto value = at < all.size() ? nextLine() : std::string_view{};
        if (code == "0" && !record.empty()) {
            visit(record);
            record.clear();
        }
        record.push_back({code, holdsText(code) ? withoutEnd(value) : trimmed(value),
                          all.substr(start, at - start)});
    }
    if (!record.empty()) {
        visit(record);
    }
}

inline bool isRecord(const std::vector<Group>& record, std::string_view type) {
    return record.front().code == "0" && record.front().value == type;
}

/// The value of the first group `code`; empty if there is none.
inline std::string_view first(std::span<const Group> record, std::string_view code) {
    const auto it = std::ranges::find(record, code, &Group::code);
    return it != record.end() ? it->value : std::string_view{};
}

inline std::uint64_t handleIn(const std::vector<Group>& record) {
    const auto text = trimmed(first(record, "5"));
    std::uint64_t handle = 0;
    std::from_chars(text.data(), text.data() + text.size(), handle, 16);
    return handle;
}

} // namespace pongocad::io::dxf
