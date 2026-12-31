#include <pongocad/core/commands/Command.hpp>

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/model/Fields.hpp>
#include <pongocad/core/model/Groups.hpp>
#include <pongocad/core/model/Associations.hpp>
#include <pongocad/core/model/BlockTies.hpp>

#include <algorithm>
#include <array>
#include <map>
#include <utility>

namespace pongocad::core::commands {

namespace {

std::vector<model::EntityId> idsOf(const std::vector<model::Entity>& entities) {
    std::vector<model::EntityId> ids;
    ids.reserve(entities.size());
    for (const auto& entity : entities) {
        ids.push_back(entity.id);
    }
    return ids;
}

model::StyleRenames reversed(const model::StyleRenames& renames) {
    model::StyleRenames back;
    for (const auto& [from, to] : renames) {
        back.emplace_back(to, from);
    }
    return back;
}

/// What has been copied together: the second copies of all objects make the
/// second map, and so on.
struct Copies {
    std::vector<model::CopyMap> maps{};
    std::vector<std::size_t> turn{}; ///< the map of each new object

    Copies(const std::vector<AddEntitiesCommand::NewEntitySpec>& specs, const std::vector<model::EntityId>& ids) : turn(specs.size()) {
        std::map<model::EntityId, std::size_t> counts;
        for (std::size_t i = 0; i < specs.size(); ++i) {
            if (specs[i].source && !specs[i].keeps) {
                turn[i] = counts[*specs[i].source]++;
                maps.resize(std::max(maps.size(), turn[i] + 1));
                maps[turn[i]].emplace(*specs[i].source, ids[i]);
            }
        }
    }
};

/// A text copied together with the object it tells about tells about the copy.
void redirectCopiedFields(
    model::Document& document, const std::vector<AddEntitiesCommand::NewEntitySpec>& specs, const std::vector<model::EntityId>& ids
) {
    if (std::ranges::none_of(specs, model::hasFields, &AddEntitiesCommand::NewEntitySpec::geometry)) {
        return;
    }
    const Copies copies{specs, ids};
    for (std::size_t i = 0; i < specs.size(); ++i) {
        if (!specs[i].source || specs[i].keeps || !model::hasFields(specs[i].geometry)) {
            continue;
        }
        auto text = *document.findEntity(ids[i]);
        model::redirectFields(text.geometry, [&](model::EntityId id) -> std::optional<model::EntityId> {
            const auto& its = copies.maps[copies.turn[i]];
            const auto known = its.find(id);
            return known != its.end() ? known->second : id;
        });
        document.updateEntity(text);
    }
}

/// What a replaced object was divided into stays in its group.
void groupPieces(
    model::Document& document, const std::vector<AddEntitiesCommand::NewEntitySpec>& specs, const std::vector<model::EntityId>& ids,
    const std::vector<model::Entity>& replaced
) {
    for (std::size_t i = 0; i < specs.size(); ++i) {
        const auto old = std::ranges::find_if(replaced, [&](const auto& e) { return specs[i].source == e.id; });
        if (!specs[i].keeps && old != replaced.end() && old->group) {
            auto piece = *document.findEntity(ids[i]);
            piece.group = old->group;
            document.updateEntity(piece);
        }
    }
}

void swapTies(model::Document& document, std::optional<model::BlockBehavior>& other) {
    if (other) {
        auto now = document.ties();
        document.setTies(std::exchange(*other, std::move(now)));
    }
}

/// Objects with `keeps` take the id of one of `replaced`.
std::vector<model::Entity> addAll(
    model::Document& document,
    const std::vector<AddEntitiesCommand::NewEntitySpec>& specs,
    const std::vector<model::Entity>& replaced = {}
) {
    std::vector<model::EntityId> ids;
    ids.reserve(specs.size());
    bool copiesFollow = false;
    for (const auto& spec : specs) {
        const auto old = std::ranges::find_if(replaced, [&](const auto& e) { return spec.keeps == e.id; });
        if (old != replaced.end() && document.findEntity(old->id) == nullptr) {
            auto entity = *old;
            entity.geometry = spec.geometry;
            document.restoreEntity(entity);
            ids.push_back(entity.id);
            continue;
        }
        const auto id = document.addEntity(
            spec.geometry, spec.layerId, spec.color, spec.linetype, spec.lineweight, spec.linetypeScale
        );
        if (spec.hiddenIn && (!replaced.empty() || document.shownLook() == 0)) {
            auto own = *document.findEntity(id);
            own.hiddenIn = *spec.hiddenIn;
            document.updateEntity(own);
        }
        if (spec.hyperlink || spec.data) {
            auto own = *document.findEntity(id);
            own.hyperlink = spec.hyperlink;
            own.data = spec.data;
            document.updateEntity(own);
        }
        if (spec.ordered) {
            document.setDrawPlaces(std::vector{model::DrawPlace{id, id.value, true}});
        }
        if (spec.links) {
            document.setLinks(id, spec.links);
            copiesFollow = true;
        }
        ids.push_back(id);
    }
    if (copiesFollow) {
        model::relinkCopies(document, ids);
    }
    redirectCopiedFields(document, specs, ids);
    if (std::ranges::any_of(replaced, [](const auto& e) { return e.group != nullptr; })) {
        groupPieces(document, specs, ids, replaced);
    } else if (replaced.empty()) {
        const Copies copies{specs, ids};
        model::groupCopies(document, document, copies.maps);
    }
    std::vector<model::Entity> added;
    added.reserve(ids.size());
    for (const auto id : ids) {
        added.push_back(*document.findEntity(id));
    }
    return added;
}

} // namespace

AddEntityCommand::AddEntityCommand(
    model::EntityGeometry geometry,
    std::string cmdDescription,
    std::optional<model::SpaceId> space
)
    : initialGeometry_{std::move(geometry)}
    , description_{std::move(cmdDescription)}
    , space_{space} {}

std::string_view AddEntityCommand::description() const noexcept {
    return description_;
}

void AddEntityCommand::execute(model::Document& document) {
    if (savedEntity_.has_value()) {
        document.restoreEntity(*savedEntity_);
    } else {
        const auto current = document.currentSpace();
        document.setCurrentSpace(space_.value_or(current));
        const auto id = document.addEntity(initialGeometry_);
        document.setCurrentSpace(current);
        if (const auto* added = document.findEntity(id); added != nullptr && model::isLinkedWhenDrawn(added->geometry)) {
            document.setLinks(id, model::linksOf(document, *added));
        }
        if (const auto* entity = document.findEntity(id)) {
            savedEntity_ = *entity;
        }
    }
}

void AddEntityCommand::undo(model::Document& document) {
    if (savedEntity_.has_value()) {
        document.removeEntity(savedEntity_->id);
    }
}

RemoveEntitiesCommand::RemoveEntitiesCommand(
    std::vector<model::EntityId> entityIds,
    std::string cmdDescription
)
    : targetIds_{std::move(entityIds)}
    , description_{std::move(cmdDescription)} {}

std::string_view RemoveEntitiesCommand::description() const noexcept {
    return description_;
}

void RemoveEntitiesCommand::execute(model::Document& document) {
    removedEntities_ = document.removeEntities(targetIds_);
}

void RemoveEntitiesCommand::undo(model::Document& document) {
    document.restoreEntities(removedEntities_);
}

AddEntitiesCommand::AddEntitiesCommand(
    std::vector<NewEntitySpec> specs,
    std::string cmdDescription
)
    : specs_{std::move(specs)}
    , description_{std::move(cmdDescription)} {}

std::string_view AddEntitiesCommand::description() const noexcept {
    return description_;
}

void AddEntitiesCommand::execute(model::Document& document) {
    if (!savedEntities_.empty()) {
        document.restoreEntities(savedEntities_);
    } else {
        savedEntities_ = addAll(document, specs_);
        if (document.ties().ties()) {
            auto ties = document.ties();
            const auto find = model::lookupIn(document);
            model::tieCopies(ties, document.ties(), find, Copies{specs_, idsOf(savedEntities_)}.maps, find, true);
            if (ties != document.ties()) {
                otherTies_ = std::move(ties);
            }
        }
    }
    swapTies(document, otherTies_);
}

void AddEntitiesCommand::undo(model::Document& document) {
    swapTies(document, otherTies_);
    document.removeEntities(idsOf(savedEntities_));
}

ModifyEntitiesCommand::ModifyEntitiesCommand(
    std::vector<model::Entity> beforeEntities,
    std::vector<model::Entity> afterEntities,
    std::string cmdDescription
)
    : beforeEntities_{std::move(beforeEntities)}
    , afterEntities_{std::move(afterEntities)}
    , description_{std::move(cmdDescription)} {}

std::string_view ModifyEntitiesCommand::description() const noexcept {
    return description_;
}

void ModifyEntitiesCommand::execute(model::Document& document) {
    for (const auto& updated : afterEntities_) {
        document.updateEntity(updated);
    }
}

void ModifyEntitiesCommand::undo(model::Document& document) {
    for (const auto& original : beforeEntities_) {
        document.updateEntity(original);
    }
}

FollowCommand::FollowCommand(const model::Document& document, std::vector<model::Entity> after) : after_{std::move(after)} {
    for (const auto& entity : after_) {
        before_.push_back(*document.findEntity(entity.id));
    }
}

std::string_view FollowCommand::description() const noexcept {
    return "Modify objects";
}

void FollowCommand::execute(model::Document& document) {
    auto blocks = document.blocks();
    bool changed = false;
    for (const auto& entity : after_) {
        const auto* insert = std::get_if<model::Insert>(&entity.geometry);
        if (insert == nullptr || !entity.links) {
            continue; // the blocks of the others are as they were
        }
        const auto known = std::ranges::find(blocks, insert->block->name, [](const auto& block) { return block->name; });
        if (known == blocks.end()) {
            blocks.push_back(insert->block);
        } else {
            *known = insert->block;
        }
        changed = true;
    }
    if (changed) {
        blocksBefore_ = document.blocks();
        document.setBlocks(std::move(blocks));
    }
    for (const auto& entity : after_) {
        document.updateEntity(entity);
    }
}

void FollowCommand::undo(model::Document& document) {
    for (const auto& entity : before_) {
        document.updateEntity(entity);
    }
    if (!blocksBefore_.empty()) { // last: a block that is still in use would come back
        document.setBlocks(blocksBefore_);
    }
}

ReplaceEntitiesCommand::ReplaceEntitiesCommand(
    std::vector<model::EntityId> toRemoveIds,
    std::vector<AddEntitiesCommand::NewEntitySpec> toAddSpecs,
    std::string cmdDescription
)
    : toRemoveIds_{std::move(toRemoveIds)}
    , toAddSpecs_{std::move(toAddSpecs)}
    , description_{std::move(cmdDescription)} {}

std::string_view ReplaceEntitiesCommand::description() const noexcept {
    return description_;
}

void ReplaceEntitiesCommand::execute(model::Document& document) {
    removedEntities_ = document.removeEntities(toRemoveIds_);
    if (!addedEntities_.empty()) {
        document.restoreEntities(addedEntities_);
    } else {
        addedEntities_ = addAll(document, toAddSpecs_, removedEntities_);
    }
}

std::vector<model::Reshaped> ReplaceEntitiesCommand::reshaped() const {
    std::vector<model::Reshaped> out;
    for (std::size_t i = 0; i < toAddSpecs_.size() && i < addedEntities_.size(); ++i) {
        if (const auto& kept = toAddSpecs_[i].keeps) {
            out.push_back({*kept});
            for (std::size_t j = 0; j < toAddSpecs_.size(); ++j) {
                if (!toAddSpecs_[j].keeps && toAddSpecs_[j].source == kept) {
                    out.back().pieces.push_back(addedEntities_[j].id);
                }
            }
        }
    }
    return out;
}

void ReplaceEntitiesCommand::undo(model::Document& document) {
    document.removeEntities(idsOf(addedEntities_));
    document.restoreEntities(removedEntities_);
}

SetLayersCommand::SetLayersCommand(
    std::vector<model::Layer> beforeLayers,
    model::LayerId beforeActive,
    std::vector<model::Layer> afterLayers,
    model::LayerId afterActive,
    std::string cmdDescription
)
    : beforeLayers_{std::move(beforeLayers)}
    , beforeActive_{beforeActive}
    , afterLayers_{std::move(afterLayers)}
    , afterActive_{afterActive}
    , description_{std::move(cmdDescription)} {}

std::string_view SetLayersCommand::description() const noexcept {
    return description_;
}

void SetLayersCommand::execute(model::Document& document) {
    document.setLayers(afterLayers_, afterActive_);
}

void SetLayersCommand::undo(model::Document& document) {
    document.setLayers(beforeLayers_, beforeActive_);
}

SetActiveLayerCommand::SetActiveLayerCommand(model::LayerId layerId, std::string cmdDescription)
    : newLayer_{layerId}
    , description_{std::move(cmdDescription)} {}

std::string_view SetActiveLayerCommand::description() const noexcept {
    return description_;
}

void SetActiveLayerCommand::execute(model::Document& document) {
    previousLayer_ = document.activeLayerId();
    document.setActiveLayerId(newLayer_);
}

void SetActiveLayerCommand::undo(model::Document& document) {
    document.setActiveLayerId(previousLayer_);
}

SetActiveColorCommand::SetActiveColorCommand(model::ColorRgb color, std::string cmdDescription)
    : newColor_{color}
    , description_{std::move(cmdDescription)} {}

std::string_view SetActiveColorCommand::description() const noexcept {
    return description_;
}

void SetActiveColorCommand::execute(model::Document& document) {
    previousColor_ = document.activeColor();
    document.setActiveColor(newColor_);
}

void SetActiveColorCommand::undo(model::Document& document) {
    document.setActiveColor(previousColor_);
}

DefineLinetypeCommand::DefineLinetypeCommand(model::Linetype linetype) : linetype_{std::move(linetype)} {}

std::string_view DefineLinetypeCommand::description() const noexcept {
    return "Linetype";
}

void DefineLinetypeCommand::execute(model::Document& document) {
    if (const auto* known = document.findLinetypeByName(linetype_.name)) {
        before_ = *known;
    }
    document.defineLinetype(linetype_.name, linetype_.description, linetype_.pattern);
}

void DefineLinetypeCommand::undo(model::Document& document) {
    if (before_) {
        document.defineLinetype(before_->name, before_->description, before_->pattern);
    }
}

SetLinetypesCommand::SetLinetypesCommand(std::vector<model::Linetype> linetypes, std::string cmdDescription)
    : newLinetypes_{std::move(linetypes)}
    , description_{std::move(cmdDescription)} {}

std::string_view SetLinetypesCommand::description() const noexcept {
    return description_;
}

void SetLinetypesCommand::execute(model::Document& document) {
    previousLinetypes_ = document.linetypes();
    document.setLinetypes(newLinetypes_);
}

void SetLinetypesCommand::undo(model::Document& document) {
    document.setLinetypes(previousLinetypes_);
}

SetLineSettingsCommand::SetLineSettingsCommand(model::LineSettings settings, std::string cmdDescription)
    : newSettings_{settings}
    , description_{std::move(cmdDescription)} {}

std::string_view SetLineSettingsCommand::description() const noexcept {
    return description_;
}

void SetLineSettingsCommand::execute(model::Document& document) {
    previousSettings_ = document.lineSettings();
    document.setLineSettings(newSettings_);
}

void SetLineSettingsCommand::undo(model::Document& document) {
    document.setLineSettings(previousSettings_);
}

SetLayerStatesCommand::SetLayerStatesCommand(std::vector<model::LayerState> states) noexcept
    : newStates_{std::move(states)} {}

std::string_view SetLayerStatesCommand::description() const noexcept {
    return "LAYERSTATE";
}

void SetLayerStatesCommand::execute(model::Document& document) {
    previousStates_ = document.layerStates();
    document.setLayerStates(newStates_);
}

void SetLayerStatesCommand::undo(model::Document& document) {
    document.setLayerStates(previousStates_);
}

SetUnitsCommand::SetUnitsCommand(const model::DrawingUnits& units) noexcept : newUnits_{units} {}

std::string_view SetUnitsCommand::description() const noexcept {
    return "UNITS";
}

void SetUnitsCommand::execute(model::Document& document) {
    previousUnits_ = document.units();
    document.setUnits(newUnits_);
}

void SetUnitsCommand::undo(model::Document& document) {
    document.setUnits(previousUnits_);
}

SetAnnotationCommand::SetAnnotationCommand(const model::AnnotationSettings& settings) noexcept : new_{settings} {}

std::string_view SetAnnotationCommand::description() const noexcept {
    return "CANNOSCALE";
}

void SetAnnotationCommand::execute(model::Document& document) {
    previous_ = document.annotation();
    const auto changed = model::changedByAnnotation(document, new_);
    before_.clear();
    for (const auto& entity : changed) {
        before_.push_back(*document.findEntity(entity.id));
    }
    document.setAnnotation(new_);
    for (const auto& entity : changed) {
        document.updateEntity(entity);
    }
}

void SetAnnotationCommand::undo(model::Document& document) {
    document.setAnnotation(previous_);
    for (const auto& entity : before_) {
        document.updateEntity(entity);
    }
}

SetProjectCommand::SetProjectCommand(model::ProjectSettings project) noexcept : newProject_{std::move(project)} {}

std::string_view SetProjectCommand::description() const noexcept {
    return "DWGPROPS";
}

void SetProjectCommand::execute(model::Document& document) {
    previousProject_ = document.project();
    document.setProject(newProject_);
}

void SetProjectCommand::undo(model::Document& document) {
    document.setProject(previousProject_);
}

SetUcsCommand::SetUcsCommand(model::UcsState state) noexcept : newState_{std::move(state)} {}

std::string_view SetUcsCommand::description() const noexcept {
    return "UCS";
}

void SetUcsCommand::execute(model::Document& document) {
    previousState_ = document.ucsState();
    document.setUcsState(newState_);
}

void SetUcsCommand::undo(model::Document& document) {
    document.setUcsState(previousState_);
}

SetViewsCommand::SetViewsCommand(std::vector<model::NamedView> views) noexcept : newViews_{std::move(views)} {}

std::string_view SetViewsCommand::description() const noexcept {
    return "VIEW";
}

void SetViewsCommand::execute(model::Document& document) {
    previousViews_ = document.namedViews();
    document.setNamedViews(newViews_);
}

void SetViewsCommand::undo(model::Document& document) {
    document.setNamedViews(previousViews_);
}

SetNamedScreenPartsCommand::SetNamedScreenPartsCommand(std::vector<model::NamedScreenParts> named) noexcept : new_{std::move(named)} {}

std::string_view SetNamedScreenPartsCommand::description() const noexcept {
    return "VPORTS";
}

void SetNamedScreenPartsCommand::execute(model::Document& document) {
    previous_ = document.namedScreenParts();
    document.setNamedScreenParts(new_);
}

void SetNamedScreenPartsCommand::undo(model::Document& document) {
    document.setNamedScreenParts(previous_);
}

SetDrawOrderCommand::SetDrawOrderCommand(std::vector<model::DrawPlace> places) noexcept : newPlaces_{std::move(places)} {}

std::string_view SetDrawOrderCommand::description() const noexcept {
    return "DRAWORDER";
}

void SetDrawOrderCommand::execute(model::Document& document) {
    previousPlaces_.clear();
    for (const auto& place : newPlaces_) {
        if (const auto* entity = document.findEntity(place.id)) {
            const auto key = entity->drawKey != 0 ? entity->drawKey : entity->id.value;
            previousPlaces_.push_back({entity->id, key, entity->ordered});
        }
    }
    document.setDrawPlaces(newPlaces_);
}

void SetDrawOrderCommand::undo(model::Document& document) {
    document.setDrawPlaces(previousPlaces_);
}

SetDimensionStylesCommand::SetDimensionStylesCommand(
    model::DimensionStyles styles, std::string cmdDescription, model::StyleRenames renames
)
    : newStyles_{std::move(styles)}
    , renames_{std::move(renames)}
    , description_{std::move(cmdDescription)} {}

std::string_view SetDimensionStylesCommand::description() const noexcept {
    return description_;
}

void SetDimensionStylesCommand::execute(model::Document& document) {
    previousStyles_ = document.dimensionStyles();
    document.setDimensionStyles(newStyles_, renames_);
}

void SetDimensionStylesCommand::undo(model::Document& document) {
    document.setDimensionStyles(previousStyles_, reversed(renames_));
}

SetTextStylesCommand::SetTextStylesCommand(
    model::TextStyles styles, std::string cmdDescription, model::StyleRenames renames
)
    : newStyles_{std::move(styles)}
    , renames_{std::move(renames)}
    , description_{std::move(cmdDescription)} {}

std::string_view SetTextStylesCommand::description() const noexcept {
    return description_;
}

void SetTextStylesCommand::execute(model::Document& document) {
    previousStyles_ = document.textStyles();
    document.setTextStyles(newStyles_, renames_);
}

void SetTextStylesCommand::undo(model::Document& document) {
    document.setTextStyles(previousStyles_, reversed(renames_));
}

SetLeaderStylesCommand::SetLeaderStylesCommand(
    model::LeaderStyles styles, std::string cmdDescription, model::StyleRenames renames
)
    : newStyles_{std::move(styles)}
    , renames_{std::move(renames)}
    , description_{std::move(cmdDescription)} {}

std::string_view SetLeaderStylesCommand::description() const noexcept {
    return description_;
}

void SetLeaderStylesCommand::execute(model::Document& document) {
    previousStyles_ = document.leaderStyles();
    document.setLeaderStyles(newStyles_, renames_);
}

void SetLeaderStylesCommand::undo(model::Document& document) {
    document.setLeaderStyles(previousStyles_, reversed(renames_));
}

SetMultilineStylesCommand::SetMultilineStylesCommand(
    model::MultilineStyles styles, std::string cmdDescription, model::StyleRenames renames
)
    : newStyles_{std::move(styles)}
    , renames_{std::move(renames)}
    , description_{std::move(cmdDescription)} {}

std::string_view SetMultilineStylesCommand::description() const noexcept {
    return description_;
}

void SetMultilineStylesCommand::execute(model::Document& document) {
    previousStyles_ = document.multilineStyles();
    document.setMultilineStyles(newStyles_, renames_);
}

void SetMultilineStylesCommand::undo(model::Document& document) {
    document.setMultilineStyles(previousStyles_, reversed(renames_));
}

SetImageSettingsCommand::SetImageSettingsCommand(const model::ImageSettings& settings) noexcept : newSettings_{settings} {}

std::string_view SetImageSettingsCommand::description() const noexcept {
    return "IMAGEFRAME";
}

void SetImageSettingsCommand::execute(model::Document& document) {
    previousSettings_ = document.imageSettings();
    document.setImageSettings(newSettings_);
}

void SetImageSettingsCommand::undo(model::Document& document) {
    document.setImageSettings(previousSettings_);
}

SetPointStyleCommand::SetPointStyleCommand(const model::PointStyle& style) noexcept : newStyle_{style} {}

std::string_view SetPointStyleCommand::description() const noexcept {
    return "PTYPE";
}

void SetPointStyleCommand::execute(model::Document& document) {
    previousStyle_ = document.pointStyle();
    document.setPointStyle(newStyle_);
}

void SetPointStyleCommand::undo(model::Document& document) {
    document.setPointStyle(previousStyle_);
}

SetScalesCommand::SetScalesCommand(std::vector<double> scales) noexcept : newScales_{std::move(scales)} {}

std::string_view SetScalesCommand::description() const noexcept {
    return "SCALELISTEDIT";
}

void SetScalesCommand::execute(model::Document& document) {
    previousScales_ = document.scales();
    document.setScales(newScales_);
}

void SetScalesCommand::undo(model::Document& document) {
    document.setScales(previousScales_);
}

SetTableStylesCommand::SetTableStylesCommand(
    model::TableStyles styles, std::string cmdDescription, model::StyleRenames renames
)
    : newStyles_{std::move(styles)}
    , renames_{std::move(renames)}
    , description_{std::move(cmdDescription)} {}

std::string_view SetTableStylesCommand::description() const noexcept {
    return description_;
}

void SetTableStylesCommand::execute(model::Document& document) {
    previousStyles_ = document.tableStyles();
    document.setTableStyles(newStyles_, renames_);
}

void SetTableStylesCommand::undo(model::Document& document) {
    document.setTableStyles(previousStyles_, reversed(renames_));
}

std::vector<model::Entity> stretchedInserts(const model::Document& document) {
    std::vector<model::Entity> out;
    std::ranges::copy_if(document.entities(), std::back_inserter(out), [](const model::Entity& entity) {
        const auto* insert = std::get_if<model::Insert>(&entity.geometry);
        return insert != nullptr && insert->block && insert->block->original;
    });
    return out;
}

DefineBlockCommand::DefineBlockCommand(model::BlockPtr block, std::string cmdDescription)
    : block_{std::move(block)}
    , description_{std::move(cmdDescription)} {}

std::string_view DefineBlockCommand::description() const noexcept {
    return description_;
}

void DefineBlockCommand::execute(model::Document& document) {
    previousBlocks_ = document.blocks();
    inserts_ = stretchedInserts(document);
    document.defineBlock(block_);
}

void DefineBlockCommand::undo(model::Document& document) {
    document.setBlocks(previousBlocks_);
    for (const auto& entity : inserts_) {
        document.updateEntity(entity);
    }
}

SetLayoutsCommand::SetLayoutsCommand(std::vector<model::Layout> layouts, std::string cmdDescription)
    : newLayouts_{std::move(layouts)}
    , description_{std::move(cmdDescription)} {}

std::string_view SetLayoutsCommand::description() const noexcept {
    return description_;
}

void SetLayoutsCommand::execute(model::Document& document) {
    previousLayouts_ = document.layouts();
    document.setLayouts(newLayouts_);
}

void SetLayoutsCommand::undo(model::Document& document) {
    document.setLayouts(previousLayouts_);
}

std::unique_ptr<Command> setGroup(
    const model::Document& document, std::span<const model::EntityId> ids, std::shared_ptr<const model::ObjectGroup> group
) {
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto id : ids) {
        if (const auto* entity = document.findEntity(id); entity != nullptr && entity->group != group) {
            before.push_back(*entity);
            after.push_back(*entity);
            after.back().group = group;
        }
    }
    const char* name = group ? "GROUP" : "UNGROUP";
    return before.empty() ? nullptr : std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(after), name);
}

