#pragma once

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/References.hpp>

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace pongocad::core::commands {

/// `changed(entity)` gives an object as it is to be, or nullopt to leave it.
/// Asked about all objects, also those in blocks but not in attached drawings.
/// nullptr when nothing changes.
template <typename Changed>
std::unique_ptr<Command> changeEverywhere(const model::Document& document, const std::string& name, Changed changed) {
    auto change = std::make_unique<CompositeCommand>(name);
    bool any = false;
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto& entity : document.entities()) {
        if (auto its = changed(entity)) {
            before.push_back(entity);
            after.push_back(std::move(*its));
        }
    }
    if (!after.empty()) {
        change->add(std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(after), name));
        any = true;
    }
    auto blocks = document.blocks();
    bool inBlocks = false;
    for (auto& block : blocks) {
        if (model::isReference(*block)) {
            continue;
        }
        auto entities = block->entities;
        bool its = false;
        for (auto& entity : entities) {
            if (auto other = changed(entity)) {
                entity = std::move(*other);
                its = true;
            }
        }
        if (its) {
            block = model::makeBlock(block->name, block->base, std::move(entities), block->traits);
            inBlocks = true;
        }
    }
    if (inBlocks) {
        change->add(std::make_unique<SetBlocksCommand>(std::move(blocks)));
        any = true;
    }
    return any ? std::move(change) : nullptr;
}

} // namespace pongocad::core::commands
