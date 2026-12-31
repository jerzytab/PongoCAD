#pragma once

#include <pongocad/io/geo/FeatureSet.hpp>

namespace pongocad::io::geo {

/// What the values of a field have in common, for files that do not tell the kinds of fields.
struct SeenValues {
    bool number{true};
    bool flag{true};
    bool date{true};
    bool any{false};
};

/// Whether a text is a number that loses nothing when it is kept as one; "007" is not.
[[nodiscard]] bool isPlainNumber(std::string_view text) noexcept;
/// "2026-12-31".
[[nodiscard]] bool isPlainDate(const std::string& text);

/// Gives fields their kinds and names that can be used, and brings values to the way they are kept.
void finishFields(FeatureSet& set, const std::vector<SeenValues>& seen);

} // namespace pongocad::io::geo
