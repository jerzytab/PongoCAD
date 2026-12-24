#include <microcad/core/commands/Paste.hpp>

#include <microcad/core/model/BlockTies.hpp>
#include <microcad/core/model/Fields.hpp>
#include <microcad/core/model/Associations.hpp>

#include <algorithm>
#include <map>
#include <utility>

namespace microcad::core::commands {

namespace {

/// Rewrites the ids of layers and line types from one drawing to another, and
/// adds the ones the other drawing lacks.
class TableMatcher {
public:
    TableMatcher(const model::Document& from, model::Document& to) : from_{from}, to_{to} {}

    void match(model::Entity& entity) {
        entity.layerId = matchedLayer(entity.layerId);
        entity.linetype = matchedLinetype(entity.linetype);
        if (auto* insert = std::get_if<model::Insert>(&entity.geometry); insert != nullptr && insert->block) {
            insert->block = model::withValuesOf(matchedBlock(model::definitionOf(insert->block)), *insert->block);
        }
    }

private:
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

model::EntityId addMatched(TableMatcher& tables, model::Document& to, model::Entity entity) {
    tables.match(entity);
    auto links = std::move(entity.links);
    const bool ordered = entity.ordered;
    const auto id = to.addEntity(
        std::move(entity.geometry), entity.layerId, entity.color, entity.linetype, entity.lineweight, entity.linetypeScale
    );
    to.setLinks(id, std::move(links)); // until relinkCopies()
    if (ordered) {
        to.setDrawPlaces(std::vector{model::DrawPlace{id, id.value, true}});
    }
    return id;
}

/// Fields of the copies tell about the copies. What was left behind cannot be
/// told about from here: such a field becomes letters.
void redirectFields(model::Document& document, const std::map<model::EntityId, model::EntityId>& copies) {
    for (const auto& [from, to] : copies) {
        const auto* entity = document.findEntity(to);
        if (entity == nullptr || !model::hasFields(entity->geometry)) {
            continue;
        }
        auto text = *entity;
        model::redirectFields(text.geometry, [&](model::EntityId id) {
            const auto known = copies.find(id);
            return known != copies.end() ? std::optional{known->second} : std::nullopt;
        });
        document.updateEntity(text);
    }
}

/// No layers but "0": the default ones of a new drawing would win over those
/// that come with the objects.
model::Document emptyDrawing() {
    model::Document document;
    document.setLayers({document.layers().front()}, document.layers().front().id);
    return document;
}

} // namespace

model::Document copyOfObjects(const model::Document& source, std::span<const model::EntityId> ids) {
    auto result = emptyDrawing();
    result.setUnits(source.units());
    result.setTextStyles(source.textStyles());
    result.setDimensionStyles(source.dimensionStyles());
    result.setTableStyles(source.tableStyles());
    std::vector<model::EntityId> copies;
    model::CopyMap copyOf;
    TableMatcher tables{source, result};
    for (const auto id : model::inDrawOrder(source, ids)) {
        const auto* entity = source.findEntity(id);
        if (entity != nullptr && !std::holds_alternative<model::SheetView>(entity->geometry)) {
            copies.push_back(addMatched(tables, result, *entity));
            copyOf.emplace(id, copies.back());
        }
    }
    model::relinkCopies(result, copies);
    redirectFields(result, copyOf);
    model::BlockBehavior ties;
    model::tieCopies(ties, source.ties(), model::lookupIn(source), {&copyOf, 1}, model::lookupIn(result), false);
    result.setTies(std::move(ties));
    return result;
}

geometry::BoundingBox objectBounds(const model::Document& objects) {
    geometry::BoundingBox box;
    for (const auto& entity : objects.entities()) {
        if (entity.space == model::SpaceId::model()) {
            box.expandToInclude(entity.boundingBox());
        }
    }
    if (!box.isValid()) {
        // Nothing but construction lines.
        for (const auto& entity : objects.entities()) {
            if (entity.space == model::SpaceId::model()) {
                box.expandToInclude(model::computeGripPoints(entity.geometry).front());
            }
        }
    }
    return box;
}

model::Document asOneBlock(const model::Document& objects, const geometry::Vec2& base, std::string name) {
    auto result = objects;
    model::BlockTraits traits;
    traits.behavior = objects.ties();
    auto block = model::makeBlock(std::move(name), base, model::copiesInDrawOrder(objects), std::move(traits));
    result.clearEntities();
    result.addEntity(model::Insert{std::move(block), base, 1.0, 1.0, {}}, model::LayerId{1});
    return result;
}

model::Document scaledObjects(const model::Document& objects, double factor) {
    auto result = objects;
    std::vector<model::Entity> scaled{objects.entities().begin(), objects.entities().end()};
    for (auto& entity : scaled) {
        entity.geometry = model::scaleGeometry(entity.geometry, {}, factor);
    }
    result.clearEntities();
    result.restoreEntities(scaled);
    model::CopyMap copyOf;
    for (const auto& entity : scaled) {
        copyOf.emplace(entity.id, entity.id);
    }
    model::BlockBehavior ties;
    model::tieCopies(ties, objects.ties(), model::lookupIn(objects), {&copyOf, 1}, model::lookupIn(result), false);
    result.setTies(std::move(ties));
    return result;
}

PasteCommand::PasteCommand(
    std::shared_ptr<const model::Document> objects, const geometry::Vec2& offset, std::string cmdDescription
)
    : objects_{std::move(objects)}, offset_{offset}, description_{std::move(cmdDescription)} {}

std::string_view PasteCommand::description() const noexcept {
    return description_;
}

void PasteCommand::execute(model::Document& document) {
    if (!added_.empty()) { // redo: the same ids as before
        document.setLayers(layersAfter_, document.activeLayerId());
        document.restoreEntities(added_);
        document.setTies(tiesAfter_);
        return;
    }
    layersBefore_ = document.layers();
    textStylesBefore_ = document.textStyles();
    dimensionStylesBefore_ = document.dimensionStyles();
    tableStylesBefore_ = document.tableStyles();
    blocksBefore_ = document.blocks();
    tiesBefore_ = document.ties();

    TableMatcher tables{*objects_, document};
    model::CopyMap copyOf;
    for (const auto* object : model::entitiesInDrawOrder(*objects_)) {
        const auto& entity = *object;
        if (entity.space != model::SpaceId::model() || std::holds_alternative<model::SheetView>(entity.geometry)) {
            continue;
        }
        auto moved = entity;
        moved.geometry = model::translateGeometry(entity.geometry, offset_);
        const auto id = addMatched(tables, document, std::move(moved));
        copyOf.emplace(entity.id, id);
        if (const auto* added = document.findEntity(id)) {
            added_.push_back(*added);
        }
    }
    std::vector<model::EntityId> ids;
    for (const auto& entity : added_) {
        ids.push_back(entity.id);
    }
    model::relinkCopies(document, ids);
    redirectFields(document, copyOf);
    for (auto& entity : added_) {
        entity = *document.findEntity(entity.id);
    }
    layersAfter_ = document.layers();
    tiesAfter_ = tiesBefore_;
    model::tieCopies(tiesAfter_, objects_->ties(), model::lookupIn(*objects_), {&copyOf, 1}, model::lookupIn(document), false);
    document.setTies(tiesAfter_);
}

void PasteCommand::undo(model::Document& document) {
    std::vector<model::EntityId> ids;
    ids.reserve(added_.size());
    for (const auto& entity : added_) {
        ids.push_back(entity.id);
    }
    document.removeEntities(ids);
    document.setTies(tiesBefore_);
    if (document.blocks().size() != blocksBefore_.size()) {
        document.setBlocks(blocksBefore_);
    }
    if (document.tableStyles() != tableStylesBefore_) {
        document.setTableStyles(tableStylesBefore_);
    }
    if (document.dimensionStyles() != dimensionStylesBefore_) {
        document.setDimensionStyles(dimensionStylesBefore_);
    }
    if (document.textStyles() != textStylesBefore_) {
        document.setTextStyles(textStylesBefore_);
    }
    if (document.layers().size() != layersBefore_.size()) {
        document.setLayers(layersBefore_, document.activeLayerId());
    }
}

} // namespace microcad::core::commands
