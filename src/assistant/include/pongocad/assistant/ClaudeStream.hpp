#pragma once

#include <pongocad/assistant/AnswerReader.hpp>

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace pongocad::assistant {

/// What an error of Claude means, for the user.
[[nodiscard]] QString explainClaudeError(const QJsonObject& json);

/// The events in which Claude sends an answer.
class ClaudeStream final : public AnswerReader {
public:
    QString read(const QByteArray& bytes) override;
    [[nodiscard]] bool isFinished() const override { return finished_; }
    [[nodiscard]] QString problem() const override { return problem_; }
    /// An answer that was not finished keeps its text only.
    [[nodiscard]] ChatMessage answer(Ending unfinished) const override;

private:
    QString readEvent(const QByteArray& data);
    void setBlock(int index, const QJsonObject& block);
    void addUsage(const QJsonObject& usage);
    [[nodiscard]] ChatUsage usage() const;

    EventCutter events_{};
    QJsonArray blocks_{};
    QString input_{}; ///< of the tool being called, not whole yet
    QString model_{};
    QString stopReason_{};
    QJsonObject usage_{};
    QString problem_{};
    bool finished_{false};
};

} // namespace pongocad::assistant
