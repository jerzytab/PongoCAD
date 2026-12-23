#include <microcad/core/commands/LayerCommands.hpp>

#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/core/model/References.hpp>

#include <algorithm>
#include <functional>
#include <utility>
#include <variant>

namespace microcad::core::commands {

namespace {

constexpr model::LayerId kLayerZero{1};

/// The table of blocks with `edit` applied to the contents of each; it returns
/// true when it changed something. nullptr when no block changed.
std::unique_ptr<Command> editBlocks(
    const model::Document& document, const std::function<bool(std::vector<model::Entity>&)>& edit, const char* description
) {
    auto blocks = document.blocks();
    bool changed = false;
    for (auto& block : blocks) {
        if (model::isReference(*block)) {
            continue;
        }
        auto contents = block->entities;
        if (edit(contents)) {
            block = model::makeBlock(block->name, block->base, std::move(contents), block->traits);
            changed = true;
        }
    }
    return changed ? std::make_unique<SetBlocksCommand>(std::move(blocks), description) : nullptr;
}

std::unique_ptr<Command> withoutLayers(
    const model::Document& document, const std::vector<model::LayerId>& gone, model::LayerId active, const char* description
) {
    auto layers = document.layers();
    std::erase_if(layers, [&](const model::Layer& layer) { return std::ranges::contains(gone, layer.id); });
    return std::make_unique<SetLayersCommand>(document.layers(), document.activeLayerId(), std::move(layers), active, description);
}

} // namespace

model::LayerId freeLayerId(const model::Document& document) {
    std::uint64_t last = 0;
    for (const auto& layer : document.layers()) {
        last = std::max(last, layer.id.value);
    }
    for (const auto& entity : document.entities()) {
        if (const auto* view = std::get_if<model::SheetView>(&entity.geometry)) {
            for (const auto id : view->frozenLayers) {
                last = std::max(last, id.value);
            }
            for (const auto& look : view->looks) {
                last = std::max(last, look.layer.value);
            }
        }
    }
    for (const auto& state : document.layerStates()) {
        for (const auto& layer : state.layers) {
            last = std::max(last, layer.id.value);
        }
    }
    return model::LayerId{last + 1};
}

std::unique_ptr<Command> mergeLayers(
    const model::Document& document, std::vector<model::LayerId> from, model::LayerId into
) {
    std::erase_if(from, [&](auto id) {
        return id == kLayerZero || id == into || document.findLayer(id) == nullptr || model::isReferenceLayer(document, id);
    });
    if (from.empty() || document.findLayer(into) == nullptr || model::isReferenceLayer(document, into)) {
        return nullptr;
    }
    constexpr const char* kName = "LAYMRG";
    const auto isMoved = [&](const model::Entity& entity) { return std::ranges::contains(from, entity.layerId); };
    auto change = std::make_unique<CompositeCommand>(kName);
    auto blocks = editBlocks(document, [&](std::vector<model::Entity>& contents) {
        bool changed = false;
        for (auto& entity : contents) {
            if (isMoved(entity)) {
                entity.layerId = into;
                changed = true;
            }
        }
        return changed;
    }, kName);
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto& entity : document.entities()) {
        if (isMoved(entity)) {
            before.push_back(entity);
            after.push_back(entity);
            after.back().layerId = into;
        }
    }
    if (!after.empty()) {
        change->add(std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(after), kName));
    }
    if (blocks) { // after the objects: inserts among them then get the new definitions
        change->add(std::move(blocks));
    }
    const auto active = document.activeLayerId();
    change->add(withoutLayers(document, from, std::ranges::contains(from, active) ? into : active, kName));
    return change;
}

std::unique_ptr<Command> deleteLayers(const model::Document& document, std::vector<model::LayerId> layers) {
    std::erase_if(layers, [&](auto id) {
        return id == kLayerZero || id == document.activeLayerId() || document.findLayer(id) == nullptr
            || model::isReferenceLayer(document, id);
    });
    if (layers.empty()) {
        return nullptr;
    }
    constexpr const char* kName = "LAYDEL";
    const auto isGone = [&](const model::Entity& entity) { return std::ranges::contains(layers, entity.layerId); };
    auto change = std::make_unique<CompositeCommand>(kName);
    std::vector<model::EntityId> ids;
    for (const auto& entity : document.entities()) {
        if (isGone(entity)) {
            ids.push_back(entity.id);
        }
    }
    if (!ids.empty()) {
        change->add(std::make_unique<RemoveEntitiesCommand>(std::move(ids)));
    }
    if (auto blocks = editBlocks(document, [&](std::vector<model::Entity>& contents) {
            return std::erase_if(contents, isGone) > 0;
        }, kName)) {
        change->add(std::move(blocks));
    }
    change->add(withoutLayers(document, layers, document.activeLayerId(), kName));
    return change;
}

} // namespace microcad::core::commands
