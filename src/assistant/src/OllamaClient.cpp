#include <microcad/assistant/OllamaClient.hpp>

#include "Faults.hpp"
#include "Said.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <utility>

namespace microcad::assistant {

namespace {

/// Of the whole chat. The usual 4096 is hardly more than the instructions;
/// more takes more memory.
constexpr int kContextTokens = 8192;

/// A line of JSON for each piece.
class OllamaReader final : public AnswerReader {
public:
    explicit OllamaReader(QString model) : model_{std::move(model)} {}

    QString read(const QByteArray& bytes) override {
        QString added;
        for (const auto& line : lines_.add(bytes)) {
            const auto piece = QJsonDocument::fromJson(line).object();
            if (piece.contains(QStringLiteral("error"))) {
                problem_ = explain(Fault::Other, piece.value(QStringLiteral("error")).toString());
            }
            added += piece.value(QStringLiteral("message")).toObject().value(QStringLiteral("content")).toString();
            if (piece.value(QStringLiteral("done")).toBool()) {
                finished_ = true;
                cut_ = piece.value(QStringLiteral("done_reason")).toString() == QStringLiteral("length");
            }
        }
        text_ += added;
        return added;
    }

    [[nodiscard]] bool isFinished() const override { return finished_; }
    [[nodiscard]] QString problem() const override { return problem_; }

    [[nodiscard]] ChatMessage answer(Ending unfinished) const override {
        ChatMessage out{.author = Author::Assistant, .text = text_, .model = model_};
        out.ending = !finished_ ? unfinished : cut_ ? Ending::TooLong : Ending::Complete;
        return out;
    }

private:
    LineCutter lines_{};
    QString model_;
    QString text_{};
    QString problem_{};
    bool finished_{false};
    bool cut_{false};
};

/// Such models only compare texts.
bool canChat(const QJsonObject& model) {
    return !model.value(QStringLiteral("details")).toObject().value(QStringLiteral("family")).toString().contains(QStringLiteral("bert"));
}

} // namespace

OllamaClient::OllamaClient(QObject* parent, QUrl address) : WebProvider{std::move(address), parent} {}

const ProviderInfo& OllamaClient::info() const {
    static const ProviderInfo kInfo{
        QStringLiteral("ollama"),
        QStringLiteral("Ollama"),
        false,
        QStringLiteral("ollama.com"),
        QUrl{QStringLiteral("https://ollama.com/download")},
        "Ollama is a free program that runs language models on this computer, without a key and without sending the chat anywhere. "
        "It needs a lot of memory, and small models make more mistakes. Models marked as working on the servers of Ollama do send the chat there.",
    };
    return kInfo;
}

std::vector<ChatEffort> OllamaClient::efforts(const QString& /*model*/) const { return {}; }

ChatChoice OllamaClient::valid(ChatChoice choice) const { return validFrom(*this, std::move(choice), {}); }

void OllamaClient::refreshModels() {
    get(QStringLiteral("api/tags"), {}, [this](QNetworkReply& reply) {
        models_.clear();
        for (const auto& entry : QJsonDocument::fromJson(reply.readAll()).object().value(QStringLiteral("models")).toArray()) {
            const auto model = entry.toObject();
            const auto name = model.value(QStringLiteral("name")).toString();
            if (!name.isEmpty() && canChat(model)) {
                const bool remote = !model.value(QStringLiteral("remote_host")).toString().isEmpty();
                models_.push_back({name, name, remote ? "Works on the servers of Ollama" : "Works on this computer"});
            }
        }
        emit modelsChanged();
    });
}

QJsonObject OllamaClient::requestBody(const Conversation& conversation, const ChatChoice& choice) {
    const auto message = [](const QString& role, const QString& text) {
        return QJsonObject{{QStringLiteral("role"), role}, {QStringLiteral("content"), text}};
    };
    QJsonArray messages{message(QStringLiteral("system"), conversation.instructions)};
    for (const auto& one : conversation.messages) {
        if (!one.leftOut && !one.text.isEmpty()) {
            messages.append(message(one.author == Author::User ? QStringLiteral("user") : QStringLiteral("assistant"), one.text));
        }
    }
    return {
        {QStringLiteral("model"), choice.model},
        {QStringLiteral("messages"), messages},
        {QStringLiteral("stream"), true},
        {QStringLiteral("options"), QJsonObject{{QStringLiteral("num_ctx"), kContextTokens}}},
    };
}

WebProvider::Question OllamaClient::questionFor(const Conversation& conversation, const ChatChoice& choice) const {
    return {QStringLiteral("api/chat"), requestBody(conversation, choice)};
}

std::unique_ptr<AnswerReader> OllamaClient::readerFor(const ChatChoice& choice) const { return std::make_unique<OllamaReader>(choice.model); }

void OllamaClient::authorize(QNetworkRequest& /*request*/, const QString& /*key*/) const {}

QString OllamaClient::checkPath() const { return QStringLiteral("api/tags"); }

QString OllamaClient::explainRefusal(int status, const QJsonObject& body) const {
    return status == 404 ? said("Ollama no longer has this model. Choose another one.")
                         : explain(Fault::Other, body.value(QStringLiteral("error")).toString());
}

QString OllamaClient::explainFailure(const QNetworkReply& reply) const {
    return reply.error() == QNetworkReply::ConnectionRefusedError ? said("Ollama is not running on this computer. Start it and try again.")
                                                                  : WebProvider::explainFailure(reply);
}

} // namespace microcad::assistant
