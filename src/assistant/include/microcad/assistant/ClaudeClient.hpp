#pragma once

#include <microcad/assistant/ChatProvider.hpp>
#include <microcad/assistant/ClaudeStream.hpp>

#include <QJsonObject>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;

namespace microcad::assistant {

/// Claude through its Messages API.
class ClaudeClient final : public ChatProvider {
    Q_OBJECT

public:
    /// Another address only for tests: the key goes there.
    explicit ClaudeClient(QObject* parent = nullptr, QUrl address = QUrl{QStringLiteral("https://api.anthropic.com/")});
    ~ClaudeClient() override;

    [[nodiscard]] QString id() const override;
    [[nodiscard]] std::span<const ChatModel> models() const override;
    [[nodiscard]] std::span<const ChatEffort> efforts() const override;
    [[nodiscard]] ChatChoice valid(ChatChoice choice) const override;

    void ask(const Conversation& conversation, const ChatChoice& choice, const QString& key) override;
    void stop() override;
    [[nodiscard]] bool isAnswering() const override { return reply_ != nullptr; }
    void checkKey(const QString& key, std::function<void(QString problem)> done) override;

    /// What is sent for the next answer.
    [[nodiscard]] static QJsonObject requestBody(const Conversation& conversation, const ChatChoice& choice);

private:
    [[nodiscard]] QNetworkRequest request(const QString& path, const QString& key) const;
    void readReply();
    void finishReply();
    /// Lets the reply go; nothing more comes from it.
    void dropReply();

    QUrl address_;
    QNetworkAccessManager* network_{nullptr};
    QNetworkReply* reply_{nullptr};
    ClaudeStream stream_{};
};

} // namespace microcad::assistant
