#pragma once

#include <pongocad/core/model/Document.hpp>

#include <cstddef>
#include <vector>

namespace pongocad::core::commands {

/// Objects that only get in the way. Those on locked layers and the contents of
/// blocks are not looked at.
struct AuditFindings {
    std::vector<model::EntityId> empty{};   ///< without any size or text, or not a number
    std::vector<model::EntityId> doubles{}; ///< lie exactly on an older one that looks the same

    [[nodiscard]] std::size_t count() const noexcept { return empty.size() + doubles.size(); }
};

/// AUDIT: of the model and all layouts.
[[nodiscard]] AuditFindings findFaults(const model::Document& document);

} // namespace pongocad::core::commands