std::unique_ptr<Command> changeGroups(const model::Document& document, std::span<const GroupChange> changes) {
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto& entity : document.entities()) {
        const auto change = std::ranges::find(changes, entity.group, &GroupChange::from);
        if (entity.group && change != changes.end() && change->to != entity.group) {
            before.push_back(entity);
            after.push_back(entity);
            after.back().group = change->to;
        }
    }
    return before.empty() ? nullptr : std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(after), "CLASSICGROUP");
}

std::unique_ptr<Command> setHyperlink(
    const model::Document& document, std::span<const model::EntityId> ids, std::shared_ptr<const model::Hyperlink> hyperlink
) {
    const auto valueOf = [](const auto& link) { return link ? *link : model::Hyperlink{}; };
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto id : ids) {
        const auto* entity = document.findEntity(id);
        const auto* layer = entity != nullptr ? document.findLayer(entity->layerId) : nullptr;
        if (entity == nullptr || (layer != nullptr && layer->locked) || valueOf(entity->hyperlink) == valueOf(hyperlink)) {
            continue;
        }
        before.push_back(*entity);
        after.push_back(*entity);
        after.back().hyperlink = hyperlink;
    }
    return before.empty() ? nullptr : std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(after), "HYPERLINK");
}

std::unique_ptr<Command> addLayout(const model::Document& document, model::Layout layout) {
    const auto id = layout.id;
    const auto frame = layout.printable();
    model::SheetView view;
    view.center = frame.center();
    view.width = frame.width();
    view.height = frame.height();
    view = view.showing(document.computeExtents(model::SpaceId::model()));

    auto layouts = document.layouts();
    layouts.push_back(std::move(layout));
    auto command = std::make_unique<CompositeCommand>("LAYOUT");
    command->add(std::make_unique<SetLayoutsCommand>(std::move(layouts)));
    command->add(std::make_unique<AddEntityCommand>(view, "MVIEW", id));
    return command;
}

