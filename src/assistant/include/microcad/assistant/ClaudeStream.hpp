#pragma once

#include <microcad/assistant/Conversation.hpp>

#include <QByteArray>
#include <QJsonArray>
#include <QString>

#include <optional>

namespace microcad::assistant {

/// An error of the service: its type is for the program, the message for people.
struct ClaudeError {
    QString type{};
    QString code{}; ///< one cause within the type; often empty
    QString message{};
};

[[nodiscard]] ClaudeError claudeErrorFrom(const QJsonObject& json);

/// Puts an answer together from the events in which Claude sends it.
class ClaudeStream {
public:
    /// The next bytes, cut anywhere. Returns the text they add to the answer.
    QString read(const QByteArray& bytes);

    /// The end has come; without it the connection was broken.
    [[nodiscard]] bool isFinished() const noexcept { return finished_; }
    [[nodiscard]] const std::optional<ClaudeError>& error() const noexcept { return error_; }
    /// What there is so far. An answer that was not finished keeps its text only.
    [[nodiscard]] ChatMessage answer(Ending unfinished) const;

private:
    QString readEvent(const QByteArray& data);
    void setBlock(int index, const QJsonObject& block);

    QByteArray line_{};
    QByteArray data_{};
    QJsonArray blocks_{};
    QString model_{};
    QString stopReason_{};
    std::optional<ClaudeError> error_{};
    bool finished_{false};
};

} // namespace microcad::assistant
