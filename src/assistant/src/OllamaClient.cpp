#include <pongocad/assistant/OllamaClient.hpp>

#include "Calls.hpp"
#include "Faults.hpp"
#include "Said.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <algorithm>
#include <utility>

namespace pongocad::assistant {

namespace {

/// Of the whole chat. The usual 4096 is hardly more than the instructions;
/// more takes more memory.
constexpr int kContextTokens = 8192;
constexpr int kDrawingTokens = 16384; ///< the tools and what they answer take a lot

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
            const auto message = piece.value(QStringLiteral("message")).toObject();
            added += message.value(QStringLiteral("content")).toString();
            thinking_ += message.value(QStringLiteral("thinking")).toString();
            for (const auto& call : message.value(QStringLiteral("tool_calls")).toArray()) {
                const auto function = call[QStringLiteral("function")];
                calls_.push_back({makeCallId(), function[QStringLiteral("name")].toString(), function[QStringLiteral("arguments")].toObject()});
            }
            if (piece.value(QStringLiteral("done")).toBool()) {
                finished_ = true;
                usage_ = {piece.value(QStringLiteral("prompt_eval_count")).toInteger(), piece.value(QStringLiteral("eval_count")).toInteger(), {}};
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
        out.usage = usage_;
        if (out.ending == Ending::Complete && !calls_.empty()) {
            out.calls = calls_;
            out.blocks = {QJsonObject{{QStringLiteral("thinking"), thinking_}}};
        }
        return out;
    }

private:
    LineCutter lines_{};
    QString model_;
    QString text_{};
    QString thinking_{};
    std::vector<ToolCall> calls_{};
    QString problem_{};
    ChatUsage usage_{}; ///< the computer of the user costs nothing here
    bool finished_{false};
    bool cut_{false};
};

const char* aboutModel(bool remote, bool draws) {
    if (remote) {
        return draws ? "Works on the servers of Ollama" : "Works on the servers of Ollama, cannot draw";
    }
    return draws ? "Works on this computer" : "Works on this computer, cannot draw";
}

QJsonObject messageOf(const QString& role, const QString& text) {
    return {{QStringLiteral("role"), role}, {QStringLiteral("content"), text}};
}

QJsonObject answerMessage(const ChatMessage& message, bool withCalls) {
    auto out = messageOf(QStringLiteral("assistant"), message.text);
    if (withCalls && !message.calls.empty()) {
        QJsonArray calls;
        for (const auto& call : message.calls) {
            calls.append(QJsonObject{
                {QStringLiteral("function"), QJsonObject{{QStringLiteral("name"), call.name}, {QStringLiteral("arguments"), call.arguments}}}
            });
        }
        out.insert(QStringLiteral("tool_calls"), calls);
        if (const auto thinking = message.blocks.at(0)[QStringLiteral("thinking")]; message.provider == QStringLiteral("ollama") && thinking.isString()) {
            out.insert(QStringLiteral("thinking"), thinking);
        }
    }
    return out;
}

void addResults(QJsonArray& messages, const ChatMessage& message, bool pictures) {
    for (const auto& result : message.results) {
        auto one = messageOf(QStringLiteral("tool"), result.failed ? QStringLiteral("Error: ") + result.text : result.text);
        one.insert(QStringLiteral("tool_name"), result.name);
        messages.append(one);
        if (pictures && !result.picture.isEmpty()) {
            auto seen = messageOf(QStringLiteral("user"), QStringLiteral("(The picture asked for, from the program.)"));
            seen.insert(QStringLiteral("images"), QJsonArray{pictureText(result.picture)});
            messages.append(seen);
        }
    }
}

QJsonObject questionMessage(const ChatMessage& question, bool draws, bool pictures) {
    auto out = messageOf(QStringLiteral("user"), draws ? sentText(question) : question.text);
    if (question.pictures.empty()) {
        return out;
    }
    if (!pictures) { // it was asked with another model
        out.insert(QStringLiteral("content"), out.value(QStringLiteral("content")).toString() + QStringLiteral("\n(There was a picture here, which you cannot see.)"));
        return out;
    }
    QJsonArray images;
    for (const auto& picture : question.pictures) {
        images.append(pictureText(picture.data));
    }
    out.insert(QStringLiteral("images"), images);
    return out;
}

QJsonArray toolsOf(const Conversation& conversation) {
    QJsonArray out;
    for (const auto& tool : conversation.tools) {
        const QJsonObject function{
            {QStringLiteral("name"), tool.name}, {QStringLiteral("description"), tool.description}, {QStringLiteral("parameters"), tool.parameters}
        };
        out.append(QJsonObject{{QStringLiteral("type"), QStringLiteral("function")}, {QStringLiteral("function"), function}});
    }
    return out;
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

OllamaClient::Skills OllamaClient::skillsOf(const QString& model) const {
    const auto found = skills_.find(model);
    return found != skills_.end() ? found->second : Skills{};
}

void OllamaClient::refreshModels() {
    if (unknown_ > 0) {
        return; // it is being done
    }
    unknown_ = 1;
    request(QStringLiteral("api/tags"), {}, {}, [this](QNetworkReply& reply) {
        unknown_ = 0;
        readModels(QJsonDocument::fromJson(reply.readAll()).object());
    });
}

void OllamaClient::readModels(const QJsonObject& listed) {
    const auto entries = listed.value(QStringLiteral("models")).toArray();
    found_.clear();
    unknown_ = static_cast<int>(entries.size());
    if (unknown_ == 0) {
        models_.clear();
        emit modelsChanged();
    }
    for (const auto& entry : entries) {
        readSkills(entry[QStringLiteral("name")].toString(), !entry[QStringLiteral("remote_host")].toString().isEmpty());
    }
}

void OllamaClient::readSkills(const QString& model, bool remote) {
    request(QStringLiteral("api/show"), {{QStringLiteral("model"), model}}, {}, [this, model, remote](QNetworkReply& reply) {
        const auto skills = QJsonDocument::fromJson(reply.readAll()).object().value(QStringLiteral("capabilities")).toArray();
        const Skills its{skills.contains(QStringLiteral("tools")), skills.contains(QStringLiteral("vision"))};
        if (skills.isEmpty() || skills.contains(QStringLiteral("completion"))) { // others only compare texts
            skills_[model] = its;
            found_.push_back({model, model, aboutModel(remote, its.tools)});
        }
        if (--unknown_ == 0) {
            std::ranges::sort(found_, {}, &ChatModel::id);
            models_ = std::move(found_);
            emit modelsChanged();
        }
    });
}

QJsonObject OllamaClient::requestBody(const Conversation& conversation, const ChatChoice& choice, const Skills& skills) {
    const bool draws = skills.tools && !conversation.tools.empty();
    auto instructions = conversation.instructions;
    if (!draws && !conversation.tools.empty()) {
        instructions += QStringLiteral("\n\nNow you have no tools: you can neither see nor change the drawing. Say so when asked to draw.");
    }
    QJsonArray messages{messageOf(QStringLiteral("system"), instructions)};
    for (const auto& one : conversation.messages) {
        if (one.leftOut) {
            continue;
        }
        if (draws) {
            addResults(messages, one, skills.pictures);
        }
        if (one.author == Author::Assistant && (!one.text.isEmpty() || (draws && !one.calls.empty()))) {
            messages.append(answerMessage(one, draws));
        } else if (one.author == Author::User && (!one.text.isEmpty() || !one.pictures.empty())) {
            messages.append(questionMessage(one, draws, skills.pictures));
        }
    }
    QJsonObject body{
        {QStringLiteral("model"), choice.model},
        {QStringLiteral("messages"), messages},
        {QStringLiteral("stream"), true},
        {QStringLiteral("options"), QJsonObject{{QStringLiteral("num_ctx"), draws ? kDrawingTokens : kContextTokens}}},
    };
    if (draws) {
        body.insert(QStringLiteral("tools"), toolsOf(conversation));
    }
    return body;
}

WebProvider::Question OllamaClient::questionFor(const Conversation& conversation, const ChatChoice& choice) const {
    return {QStringLiteral("api/chat"), requestBody(conversation, choice, skillsOf(choice.model))};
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

} // namespace pongocad::assistant
