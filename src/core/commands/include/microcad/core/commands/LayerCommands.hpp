#pragma once

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/Document.hpp>

#include <memory>
#include <vector>

namespace microcad::core::commands {

/// A number for a new layer that nothing in the drawing remembers, not even
/// a sheet view in which a deleted layer was frozen or a saved state.
[[nodiscard]] model::LayerId freeLayerId(const model::Document& document);

/// Moves everything on the layers `from`, also inside blocks, to `into` and
/// removes them. If the current layer is among them, `into` becomes current.
/// Layer 0 always stays, and so does `into`. nullptr when nothing is left to do.
[[nodiscard]] std::unique_ptr<Command> mergeLayers(
    const model::Document& document, std::vector<model::LayerId> from, model::LayerId into
);

/// Removes the layers with everything on them, also inside blocks. Layer 0
/// and the current layer always stay. nullptr when nothing is left to do.
[[nodiscard]] std::unique_ptr<Command> deleteLayers(const model::Document& document, std::vector<model::LayerId> layers);

} // namespace microcad::core::commands
