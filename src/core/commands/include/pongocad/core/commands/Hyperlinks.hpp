#pragma once

#include <pongocad/core/commands/Command.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace pongocad::core::commands {

/// Gives hyperlinks other addresses, also those in blocks. `edit` gets every
/// address that is not empty, and gives nullopt to leave it. nullptr when
/// nothing changes.
[[nodiscard]] std::unique_ptr<Command> changeAddresses(
    const model::Document& document, const std::function<std::optional<std::string>(const std::string&)>& edit
);

} // namespace pongocad::core::commands
