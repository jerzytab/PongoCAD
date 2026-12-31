#pragma once

#include <pongocad/io/geo/FeatureSet.hpp>

#include <functional>

namespace pongocad::io::geo {

/// `name`, or another one when a field cannot be called so.
[[nodiscard]] std::string freeFieldName(std::string name, const std::vector<core::model::DataField>& fields);

/// `name`, or "name_2" and so on when it is taken; at most `longest` bytes, and never a part of a letter.
[[nodiscard]] std::string freeName(std::string_view name, std::size_t longest, const std::function<bool(const std::string&)>& isTaken);

/// The same, whatever the size of the letters of the English alphabet. So databases and Windows compare names.
[[nodiscard]] bool isSameName(std::string_view a, std::string_view b) noexcept;

/// At most `longest` bytes, without a part of a letter at the end.
[[nodiscard]] std::string_view cutText(std::string_view text, std::size_t longest) noexcept;

} // namespace pongocad::io::geo
