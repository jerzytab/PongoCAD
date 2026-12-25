#pragma once

#include <microcad/core/model/Ids.hpp>

#include <span>
#include <vector>

namespace microcad::core::model {

class Document;

/// The objects given and those that cross or touch them, in order of ids. With
/// `chain` also what touches those, and so on. Only of the current space and
/// of layers that are shown.
[[nodiscard]] std::vector<EntityId> withTouching(const Document& document, std::span<const EntityId> ids, bool chain);

} // namespace microcad::core::model
