#pragma once

#include <pongocad/assistant/Conversation.hpp>

#include <QByteArray>
#include <QList>
#include <QString>

namespace pongocad::assistant {

/// Puts an answer together from the bytes in which a service sends it.
class AnswerReader {
public:
    AnswerReader() = default;
    AnswerReader(const AnswerReader&) = delete;
    AnswerReader& operator=(const AnswerReader&) = delete;
    AnswerReader(AnswerReader&&) = delete;
    AnswerReader& operator=(AnswerReader&&) = delete;
    virtual ~AnswerReader() = default;

    /// The next bytes, cut anywhere. Returns the text they add to the answer.
    virtual QString read(const QByteArray& bytes) = 0;
    /// The end has come; without it the connection was broken.
    [[nodiscard]] virtual bool isFinished() const = 0;
    /// An error the service has sent within the answer, for the user; often empty.
    [[nodiscard]] virtual QString problem() const = 0;
    /// What there is so far; `unfinished` tells why there is no more.
    [[nodiscard]] virtual ChatMessage answer(Ending unfinished) const = 0;
};

/// Whole lines from bytes that are cut anywhere.
class LineCutter {
public:
    [[nodiscard]] QList<QByteArray> add(const QByteArray& bytes);

private:
    QByteArray rest_{};
};

/// The data of server-sent events, one entry for an event.
class EventCutter {
public:
    [[nodiscard]] QList<QByteArray> add(const QByteArray& bytes);

private:
    LineCutter lines_{};
    QByteArray data_{};
};

} // namespace pongocad::assistant