std::unique_ptr<Command> moveLayout(const model::Document& document, model::SpaceId layout, std::size_t position) {
    auto layouts = document.layouts();
    const auto from = std::ranges::find(layouts, layout, &model::Layout::id);
    if (from == layouts.end()) {
        return nullptr;
    }
    const auto to = layouts.begin() + static_cast<std::ptrdiff_t>(std::min(position, layouts.size() - 1));
    if (from == to) {
        return nullptr;
    }
    if (from < to) {
        std::rotate(from, from + 1, to + 1);
    } else {
        std::rotate(to, from, from + 1);
    }
    return std::make_unique<SetLayoutsCommand>(std::move(layouts), "Order of layouts");
}

std::unique_ptr<Command> removeLayout(const model::Document& document, model::SpaceId layout) {
    return removeLayouts(document, std::array{layout});
}

std::unique_ptr<Command> removeLayouts(const model::Document& document, std::span<const model::SpaceId> removed) {
    const auto isRemoved = [&](model::SpaceId space) { return std::ranges::find(removed, space) != removed.end(); };
    std::vector<model::EntityId> onSheet;
    for (const auto& entity : document.entities()) {
        if (isRemoved(entity.space)) {
            onSheet.push_back(entity.id);
        }
    }
    auto layouts = document.layouts();
    std::erase_if(layouts, [&](const model::Layout& l) { return isRemoved(l.id); });
    auto change = std::make_unique<CompositeCommand>("Layout deletion");
    change->add(std::make_unique<RemoveEntitiesCommand>(std::move(onSheet)));
    change->add(std::make_unique<SetLayoutsCommand>(std::move(layouts)));
    return change;
}

