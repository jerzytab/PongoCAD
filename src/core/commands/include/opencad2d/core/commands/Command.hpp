#pragma once

#include <opencad2d/core/model/Document.hpp>

#include <memory>
#include <string_view>
#include <vector>

namespace opencad2d::core::commands {

class Command {
public:
    virtual ~Command() = default;

    [[nodiscard]] virtual std::string_view description() const noexcept = 0;
    virtual void execute(model::Document& document) = 0;
    virtual void undo(model::Document& document) = 0;
};

class UndoStack {
public:
    void executeAndPush(std::unique_ptr<Command> command, model::Document& document);

    [[nodiscard]] bool canUndo() const noexcept;
    [[nodiscard]] bool canRedo() const noexcept;

    void undo(model::Document& document);
    void redo(model::Document& document);

    void clear() noexcept;

private:
    std::vector<std::unique_ptr<Command>> history_;
    std::size_t currentIndex_{0};
};

} // namespace opencad2d::core::commands
