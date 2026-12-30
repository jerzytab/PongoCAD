#pragma once

#include <pongocad/core/model/BlockParameters.hpp>
#include <pongocad/core/model/Document.hpp>

#include <algorithm>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace pongocad::core::commands {

/// Rewrites the ids of layers and line types from one drawing to another, and
/// adds the ones the other drawing lacks.
class TableMatcher {
public:
    TableMatcher(const model::Document& from, model::Document& to) : from_{from}, to_{to} {}

    void match(model::Entity& entity) {
        entity.layerId = matchedLayer(entity.layerId);
        entity.linetype = matchedLinetype(entity.linetype);
        if (entity.data) {
            auto sets = to_.dataSets();
            model::addDataSets(sets, from_.dataSets(), *entity.data);
            if (sets != to_.dataSets()) {
                to_.setDataSets(std::move(sets));
            }
        }
        if (auto* insert = std::get_if<model::Insert>(&entity.geometry); insert != nullptr && insert->block) {
            insert->block = model::withValuesOf(matchedBlock(model::definitionOf(insert->block)), *insert->block);
        } else if (auto* line = std::get_if<model::Multiline>(&entity.geometry)) {
            match(line->style);
        }
    }

    void match(model::MultilineStyle& style) {
        for (auto& element : style.elements) {
            element.linetype = matchedLinetype(element.linetype);
        }
    }

    /// Layers not shown or shown otherwise in a viewport, when the target has them.
    void matchLayersOf(model::SheetView& view) {
        std::vector<model::LayerId> frozen;
        for (const auto id : view.frozenLayers) {
            if (const auto known = namesake(id)) {
                frozen.push_back(*known);
            }
        }
        std::ranges::sort(frozen);
        view.frozenLayers = std::move(frozen);
        for (auto look : std::exchange(view.looks, {})) {
            if (const auto known = namesake(look.layer)) {
                look.layer = *known;
                if (look.linetype) {
                    look.linetype = matchedLinetype(*look.linetype);
                }
                view.setLook(look);
            }
        }
    }

private:
    [[nodiscard]] std::optional<model::LayerId> namesake(model::LayerId id) const {
        const auto* layer = from_.findLayer(id);
        const auto* same = layer != nullptr ? to_.findLayerByName(layer->name) : nullptr;
        return same != nullptr ? std::optional{same->id} : std::nullopt;
    }

    model::LayerId matchedLayer(model::LayerId id) {
        if (const auto known = layers_.find(id.value); known != layers_.end()) {
            return known->second;
        }
        auto result = model::LayerId{1};
        if (const auto* layer = from_.findLayer(id)) {
            if (const auto* same = to_.findLayerByName(layer->name)) {
                result = same->id;
            } else {
                result = to_.addLayer(layer->name, layer->color);
                auto added = *layer;
                added.id = result;
                added.linetype = matchedLinetype(layer->linetype);
                // What was just pasted should be there to see and to edit.
                added.visible = true;
                added.frozen = added.locked = false;
                to_.updateLayer(added);
            }
        }
        layers_.emplace(id.value, result);
        return result;
    }

    model::LinetypeId matchedLinetype(model::LinetypeId id) {
        const auto* linetype = from_.findLinetype(id);
        if (linetype == nullptr) {
            return {}; // "ByLayer"
        }
        if (const auto* same = to_.findLinetypeByName(linetype->name)) {
            return same->id;
        }
        return to_.defineLinetype(linetype->name, linetype->description, linetype->pattern);
    }

    model::BlockPtr matchedBlock(const model::BlockPtr& block) {
        if (auto same = to_.findBlock(block->name)) {
            return same;
        }
        if (const auto known = blocks_.find(block.get()); known != blocks_.end()) {
            return known->second;
        }
        auto entities = block->entities;
        for (auto& entity : entities) {
            match(entity);
        }
        auto result = model::makeBlock(block->name, block->base, std::move(entities), block->traits);
        blocks_.emplace(block.get(), result);
        return result;
    }

    const model::Document& from_;
    model::Document& to_;
    std::map<std::uint64_t, model::LayerId> layers_{};
    std::map<const model::BlockDefinition*, model::BlockPtr> blocks_{};
};

} // namespace pongocad::core::commands
