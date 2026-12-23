#pragma once

#include <microcad/assistant/Conversation.hpp>

#include <QObject>
#include <QString>

#include <functional>
#include <span>

namespace microcad::assistant {

struct ChatModel {
    QString id;
    QString name;        ///< for the user
    const char* about;   ///< in English, to be translated
};

/// How long the model thinks before it answers. The names are the ones sent.
struct ChatEffort {
    QString id;
    const char* title; ///< in English, to be translated
};

struct ChatChoice {
    QString model{};
    QString effort{};

    bool operator==(const ChatChoice&) const = default;
};

/// A service with a language model. One answer at a time.
class ChatProvider : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    /// Under which its key and its answers are kept.
    [[nodiscard]] virtual QString id() const = 0;
    /// The usual one first.
    [[nodiscard]] virtual std::span<const ChatModel> models() const = 0;
    [[nodiscard]] virtual std::span<const ChatEffort> efforts() const = 0;
    /// The given choice, with what this provider does not have changed to the usual.
    [[nodiscard]] virtual ChatChoice valid(ChatChoice choice) const = 0;

    /// Ends with answered() or failed(), later, unless the provider is gone.
    virtual void ask(const Conversation& conversation, const ChatChoice& choice, const QString& key) = 0;
    /// Ends the answer at once: answered() comes with what there is so far.
    virtual void stop() = 0;
    [[nodiscard]] virtual bool isAnswering() const = 0;

    /// Whether the key works, without a cost: an empty text, or what is wrong.
    virtual void checkKey(const QString& key, std::function<void(QString problem)> done) = 0;

signals:
    /// The next piece of the answer.
    void textAdded(const QString& text);
    void answered(const microcad::assistant::ChatMessage& answer);
    /// `soFar` has no text when nothing came before the error.
    void failed(const QString& problem, const microcad::assistant::ChatMessage& soFar);
};

} // namespace microcad::assistant
