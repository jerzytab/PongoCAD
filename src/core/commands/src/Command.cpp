#include <opencad2d/core/commands/Command.hpp>

#include <utility>

namespace opencad2d::core::commands {

namespace {

std::vector<model::EntityId> idsOf(const std::vector<model::Entity>& entities) {
    std::vector<model::EntityId> ids;
    ids.reserve(entities.size());
    for (const auto& entity : entities) {
        ids.push_back(entity.id);
    }
    return ids;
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
        savedEntities_.reserve(specs_.size());
        for (const auto& spec : specs_) {
            const auto id = document.addEntity(
                spec.geometry, spec.layerId, spec.color, spec.linetype, spec.lineweight, spec.linetypeScale
            );
            if (const auto* entity = document.findEntity(id)) {
                savedEntities_.push_back(*entity);
            }
        }
    }
}

void AddEntitiesCommand::undo(model::Document& document) {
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
        addedEntities_.reserve(toAddSpecs_.size());
        for (const auto& spec : toAddSpecs_) {
            const auto id = document.addEntity(
                spec.geometry, spec.layerId, spec.color, spec.linetype, spec.lineweight, spec.linetypeScale
            );
            if (const auto* entity = document.findEntity(id)) {
                addedEntities_.push_back(*entity);
            }
        }
    }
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

SetDimensionStylesCommand::SetDimensionStylesCommand(model::DimensionStyles styles, std::string cmdDescription)
    : newStyles_{std::move(styles)}
    , description_{std::move(cmdDescription)} {}

std::string_view SetDimensionStylesCommand::description() const noexcept {
    return description_;
}

void SetDimensionStylesCommand::execute(model::Document& document) {
    previousStyles_ = document.dimensionStyles();
    document.setDimensionStyles(newStyles_);
}

void SetDimensionStylesCommand::undo(model::Document& document) {
    document.setDimensionStyles(previousStyles_);
}

SetTextStylesCommand::SetTextStylesCommand(model::TextStyles styles, std::string cmdDescription)
    : newStyles_{std::move(styles)}
    , description_{std::move(cmdDescription)} {}

std::string_view SetTextStylesCommand::description() const noexcept {
    return description_;
}

void SetTextStylesCommand::execute(model::Document& document) {
    previousStyles_ = document.textStyles();
    document.setTextStyles(newStyles_);
}

void SetTextStylesCommand::undo(model::Document& document) {
    document.setTextStyles(previousStyles_);
}

DefineBlockCommand::DefineBlockCommand(model::BlockPtr block, std::string cmdDescription)
    : block_{std::move(block)}
    , description_{std::move(cmdDescription)} {}

std::string_view DefineBlockCommand::description() const noexcept {
    return description_;
}

void DefineBlockCommand::execute(model::Document& document) {
    previousBlocks_ = document.blocks();
    document.defineBlock(block_);
}

void DefineBlockCommand::undo(model::Document& document) {
    document.setBlocks(previousBlocks_);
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
    auto command = std::make_unique<CompositeCommand>("NOWYUKŁAD");
    command->add(std::make_unique<SetLayoutsCommand>(std::move(layouts)));
    command->add(std::make_unique<AddEntityCommand>(view, "RZUTNIA", id));
    return command;
}

std::unique_ptr<Command> removeLayout(const model::Document& document, model::SpaceId layout) {
    std::vector<model::EntityId> onSheet;
    for (const auto& entity : document.entities()) {
        if (entity.space == layout) {
            onSheet.push_back(entity.id);
        }
    }
    auto layouts = document.layouts();
    std::erase_if(layouts, [&](const model::Layout& l) { return l.id == layout; });
    auto change = std::make_unique<CompositeCommand>("Usunięcie układu");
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
    command->execute(document);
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
}

} // namespace opencad2d::core::commands
