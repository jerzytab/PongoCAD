#pragma once

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/Document.hpp>

#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace microcad::core::commands {

/// Things a drawing knows by names.
enum class NamedKind {
    Blocks, Layers, LayerStates, Layouts, TextStyles, DimensionStyles, LeaderStyles, MultilineStyles, TableStyles, Ucs,
    Views, ScreenParts
};

/// Those of them that may be renamed. Not among them: what every drawing has
/// and what belongs to an underlay.
[[nodiscard]] std::vector<std::string> renamableNames(const model::Document& document, NamedKind kind);

enum class NameProblem {
    Unknown, ///< nothing renamable has the old name
    Invalid, ///< empty, or with characters that DXF does not allow
    Taken    ///< upper and lower case are the same
};

/// RENAME: objects, and links to layouts and views, follow. nullptr when both
/// names are the same.
[[nodiscard]] std::expected<std::unique_ptr<Command>, NameProblem> rename(
    const model::Document& document, NamedKind kind, std::string_view from, std::string to
);

} // namespace microcad::core::commands
