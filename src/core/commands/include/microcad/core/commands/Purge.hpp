#pragma once

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/Document.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace microcad::core::commands {

/// Things a drawing keeps in its tables, whether or not an object uses them.
struct TableItems {
    std::vector<std::string> blocks{};
    std::vector<model::LayerId> layers{};
    std::vector<model::LinetypeId> linetypes{};
    std::vector<std::string> textStyles{};
    std::vector<std::string> dimensionStyles{};
    std::vector<std::string> leaderStyles{};
    std::vector<std::string> multilineStyles{};
    std::vector<std::string> tableStyles{};

    [[nodiscard]] std::size_t count() const noexcept;
    [[nodiscard]] bool operator==(const TableItems&) const noexcept = default;
};

/// What can go without changing any object, all at once: also what only other
/// unused things use. Never what every drawing has, what new objects would get,
/// and layers of underlays.
[[nodiscard]] TableItems unusedItems(const model::Document& document);

/// Those of `chosen` that nothing would use once all of them are gone. Others
/// are used by objects or by something that is not chosen.
[[nodiscard]] TableItems removableItems(const model::Document& document, const TableItems& chosen);

/// PURGE: removes removableItems() in one step; nullptr when there are none.
[[nodiscard]] std::unique_ptr<Command> removeItems(const model::Document& document, const TableItems& chosen);

} // namespace microcad::core::commands
