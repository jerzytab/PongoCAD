#include <pongocad/core/commands/Hyperlinks.hpp>

#include <pongocad/core/model/Hyperlink.hpp>

#include "ChangeEverywhere.hpp"

#include <utility>

namespace pongocad::core::commands {

std::unique_ptr<Command> changeAddresses(
    const model::Document& document, const std::function<std::optional<std::string>(const std::string&)>& edit
) {
    return changeEverywhere(document, "HYPERLINK", [&](const model::Entity& entity) -> std::optional<model::Entity> {
        if (!entity.hyperlink || entity.hyperlink->address.empty()) {
            return std::nullopt;
        }
        auto address = edit(entity.hyperlink->address);
        if (!address || *address == entity.hyperlink->address) {
            return std::nullopt;
        }
        auto link = *entity.hyperlink;
        link.address = std::move(*address);
        auto after = entity;
        after.hyperlink = std::make_shared<const model::Hyperlink>(std::move(link));
        return after;
    });
}

} // namespace pongocad::core::commands
