#include <opencad2d/core/commands/Command.hpp>

#include <utility>

namespace opencad2d::core::commands {

AddEntityCommand::AddEntityCommand(
    model::EntityGeometry geometry,
    std::string cmdDescription
)
    : initialGeometry_{std::move(geometry)}
    , description_{std::move(cmdDescription)} {}

std::string_view AddEntityCommand::description() const noexcept {
    return description_;
}

void AddEntityCommand::execute(model::Document& document) {
    if (savedEntity_.has_value()) {
        document.restoreEntity(*savedEntity_);
    } else {
        const auto id = document.addEntity(initialGeometry_);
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
    removedEntities_.clear();
    for (const auto id : targetIds_) {
        if (auto removed = document.removeEntity(id)) {
            removedEntities_.push_back(std::move(*removed));
        }
    }
}

void RemoveEntitiesCommand::undo(model::Document& document) {
    for (const auto& entity : removedEntities_) {
        document.restoreEntity(entity);
    }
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
        for (const auto& entity : savedEntities_) {
            document.restoreEntity(entity);
        }
    } else {
        savedEntities_.reserve(specs_.size());
        for (const auto& spec : specs_) {
            const auto id = document.addEntity(spec.geometry, spec.layerId, spec.color);
            if (const auto* entity = document.findEntity(id)) {
                savedEntities_.push_back(*entity);
            }
        }
    }
}

void AddEntitiesCommand::undo(model::Document& document) {
    for (const auto& entity : savedEntities_) {
        document.removeEntity(entity.id);
    }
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
    removedEntities_.clear();
    for (const auto id : toRemoveIds_) {
        if (auto removed = document.removeEntity(id)) {
            removedEntities_.push_back(std::move(*removed));
        }
    }
    if (!addedEntities_.empty()) {
        for (const auto& entity : addedEntities_) {
            document.restoreEntity(entity);
        }
    } else {
        addedEntities_.reserve(toAddSpecs_.size());
        for (const auto& spec : toAddSpecs_) {
            const auto id = document.addEntity(spec.geometry, spec.layerId, spec.color);
            if (const auto* entity = document.findEntity(id)) {
                addedEntities_.push_back(*entity);
            }
        }
    }
}

void ReplaceEntitiesCommand::undo(model::Document& document) {
    for (const auto& entity : addedEntities_) {
        document.removeEntity(entity.id);
    }
    for (const auto& entity : removedEntities_) {
        document.restoreEntity(entity);
    }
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
}

void UndoStack::redo(model::Document& document) {
    if (!canRedo()) {
        return;
    }
    history_[currentIndex_]->execute(document);
    ++currentIndex_;
}

void UndoStack::clear() noexcept {
    history_.clear();
    currentIndex_ = 0;
}

} // namespace opencad2d::core::commands