CompositeCommand::CompositeCommand(std::string cmdDescription)
    : description_{std::move(cmdDescription)} {}

void CompositeCommand::add(std::unique_ptr<Command> command) {
    if (command) {
        commands_.push_back(std::move(command));
    }
}

bool CompositeCommand::empty() const noexcept {
    return commands_.empty();
}

std::string_view CompositeCommand::description() const noexcept {
    return description_;
}

void CompositeCommand::execute(model::Document& document) {
    for (auto& command : commands_) {
        command->execute(document);
    }
}

std::vector<model::Reshaped> CompositeCommand::reshaped() const {
    std::vector<model::Reshaped> out;
    for (const auto& command : commands_) {
        std::ranges::move(command->reshaped(), std::back_inserter(out));
    }
    return out;
}

void CompositeCommand::undo(model::Document& document) {
    for (auto it = commands_.rbegin(); it != commands_.rend(); ++it) {
        (*it)->undo(document);
    }
}

void UndoStack::setChangeListener(ChangeListener listener) {
    changeListener_ = std::move(listener);
}

void UndoStack::notifyChanged() const {
    if (changeListener_) {
        changeListener_();
    }
}

void UndoStack::executeAndPush(std::unique_ptr<Command> command, model::Document& document) {
    if (!command) {
        return;
    }
    if (currentIndex_ < history_.size()) {
        history_.erase(
            history_.begin() + static_cast<std::ptrdiff_t>(currentIndex_),
            history_.end()
        );
    }
    const auto tied = model::tiedObjects(document);
    document.watchChanges();
    command->execute(document);
    const auto changes = document.takeChanges();
    const auto afterwards = [&](std::unique_ptr<Command> more) {
        more->execute(document);
        auto both = std::make_unique<CompositeCommand>(std::string{command->description()});
        both->add(std::move(command));
        both->add(std::move(more));
        command = std::move(both);
    };
    const auto follow = [&](const model::EntityChanges& what) {
        for (auto now = what; !now.empty();) {
            auto after = model::followers(document, now);
            now = model::furtherChanges(after);
            if (!after.empty()) {
                afterwards(std::make_unique<FollowCommand>(document, std::move(after)));
            }
        }
    };
    follow(changes);
    letGo_ = 0;
    if (auto kept = model::keepTies(document, changes, tied, command->reshaped())) {
        letGo_ = kept->letGo;
        document.watchChanges();
        afterwards(changeBlock(document, std::move(kept->entities), std::move(kept->behavior), "BPARAMETER"));
        follow(document.takeChanges());
    }
    if (auto texts = model::textsWithNewFields(document); !texts.empty()) {
        afterwards(std::make_unique<FollowCommand>(document, std::move(texts)));
    }
    history_.push_back(std::move(command));
    currentIndex_ = history_.size();
    notifyChanged();
}

