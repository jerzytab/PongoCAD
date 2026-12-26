#pragma once

#include <pongocad/assistant/Conversation.hpp>

#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>
#include <span>
#include <vector>

namespace pongocad::assistant {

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
    QString provider{};
    QString model{};
    QString effort{};

    bool operator==(const ChatChoice&) const = default;
};

/// What the user is told about a service.
struct ProviderInfo {
    QString id;       ///< under which its key and its answers are kept
    QString name;     ///< of its models, e.g. "Claude"
    bool needsKey;
    QString pageName; ///< where keys are made, or the program is got from
    QUrl page;
    const char* note; ///< on keys, payments and data; in English, to be translated
};

/// A service with language models. One answer at a time.
class ChatProvider : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    [[nodiscard]] virtual const ProviderInfo& info() const = 0;
    /// The usual one first. May be empty until refreshModels() has ended.
    [[nodiscard]] virtual std::span<const ChatModel> models() const = 0;
    /// Those the model has, the shortest first; empty when it cannot be chosen.
    [[nodiscard]] virtual std::vector<ChatEffort> efforts(const QString& model) const = 0;
    /// The given choice, with what this provider does not have changed to the usual.
    [[nodiscard]] virtual ChatChoice valid(ChatChoice choice) const = 0;
    /// Whether the model can draw, and see what it has drawn.
    [[nodiscard]] virtual bool usesTools(const QString& /*model*/) const { return true; }
    [[nodiscard]] virtual bool seesPictures(const QString& /*model*/) const { return true; }
    /// Looks for the models again where they can change; ends with modelsChanged().
    virtual void refreshModels() {}

    /// Ends with answered() or failed(), later, unless the provider is gone.
    virtual void ask(const Conversation& conversation, const ChatChoice& choice, const QString& key) = 0;
    /// Ends the answer at once: answered() comes with what there is so far.
    virtual void stop() = 0;
    [[nodiscard]] virtual bool isAnswering() const = 0;

    /// Whether the key works, without a cost: an empty text, or what is wrong.
    virtual void checkKey(const QString& key, std::function<void(QString problem)> done) = 0;

signals:
    void modelsChanged();
    /// The next piece of the answer.
    void textAdded(const QString& text);
    void answered(const pongocad::assistant::ChatMessage& answer);
    /// `soFar` has no text when nothing came before the error.
    void failed(const QString& problem, const pongocad::assistant::ChatMessage& soFar);
};

} // namespace pongocad::assistant
