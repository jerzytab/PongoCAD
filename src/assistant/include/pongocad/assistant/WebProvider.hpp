#pragma once

#include <pongocad/assistant/AnswerReader.hpp>
#include <pongocad/assistant/ChatProvider.hpp>

#include <QJsonObject>
#include <QUrl>

#include <memory>

class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;

namespace pongocad::assistant {

/// What the services have in common: a question is posted, and the answer
/// comes in pieces over the same connection.
class WebProvider : public ChatProvider {
    Q_OBJECT

public:
    /// The key goes to the address, so it must be encrypted or on this computer.
    WebProvider(QUrl address, QObject* parent);
    ~WebProvider() override;

    void ask(const Conversation& conversation, const ChatChoice& choice, const QString& key) final;
    void stop() final;
    [[nodiscard]] bool isAnswering() const final { return reply_ != nullptr; }
    void checkKey(const QString& key, std::function<void(QString problem)> done) final;

protected:
    struct Question {
        QString path;
        QJsonObject body;
    };

    [[nodiscard]] virtual Question questionFor(const Conversation& conversation, const ChatChoice& choice) const = 0;
    [[nodiscard]] virtual std::unique_ptr<AnswerReader> readerFor(const ChatChoice& choice) const = 0;
    /// The headers of the service, with the key.
    virtual void authorize(QNetworkRequest& request, const QString& key) const = 0;
    /// Something that is free and needs a key.
    [[nodiscard]] virtual QString checkPath() const = 0;
    /// What an error of the service means, for the user.
    [[nodiscard]] virtual QString explainRefusal(int status, const QJsonObject& body) const = 0;
    [[nodiscard]] virtual QString explainFailure(const QNetworkReply& reply) const;

    /// Asks for something small, with a body when there is one to send.
    void request(const QString& path, const QJsonObject& body, const QString& key, std::function<void(QNetworkReply& reply)> done);

private:
    [[nodiscard]] QNetworkRequest requestFor(const QString& path, const QString& key) const;
    [[nodiscard]] QString explainReply(QNetworkReply& reply) const;
    void readReply();
    void finishReply();
    /// Lets the reply go; nothing more comes from it.
    void dropReply();
    [[nodiscard]] ChatMessage signedAnswer(Ending unfinished) const;

    QUrl address_;
    QNetworkAccessManager* network_{nullptr};
    QNetworkReply* reply_{nullptr};
    std::unique_ptr<AnswerReader> reader_{};
};

/// The choice with a model and an effort that the provider has. `usualEffort`
/// is one that all its models have.
[[nodiscard]] ChatChoice validFrom(const ChatProvider& provider, ChatChoice choice, const QString& usualEffort);

} // namespace pongocad::assistant
