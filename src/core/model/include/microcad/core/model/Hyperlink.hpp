#pragma once

#include <string>

namespace microcad::core::model {

/// What an object opens. It is only kept here: whoever opens it must not trust it.
struct Hyperlink {
    std::string address;     ///< of a page or a file, also relative to the drawing; empty: this drawing
    std::string place;       ///< a named view or a layout of the drawing it opens
    std::string description; ///< shown with the address

    [[nodiscard]] bool isSet() const noexcept { return !address.empty() || !place.empty(); }
    [[nodiscard]] bool operator==(const Hyperlink&) const = default;
};

} // namespace microcad::core::model
