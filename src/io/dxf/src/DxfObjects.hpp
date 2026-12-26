#pragma once

// Handles, dictionaries and points in the records libdxfrw knows nothing of.

#include "DxfRecords.hpp"

#include <pongocad/core/geometry/Vec2.hpp>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pongocad::io::dxf {

inline constexpr std::string_view kDictionaryLink = "{ACAD_XDICTIONARY";

inline std::uint64_t handleOf(std::string_view text) {
    std::uint64_t value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value, 16);
    return value;
}

inline std::string hex(std::uint64_t handle) {
    return std::format("{:X}", handle);
}

inline double number(std::string_view text) {
    return std::strtod(std::string{text}.c_str(), nullptr);
}

inline std::string group(int code, double value) {
    return std::format("{:3}\n{}\n", code, value);
}

inline std::string group(int code, const char* value) {
    return group(code, std::string_view{value});
}

inline std::string point(int code, const core::geometry::Vec2& p) {
    return group(code, p.x) + group(code + 10, p.y) + group(code + 20, 0.0);
}

/// A record kept after the file has been gone through.
using Kept = std::vector<std::pair<std::string, std::string>>;

inline std::string_view firstOf(const Kept& record, std::string_view code) {
    const auto it = std::ranges::find(record, code, [](const auto& g) -> std::string_view { return g.first; });
    return it != record.end() ? std::string_view{it->second} : std::string_view{};
}

/// The groups after the marker of the class `name`, up to the next one.
inline Kept partOf(const Kept& record, std::string_view name) {
    auto from = std::ranges::find_if(record, [&](const auto& g) { return g.first == "100" && g.second == name; });
    if (from != record.end()) {
        ++from;
    }
    const auto to = std::find_if(from, record.end(), [](const auto& g) { return g.first == "100"; });
    return {from, to};
}

inline std::vector<core::geometry::Vec2> pointsOf(const Kept& record, std::string_view x) {
    std::vector<core::geometry::Vec2> out;
    for (std::size_t i = 0; i + 1 < record.size(); ++i) {
        if (record[i].first == x) {
            out.emplace_back(number(record[i].second), number(record[i + 1].second));
        }
    }
    return out;
}

/// The extension dictionary of a record; 0 when it has none.
inline std::uint64_t dictionaryOf(const std::vector<Group>& record) {
    const auto begin = std::ranges::find_if(record, [](const Group& g) { return g.code == "102" && g.value == kDictionaryLink; });
    return begin != record.end() && begin + 1 != record.end() ? handleOf((begin + 1)->value) : 0;
}

/// Groups that give a record an extension dictionary.
inline std::string dictionaryLink(const std::string& dictionary) {
    return group(102, kDictionaryLink) + group(360, dictionary) + group(102, "}");
}

/// The beginning of a DICTIONARY; its entries follow.
inline std::string dictionary(const std::string& handle, std::string_view owner, bool ofObject) {
    return group(0, "DICTIONARY") + group(5, handle) + group(330, owner) + group(100, "AcDbDictionary")
        + (ofObject ? group(280, "1") : std::string{}) + group(281, "1");
}

} // namespace pongocad::io::dxf
