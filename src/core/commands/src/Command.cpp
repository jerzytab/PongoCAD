#include <opencad2d/core/commands/Command.hpp>

#include <utility>

namespace opencad2d::core::commands {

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