bool UndoStack::canUndo() const noexcept {
    return currentIndex_ > 0;
}

bool UndoStack::canRedo() const noexcept {
    return currentIndex_ < history_.size();
}

std::string_view UndoStack::undoDescription() const noexcept {
    if (!canUndo()) {
        return {};
    }
    return history_[currentIndex_ - 1]->description();
}

std::string_view UndoStack::redoDescription() const noexcept {
    if (!canRedo()) {
        return {};
    }
    return history_[currentIndex_]->description();
}

void UndoStack::undo(model::Document& document) {
    if (!canUndo()) {
        return;
    }
    --currentIndex_;
    if (groupFrom_) {
        groupFrom_ = std::min(*groupFrom_, currentIndex_);
    }
    history_[currentIndex_]->undo(document);
    notifyChanged();
}

void UndoStack::redo(model::Document& document) {
    if (!canRedo()) {
        return;
    }
    history_[currentIndex_]->execute(document);
    ++currentIndex_;
    notifyChanged();
}

void UndoStack::clear() noexcept {
    history_.clear();
    currentIndex_ = 0;
    groupFrom_.reset();
}

void UndoStack::closeGroup(std::string description) {
    const auto from = std::exchange(groupFrom_, std::nullopt);
    if (!from || currentIndex_ != history_.size() || currentIndex_ < *from + 2) {
        return; // what can still be done again stays as it is
    }
    auto all = std::make_unique<CompositeCommand>(std::move(description));
    const auto first = history_.begin() + static_cast<std::ptrdiff_t>(*from);
    for (auto one = first; one != history_.end(); ++one) {
        all->add(std::move(*one));
    }
    history_.erase(first, history_.end());
    history_.push_back(std::move(all));
    currentIndex_ = history_.size();
    notifyChanged();
}

} // namespace pongocad::core::commands
