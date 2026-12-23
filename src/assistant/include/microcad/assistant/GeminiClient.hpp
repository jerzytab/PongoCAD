#pragma once

#include <microcad/assistant/WebProvider.hpp>

namespace microcad::assistant {

/// The models of Google through the Gemini API.
class GeminiClient final : public WebProvider {
    Q_OBJECT

public:
    /// Another address only for tests: the key goes there.
    explicit GeminiClient(QObject* parent = nullptr, QUrl address = QUrl{QStringLiteral("https://generativelanguage.googleapis.com/")});

    [[nodiscard]] const ProviderInfo& info() const override;
    [[nodiscard]] std::span<const ChatModel> models() const override;
    [[nodiscard]] std::vector<ChatEffort> efforts(const QString& model) const override;
    [[nodiscard]] ChatChoice valid(ChatChoice choice) const override;

    /// What is sent for the next answer.
    [[nodiscard]] static QJsonObject requestBody(const Conversation& conversation, const ChatChoice& choice);

protected:
    [[nodiscard]] Question questionFor(const Conversation& conversation, const ChatChoice& choice) const override;
    [[nodiscard]] std::unique_ptr<AnswerReader> readerFor(const ChatChoice& choice) const override;
    void authorize(QNetworkRequest& request, const QString& key) const override;
    [[nodiscard]] QString checkPath() const override;
    [[nodiscard]] QString explainRefusal(int status, const QJsonObject& body) const override;
};

} // namespace microcad::assistant
