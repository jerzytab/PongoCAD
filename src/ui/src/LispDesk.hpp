#pragma once

#include "LispDrawing.hpp"
#include "LispVariables.hpp"
#include "SpokenCommands.hpp"

#include <pongocad/automation/LispRun.hpp>
#include <pongocad/tools/Tool.hpp>

#include <QObject>
#include <QString>

#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace pongocad::ui {

/// Serves programs in AutoLISP: puts their questions to the user, gives their (command) to the commands of the program
/// and makes one step to undo of all they do.
class LispDesk final : public QObject {
    Q_OBJECT

public:
    struct Window {
        CanvasWidget& canvas;
        core::model::Document& document;
        core::commands::UndoStack& undo;
        std::function<bool(const QString& name)> startCommand; ///< by its English name; false when there is none
        std::function<void(const QString& line)> say;
        std::function<void(const QString& text)> alert;
        std::function<std::optional<QString>(const lisp::FileQuestion& question)> chooseFile;
        /// Of a file that was run; `problem` is empty when it went well.
        std::function<void(const QString& path, const QString& problem, int line)> ended;
        std::function<void(const QString& path)> stopped; ///< by the user
    };
    /// Files are also sought in `folder`.
    LispDesk(Window window, const QString& folder, QObject* parent = nullptr);

    void run(const automation::ScriptSource& source, const QString& command);
    void evaluate(const QString& expression);
    void call(const QString& command);
    [[nodiscard]] bool defines(const QString& command) const { return run_.defines(command); }
    void forget(const QString& command) { run_.forget(command); }

    [[nodiscard]] bool isRunning() const noexcept { return run_.isRunning(); }
    /// Whether the command that starts now is given by the program, not by the user.
    [[nodiscard]] bool isGiving() const noexcept { return giving_; }
    /// The user does something else, or goes to another drawing (`drawing`).
    void leave(bool drawing = false);
    void setFile(const QString& path, const QString& name) { variables_.setFile(path, name); }

private:
    /// False, with a word to the user, when a program still runs.
    [[nodiscard]] bool begin(const QString& what);
    void end(const QString& value, const lisp::Failure* failure);
    void print(const QString& text);
    void flush();
    void ask(const lisp::Question& question);

    void take(const std::vector<lisp::CommandInput>& inputs);
    /// Gives what is left, until there is nothing more or the user has to do something.
    void giveOn();
    void give(const lisp::CommandInput& input);
    void startCommand(const std::string& typed);
    /// What AutoCAD asks for after `last_` is done, and PongoCAD does not.
    [[nodiscard]] bool isAnswerToLast(const std::string& word);
    void giveToSelection(const lisp::CommandInput& input);
    void giveToTool(const lisp::CommandInput& input);
    void speak();
    void wait();
    void goOn();

    Window window_;
    LispVariables variables_;
    SpokenCommands spoken_;
    LispDrawing drawing_;
    automation::LispRun run_;

    QString what_{};
    QString path_{}; ///< of the file that runs; empty for anything else
    bool showsValue_{false};
    QString line_{}; ///< printed, but not ended yet

    std::deque<lisp::CommandInput> left_{};
    struct Spoken {
        std::string name{};
        std::vector<lisp::CommandInput> given{};
    };
    std::optional<Spoken> speaking_{};
    std::string last_{};       ///< the command before, in English
    bool isFirst_{false};      ///< the input is the first one of its (command)
    std::vector<core::model::EntityId> mirrored_{};
    int taken_{0}; ///< inputs that the running command has got
    std::optional<core::geometry::Vec2> corner_{}; ///< of a window that selects
    std::optional<bool> crossing_{};               ///< that kind of a window was asked for by its word
    bool waiting_{false}; ///< for whatever the user gives to the command
    bool asking_{false};  ///< for an answer that goes in place of a pause
    bool oneObject_{false}; ///< the question ends with the first objects selected
    bool giving_{false};
    std::optional<bool> trimAsked_{}; ///< the setting of the user
};

} // namespace pongocad::ui
