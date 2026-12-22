#pragma once

#include <microcad/automation/ScriptDocument.hpp>

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QString>

#include <optional>
#include <span>

namespace microcad::automation {

/// The text of a script as it was read once: what was agreed to is what runs.
struct ScriptSource {
    QString path;
    QByteArray text;
};

/// Starts Python with the engine of the scripts and gives it one job. The
/// folder with the microcad package is unpacked first when it is not there.
/// False when it cannot be written.
[[nodiscard]] bool startEngine(QProcess& process, const QString& python, const QJsonObject& job);

/// How a script failed, for the command line.
[[nodiscard]] QString failureText(const QJsonObject& failed);

/// One script at work in a process of its own.
class ScriptRun final : public QObject {
    Q_OBJECT

public:
    ScriptRun(const core::model::Document& drawing, std::string description, QObject* parent = nullptr);
    ~ScriptRun() override;

    /// `command` is empty for a file run as a whole.
    void start(
        const QString& python, const ScriptSource& source, const QString& command, std::span<const core::model::EntityId> selection
    );
    /// The answer to asked().
    void answer(const QJsonValue& value);
    /// Ends it at once, without a word: neither finished() nor failed() comes.
    void stop();

    /// Only after finished().
    [[nodiscard]] std::unique_ptr<core::commands::Command> takeChanges() { return document_.takeChanges(); }
    [[nodiscard]] const ScriptDocument& document() const noexcept { return document_; }

signals:
    void printed(const QString& text);
    void asked(const QJsonObject& question);
    void finished();
    void failed(const QString& message);

private:
    void read();
    void handle(const QJsonObject& message);
    void send(const QJsonObject& message);

    ScriptDocument document_;
    QProcess process_;
    QByteArray errors_{}; ///< the end of the error output
    bool ended_{false};
};

} // namespace microcad::automation
