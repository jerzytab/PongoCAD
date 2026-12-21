#pragma once

#include <algorithm>
#include <string_view>

namespace opencad2d::core::model {

/// Names in DXF tables do not depend on ASCII case.
[[nodiscard]] inline bool sameName(std::string_view a, std::string_view b) noexcept {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    return a.size() == b.size() && std::ranges::equal(a, b, {}, lower, lower);
}

} // namespace opencad2d::core::model
