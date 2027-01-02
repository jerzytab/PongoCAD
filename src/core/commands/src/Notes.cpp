#include <pongocad/core/commands/Notes.hpp>

#include <pongocad/core/model/Document.hpp>

#include <utility>

namespace pongocad::core::commands {

SetNotesCommand::SetNotesCommand(std::vector<model::Note> notes, std::string cmdDescription)
    : other_{std::move(notes)}, description_{std::move(cmdDescription)} {}

void SetNotesCommand::execute(model::Document& document) {
    auto now = document.notes();
    document.setNotes(std::exchange(other_, std::move(now)));
}

void SetNotesCommand::undo(model::Document& document) {
    execute(document);
}

} // namespace pongocad::core::commands
