#pragma once

#include <pongocad/core/model/Color.hpp>
#include <pongocad/core/model/LineStyle.hpp>
#include <pongocad/lisp/Host.hpp>

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::core::commands {
class UndoStack;
}
namespace pongocad::core::model {
class Document;
}

namespace pongocad::ui {

class CanvasWidget;
class LispVariables;

/// Commands that have a window here, or ask in another order, as AutoCAD asks for them at the command line: what a
/// program gives with (command). Everything is given first and then done at once.
class SpokenCommands {
public:
    struct Desk {
        CanvasWidget& canvas;
        core::model::Document& document;
        core::commands::UndoStack& undo;
        LispVariables& variables;
    };
    explicit SpokenCommands(Desk desk) noexcept : desk_{desk} {}

    /// `name` in upper case, in English, without marks.
    [[nodiscard]] static bool knows(std::string_view name);

    struct Outcome {
        bool done{false};                          ///< else something more has to be given
        std::optional<lisp::Question::Kind> ask{}; ///< of the user, in place of a pause
    };
    /// All that has been given so far, without the name. Throws lisp::Refused.
    [[nodiscard]] Outcome run(std::string_view name, const std::vector<lisp::CommandInput>& given);

    /// Selected by the last command (the choice Previous).
    void remember(std::vector<std::uint64_t> ids) { previous_ = std::move(ids); }
    /// What a word given while objects are selected stands for; nothing when it is no such word.
    [[nodiscard]] std::optional<std::vector<std::uint64_t>> selected(std::string_view word) const;

private:
    Desk desk_;
    std::vector<std::uint64_t> previous_{};
};

/// A number of AutoCAD, a name in English or red, green and blue between commas.
[[nodiscard]] std::optional<core::model::ColorRgb> colorNamed(std::string_view name);
[[nodiscard]] std::optional<core::model::LinetypeId> linetypeNamed(const core::model::Document& document, std::string_view name);

/// Upper case without the marks before a name or an option: _ . '
[[nodiscard]] std::string plainWord(std::string_view word);

} // namespace pongocad::ui
