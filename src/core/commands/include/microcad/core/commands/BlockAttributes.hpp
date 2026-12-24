#pragma once

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Text.hpp>
#include <microcad/core/model/Document.hpp>

#include <cstddef>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace microcad::core::commands {

/// An attribute of a block, as the manager (BATTMAN) shows it.
struct AttributeRow {
    model::EntityId text{}; ///< its text among the objects of the block
    std::string tag;
    geometry::AttributeDefinition definition{};
};
/// In the order in which INSERT asks for them; those of all looks.
[[nodiscard]] std::vector<AttributeRow> attributeRows(const model::BlockDefinition& block);

/// Gives the block these attributes in this order; those not among them are
/// removed. Inserts keep their values, also under a new tag. The error is a
/// message for the user.
[[nodiscard]] std::expected<std::unique_ptr<Command>, std::string> changeAttributes(
    model::Document& document, const std::string& block, const std::vector<AttributeRow>& rows
);

/// Which values ATTEDIT changes, and how.
struct AttributeReplacement {
    std::string block; ///< empty: any
    std::string tag;   ///< empty: any
    std::string find;  ///< a part of the value; empty: the whole of it, whatever it is
    std::string with;
    std::optional<std::vector<model::EntityId>> among{}; ///< none: the whole drawing
};
struct ReplacedAttributes {
    std::size_t values{0};
    std::unique_ptr<Command> change; ///< nullptr when there are none
};
/// Inserts on locked layers are left alone.
[[nodiscard]] ReplacedAttributes replaceAttributes(const model::Document& document, const AttributeReplacement& what);

} // namespace microcad::core::commands
