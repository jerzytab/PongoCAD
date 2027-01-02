#pragma once

#include <pongocad/core/model/Document.hpp>

#include <span>
#include <string_view>
#include <vector>

namespace pongocad::tools {

/// What is most likely wanted of the selected objects: a few commands by their English names, those made for just such
/// objects first. All of them take the selection as it is.
[[nodiscard]] std::vector<std::string_view> suggestedCommands(const core::model::Document& document, std::span<const core::model::EntityId> selected);

} // namespace pongocad::tools
