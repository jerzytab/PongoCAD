#pragma once

#include <pongocad/automation/ScriptDocument.hpp>

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace pongocad::automation {

/// The text of a script as it was read once: what was agreed to is what runs.
struct ScriptSource {
    QString path;
    QByteArray text;
};

/// Starts Python with the engine of the scripts and gives it one job. The
/// folder with the pongocad package is unpacked first when it is not there.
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

    /// The drawing the script is started on.
    struct Place {
        QString name{};
        QString path{};          ///< empty when not saved yet
        bool blockEditor{false}; ///< it is the contents of a block
    };
    /// Before start(); without them the script has no files to work on.
    void setFiles(ScriptFiles files, Place place);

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
    /// Files made so far. They stay, whatever becomes of the script.
    [[nodiscard]] const QStringList& written() const noexcept { return written_; }
    [[nodiscard]] bool hasEnded() const noexcept { return ended_; }

signals:
    void printed(const QString& text);
    void asked(const QJsonObject& question);
    void finished();
    /// `line` of the script, or 0.
    void failed(const QString& message, int line = 0);

private:
    void read();
    void handle(const QJsonObject& message);
    void send(const QJsonObject& message);
    [[nodiscard]] ScriptDocument::Answer call(const QString& method, const QJsonObject& params);
    [[nodiscard]] ScriptDocument::Answer openDrawing(const QString& path);
    [[nodiscard]] ScriptDocument::Answer saveDrawing(const QString& path);
    [[nodiscard]] ScriptDocument::Answer exportPdf(const QJsonObject& params);

    /// A drawing the script opened itself; the user does not see it.
    struct OpenDrawing {
        std::unique_ptr<ScriptDocument> document;
        QString path{};
        int skipped{0};
    };

    ScriptDocument document_;
    std::vector<OpenDrawing> others_{}; ///< the last one is worked on
    ScriptFiles files_{};
    Place place_{};
    QStringList written_{};
    QProcess process_;
    QByteArray errors_{}; ///< the end of the error output
    bool ended_{false};
};

} // namespace pongocad::automation
