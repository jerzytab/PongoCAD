#include "FieldNames.hpp"

#include <algorithm>
#include <format>

namespace pongocad::io::geo {

std::string freeFieldName(std::string name, const std::vector<core::model::DataField>& fields) {
    const auto taken = [&] { return std::ranges::contains(fields, name, &core::model::DataField::name); };
    for (std::size_t next = fields.size() + 1; !core::model::isValidDataName(name) || taken(); ++next) {
        name = std::format("field_{}", next);
    }
    return name;
}

std::string_view cutText(std::string_view text, std::size_t longest) noexcept {
    if (text.size() <= longest) {
        return text;
    }
    while (longest > 0 && (static_cast<unsigned char>(text[longest]) & 0xc0U) == 0x80U) {
        --longest;
    }
    return text.substr(0, longest);
}

std::string freeName(std::string_view name, std::size_t longest, const std::function<bool(const std::string&)>& isTaken) {
    std::string out{cutText(name, longest)};
    for (int next = 2; isTaken(out); ++next) {
        const auto ending = std::format("_{}", next);
        out = std::string{cutText(name, longest - ending.size())} + ending;
    }
    return out;
}

bool isSameName(std::string_view a, std::string_view b) noexcept {
    const auto small = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    return std::ranges::equal(a, b, {}, small, small);
}

} // namespace pongocad::io::geo
