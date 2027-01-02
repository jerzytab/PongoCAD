#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Note.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace pongocad::core::commands {

/// Replaces all notes of the drawing.
class SetNotesCommand final : public Command {
public:
    SetNotesCommand(std::vector<model::Note> notes, std::string cmdDescription);

    [[nodiscard]] std::string_view description() const noexcept override { return description_; }
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::vector<model::Note> other_; ///< not in the drawing now
    std::string description_;
};

} // namespace pongocad::core::commands
