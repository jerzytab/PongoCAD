#pragma once

#include <pongocad/assistant/WebProvider.hpp>

#include <map>
#include <vector>

namespace pongocad::assistant {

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
    [[nodiscard]] bool usesTools(const QString& model) const override { return skillsOf(model).tools; }
    [[nodiscard]] bool seesPictures(const QString& model) const override { return skillsOf(model).pictures; }
    void refreshModels() override;

    struct Skills {
        bool tools{false};
        bool pictures{false};
    };

    /// What is sent for the next answer.
    [[nodiscard]] static QJsonObject requestBody(const Conversation& conversation, const ChatChoice& choice, const Skills& skills);

protected:
    [[nodiscard]] Question questionFor(const Conversation& conversation, const ChatChoice& choice) const override;
    [[nodiscard]] std::unique_ptr<AnswerReader> readerFor(const ChatChoice& choice) const override;
    void authorize(QNetworkRequest& request, const QString& key) const override;
    [[nodiscard]] QString checkPath() const override;
    [[nodiscard]] QString explainRefusal(int status, const QJsonObject& body) const override;
    [[nodiscard]] QString explainFailure(const QNetworkReply& reply) const override;

private:
    [[nodiscard]] Skills skillsOf(const QString& model) const;
    void readModels(const QJsonObject& listed);
    /// Asks what a model can do; the last one tells about them all.
    void readSkills(const QString& model, bool remote);

    std::vector<ChatModel> models_{};
    std::vector<ChatModel> found_{}; ///< until all of them are known
    std::map<QString, Skills> skills_{};
    int unknown_{0};
};

} // namespace pongocad::assistant
