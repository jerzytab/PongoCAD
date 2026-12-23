#pragma once

#include <microcad/assistant/Usage.hpp>

#include <QByteArray>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include <optional>
#include <functional>
#include <vector>

namespace microcad::assistant {

enum class Author { User, Assistant };

/// How an answer ended.
enum class Ending {
    Complete,
    Stopped,     ///< by the user, or the program was closed
    TooLong,     ///< cut off at the limit of the model
    Refused,     ///< by the safety rules of the provider
    Interrupted, ///< by an error on the way
};

/// Something the program can do for the model.
struct ToolSpec {
    QString name{};
    QString description{};
    QJsonObject parameters{}; ///< JSON Schema, only what all the providers know

    bool operator==(const ToolSpec&) const = default;
};

/// The model asks for it to be done.
struct ToolCall {
    QString id{};
    QString name{};
    QJsonObject arguments{};

    bool operator==(const ToolCall&) const = default;
};

struct ToolResult {
    QString id{}; ///< of the call
    QString name{};
    QString text{};
    bool failed{false};
    QByteArray picture{}; ///< a PNG file; often none

    bool operator==(const ToolResult&) const = default;
};

/// Given by the user along with a question.
struct ChatPicture {
    QByteArray data{}; ///< a file
    QString type{};    ///< image/png or image/jpeg

    bool operator==(const ChatPicture&) const = default;
};

struct ChatMessage {
    Author author{Author::User};
    QString text{};
    /// The answer as its provider sent it. It wants its own answers back
    /// unchanged, with parts that are not shown to the user.
    QJsonArray blocks{};
    QString provider{}; ///< whose the blocks are
    QString model{};    ///< that answered
    Ending ending{Ending::Complete};
    /// Shown, but not sent any more: a refused question would only be refused again.
    bool leftOut{false};
    /// Of an answer that is complete; the results follow in the next message.
    std::vector<ToolCall> calls{};
    std::vector<ToolResult> results{}; ///< the program answers, not the user
    QString context{}; ///< sent with a question, but not shown
    std::vector<ChatPicture> pictures{};
    /// Of the answer; with a question: of answers to it that brought nothing.
    ChatUsage usage{};

    bool operator==(const ChatMessage&) const = default;
};

/// A chat. Only added to: providers check that what they are sent is what
/// they answered before.
struct Conversation {
    QString id{};
    QString title{};
    QDateTime changed{};
    /// What the assistant is told about the program; fixed when the chat begins.
    QString instructions{};
    std::vector<ToolSpec> tools{}; ///< fixed too
    std::vector<ChatMessage> messages{};

    bool operator==(const Conversation&) const = default;

    [[nodiscard]] static Conversation begin(QString instructions, std::vector<ToolSpec> tools = {});
    void add(ChatMessage message);
    /// The last question and what was answered to it will not be sent again.
    void leaveOutLastQuestion();
    [[nodiscard]] bool endsWithQuestion() const;
    /// Of the whole chat, also of what is not sent any more.
    [[nodiscard]] ChatUsage usage() const;
    /// From the last question before this message up to it: one answer often takes many steps.
    [[nodiscard]] ChatUsage usageSinceQuestion(std::size_t message) const;
};

/// The question with its context.
[[nodiscard]] QString sentText(const ChatMessage& message);

/// How pictures are written; without one they go into the JSON itself.
using WritePicture = std::function<QString(const QByteArray& picture)>;
using ReadPicture = std::function<QByteArray(const QString& written)>;
[[nodiscard]] QJsonObject toJson(const Conversation& conversation, const WritePicture& write = {});
/// Nothing when it is not a chat this program can read.
[[nodiscard]] std::optional<Conversation> conversationFromJson(const QJsonObject& json, const ReadPicture& read = {});

} // namespace microcad::assistant
