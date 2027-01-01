#pragma once

#include <pongocad/automation/ScriptRun.hpp>
#include <pongocad/lisp/Interpreter.hpp>

#include <QHash>
#include <QObject>
#include <QString>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace pongocad::automation {

struct ScriptFile;

/// The commands of a file in AutoLISP, found without running it.
[[nodiscard]] ScriptFile inspectLisp(ScriptSource source);
[[nodiscard]] bool isLispFile(const QString& path);
/// Why a program ended, for the command line.
[[nodiscard]] QString lispFailureText(const lisp::Failure& failure);

/// AutoLISP at work on a thread of its own, so that a program that never ends does not hold the window. What is defined
/// stays until this object goes. All of it belongs to the thread of the window.
class LispRun final : public QObject {
    Q_OBJECT

public:
    /// What is answered at once. The programs work on the drawing itself.
    struct Desk {
        std::function<lisp::Variable(const std::string& name)> variable;
        std::function<bool(const std::string& name, const lisp::Variable& value)> setVariable;
        std::function<std::optional<lisp::ObjectName>()> lastObject;
        std::function<void(const QString& text)> alert;
        std::function<std::optional<QString>(const lisp::FileQuestion& question)> chooseFile{}; ///< the full path
        lisp::Drawing* drawing{nullptr}; ///< outlives the runs
    };

    /// Files are also sought in `folder`.
    LispRun(Desk desk, QString folder, QObject* parent = nullptr);
    ~LispRun() override;

    /// Reads the file, unless the same text has been read already, and runs one of its commands when given.
    void start(const ScriptSource& source, const QString& command);
    /// What was typed at the command line.
    void evaluate(const QString& expression);
    /// A command defined in any way.
    void call(const QString& command);
    [[nodiscard]] bool isRunning() const noexcept { return worker_ != nullptr; }
    /// Never while it runs.
    [[nodiscard]] bool defines(const QString& command) const;
    /// The command is not there any more; unless a program runs.
    void forget(const QString& command);

    /// To asked(), commandGiven(); either may be refused.
    void answer(const lisp::Answer& answer);
    void commandDone();
    void refuse(const QString& why);

    enum class Stop {
        ByUser,
        DrawingLeft ///< the program may tidy up, but neither ask nor draw
    };
    void stop(Stop why = Stop::ByUser);

signals:
    void printed(const QString& text);
    void asked(const pongocad::lisp::Question& question);
    /// Nothing given: the running command is to be given up.
    void commandGiven(const std::vector<pongocad::lisp::CommandInput>& inputs);
    /// `failure` is null when all went well; `value` is what the last expression gave.
    void ended(const QString& value, const pongocad::lisp::Failure* failure);

private:
    class Host;
    class Worker;
    using Outcome = std::expected<std::string, lisp::Failure>;

    void begin(std::function<Outcome()> work, const QString& file);
    void finish();

    std::unique_ptr<Host> host_;
    std::unique_ptr<lisp::Interpreter> interpreter_;
    std::unique_ptr<Worker> worker_{};
    QHash<QString, QByteArray> loaded_{}; ///< what was read from where
};

} // namespace pongocad::automation
