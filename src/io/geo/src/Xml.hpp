#pragma once

#include "Letters.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace pongocad::io::geo {

// Not turned into a tree, which would take many times the size of the file: elements are parts of its text, looked into
// when they are needed. Entities that a file defines are not expanded, and nothing outside it is opened.

struct XmlElement {
    std::string_view name{}; ///< without the prefix
    std::string_view attributes{};
    std::string_view inside{};
};

/// Cuts off the first element with all before it; nullopt when there is none, or it has no end.
[[nodiscard]] std::optional<XmlElement> takeElement(std::string_view& rest) noexcept;
/// The next beginning of an element at any depth. `rest` goes on after its tag; `inside` is empty.
[[nodiscard]] std::optional<XmlElement> takeTag(std::string_view& rest) noexcept;

/// As it is written; the name is without a prefix. Empty when it is not there.
[[nodiscard]] std::string_view attribute(const XmlElement& element, std::string_view name) noexcept;

/// Text without spaces around it, in UTF-8, with `&amp;` and the like resolved.
[[nodiscard]] std::string xmlText(std::string_view written, Letters letters);
/// What the beginning of the file says.
[[nodiscard]] Letters lettersOfXml(std::string_view file);

/// Calls visit(element) for each child; stops when it gives false.
template <typename Visit>
void eachChild(std::string_view inside, Visit visit) {
    while (const auto child = takeElement(inside)) {
        if (!visit(*child)) {
            return;
        }
    }
}

} // namespace pongocad::io::geo
