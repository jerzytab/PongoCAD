#pragma once

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include <optional>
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
    std::vector<ChatMessage> messages{};

    bool operator==(const Conversation&) const = default;

    [[nodiscard]] static Conversation begin(QString instructions);
    void add(ChatMessage message);
    /// The last question and what was answered to it will not be sent again.
    void leaveOutLastQuestion();
    [[nodiscard]] bool endsWithQuestion() const;
};

[[nodiscard]] QJsonObject toJson(const Conversation& conversation);
/// Nothing when it is not a chat this program can read.
[[nodiscard]] std::optional<Conversation> conversationFromJson(const QJsonObject& json);

} // namespace microcad::assistant
