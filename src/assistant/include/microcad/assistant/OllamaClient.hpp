#pragma once

#include <microcad/assistant/WebProvider.hpp>

#include <vector>

namespace microcad::assistant {

/// The models that Ollama has on this computer.
class OllamaClient final : public WebProvider {
    Q_OBJECT

public:
    explicit OllamaClient(QObject* parent = nullptr, QUrl address = QUrl{QStringLiteral("http://127.0.0.1:11434/")});

    [[nodiscard]] const ProviderInfo& info() const override;
    [[nodiscard]] std::span<const ChatModel> models() const override { return models_; }
    /// None: which of them think, and how, is up to each model.
    [[nodiscard]] std::vector<ChatEffort> efforts(const QString& model) const override;
    [[nodiscard]] ChatChoice valid(ChatChoice choice) const override;
    void refreshModels() override;

    /// What is sent for the next answer.
    [[nodiscard]] static QJsonObject requestBody(const Conversation& conversation, const ChatChoice& choice);

protected:
    [[nodiscard]] Question questionFor(const Conversation& conversation, const ChatChoice& choice) const override;
    [[nodiscard]] std::unique_ptr<AnswerReader> readerFor(const ChatChoice& choice) const override;
    void authorize(QNetworkRequest& request, const QString& key) const override;
    [[nodiscard]] QString checkPath() const override;
    [[nodiscard]] QString explainRefusal(int status, const QJsonObject& body) const override;
    [[nodiscard]] QString explainFailure(const QNetworkReply& reply) const override;

private:
    std::vector<ChatModel> models_{};
};

} // namespace microcad::assistant
