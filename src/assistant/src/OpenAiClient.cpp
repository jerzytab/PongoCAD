#include <microcad/assistant/OpenAiClient.hpp>

#include "Calls.hpp"
#include "Efforts.hpp"
#include "Faults.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkRequest>

#include <array>
#include <utility>

namespace microcad::assistant {

namespace {

const QString kOpenAi = QStringLiteral("openai");
const QString kCallId = QStringLiteral("call_id");

const std::array<ChatModel, 4>& allModels() {
    static const std::array<ChatModel, 4> kModels{{
        {QStringLiteral("gpt-6.2-sol"), QStringLiteral("GPT-6.2 Sol"), "Good for most questions"},
        {QStringLiteral("gpt-6.1-terra"), QStringLiteral("GPT-6.1 Terra"), "Faster and cheaper than Sol"},
        {QStringLiteral("gpt-6-luna"), QStringLiteral("GPT-6 Luna"), "The cheapest and the fastest"},
        {QStringLiteral("gpt-6.3-astra"), QStringLiteral("GPT-6.3 Astra"), "The most capable and the most expensive"},
    }};
    return kModels;
}

QString typeOf(const QJsonObject& some) { return some.value(QStringLiteral("type")).toString(); }

/// `error` as it is in a refusal, in an event and in a failed answer.
QString explainError(int status, const QJsonObject& error) {
    const auto code = error.value(QStringLiteral("code")).toString();
    const auto message = error.value(QStringLiteral("message")).toString();
    static const std::array kFaults{
        std::pair{"invalid_api_key", Fault::Key},
        std::pair{"credit_balance_exhausted", Fault::Billing},
        std::pair{"insufficient_quota", Fault::Billing},
        std::pair{"organization_spend_limit_exceeded", Fault::SpendingLimit},
        std::pair{"project_spend_limit_exceeded", Fault::SpendingLimit},
        std::pair{"api_key_spend_limit_exceeded", Fault::SpendingLimit},
        std::pair{"organization_usage_limit_exceeded", Fault::SpendingLimit},
        std::pair{"model_not_found", Fault::NoModel},
        std::pair{"context_length_exceeded", Fault::TooLong},
        std::pair{"rate_limit_exceeded", Fault::TooMany},
        std::pair{"slow_down", Fault::TooMany},
        std::pair{"server_error", Fault::Overloaded},
        std::pair{"server_is_overloaded", Fault::Overloaded},
    };
    for (const auto& [name, fault] : kFaults) {
        if (code == QLatin1String{name}) {
            return explain(fault, message);
        }
    }
    if (typeOf(error) == QStringLiteral("insufficient_quota")) {
        return explain(Fault::Billing);
    }
    switch (status) {
        case 401:
            return explain(Fault::Key);
        case 403:
            return explain(Fault::NotAllowed, message);
        case 404:
            return explain(Fault::NoModel);
        case 429:
            return explain(Fault::TooMany, message);
        default:
            return explain(status >= 500 ? Fault::Overloaded : Fault::Other, message);
    }
}

class OpenAiReader final : public AnswerReader {
public:
    explicit OpenAiReader(QString model) : model_{std::move(model)} {}

    QString read(const QByteArray& bytes) override {
        QString added;
        for (const auto& data : events_.add(bytes)) {
            added += readEvent(QJsonDocument::fromJson(data).object());
        }
        text_ += added;
        return added;
    }

    [[nodiscard]] bool isFinished() const override { return finished_; }
    [[nodiscard]] QString problem() const override { return problem_; }

    [[nodiscard]] ChatMessage answer(Ending unfinished) const override {
        ChatMessage out{.author = Author::Assistant, .text = text_, .model = model_};
        out.ending = finished_ ? ending_ : unfinished;
        out.usage = usageOf(model_, count_);
        if (out.ending == Ending::Complete) {
            out.blocks = items_; // a part of an answer goes back as plain text
            out.calls = calls_;
        }
        return out;
    }

private:
    [[nodiscard]] static TokenCount countOf(const QJsonObject& usage) {
        const auto details = usage.value(QStringLiteral("input_tokens_details")).toObject();
        const auto cached = details.value(QStringLiteral("cached_tokens")).toInteger();
        const auto written = details.value(QStringLiteral("cache_write_tokens")).toInteger();
        const auto all = usage.value(QStringLiteral("input_tokens")).toInteger();
        return {all - cached - written, cached, written, usage.value(QStringLiteral("output_tokens")).toInteger()};
    }

    QString readEvent(const QJsonObject& event) {
        const auto type = typeOf(event);
        const auto response = event.value(QStringLiteral("response")).toObject();
        if (const auto usage = response.value(QStringLiteral("usage")).toObject(); !usage.isEmpty()) {
            count_ = countOf(usage);
        }
        if (type == QStringLiteral("response.output_text.delta") || type == QStringLiteral("response.refusal.delta")) {
            return event.value(QStringLiteral("delta")).toString(); // a refusal is in words here
        }
        if (type == QStringLiteral("response.output_item.done")) {
            const auto item = event.value(QStringLiteral("item")).toObject();
            items_.append(item);
            if (typeOf(item) == QStringLiteral("function_call")) {
                calls_.push_back({
                    item.value(kCallId).toString(), item.value(QStringLiteral("name")).toString(),
                    QJsonDocument::fromJson(item.value(QStringLiteral("arguments")).toString().toUtf8()).object()
                });
            }
        } else if (type == QStringLiteral("response.completed")) {
            finished_ = true;
        } else if (type == QStringLiteral("response.incomplete")) {
            readIncomplete(response.value(QStringLiteral("incomplete_details")).toObject().value(QStringLiteral("reason")).toString());
        } else if (type == QStringLiteral("response.failed")) {
            problem_ = explainError(0, response.value(QStringLiteral("error")).toObject());
        } else if (type == QStringLiteral("error")) {
            const auto inner = event.value(QStringLiteral("error"));
            problem_ = explainError(0, inner.isObject() ? inner.toObject() : event);
        }
        return {}; // others are new and may be passed over
    }

    void readIncomplete(const QString& reason) {
        if (reason == QStringLiteral("content_filter")) {
            finished_ = true;
            ending_ = Ending::Refused;
        } else if (reason == QStringLiteral("max_output_tokens")) {
            finished_ = true;
            ending_ = Ending::TooLong;
        } else {
            problem_ = explain(Fault::Overloaded);
        }
    }

    EventCutter events_{};
    QString model_;
    QJsonArray items_{};
    std::vector<ToolCall> calls_{};
    QString text_{};
    QString problem_{};
    TokenCount count_{};
    Ending ending_{Ending::Complete};
    bool finished_{false};
};

QJsonValue outputOf(const ToolResult& result) {
    const auto text = result.failed ? QStringLiteral("Error: ") + result.text : result.text;
    if (result.picture.isEmpty()) {
        return text;
    }
    return QJsonArray{
        QJsonObject{{QStringLiteral("type"), QStringLiteral("input_text")}, {QStringLiteral("text"), text}},
        QJsonObject{
            {QStringLiteral("type"), QStringLiteral("input_image")},
            {QStringLiteral("image_url"), QStringLiteral("data:image/png;base64,") + pictureText(result.picture)},
        },
    };
}

QJsonArray contentWithPictures(const ChatMessage& message) {
    QJsonArray out;
    for (const auto& picture : message.pictures) {
        out.append(QJsonObject{
            {QStringLiteral("type"), QStringLiteral("input_image")},
            {QStringLiteral("image_url"), QStringLiteral("data:%1;base64,").arg(picture.type) + pictureText(picture.data)},
            {QStringLiteral("detail"), QStringLiteral("high")}, // dimensions are written small
        });
    }
    if (const auto text = sentText(message); !text.trimmed().isEmpty()) {
        out.append(QJsonObject{{QStringLiteral("type"), QStringLiteral("input_text")}, {QStringLiteral("text"), text}});
    }
    return out;
}

void addResults(QJsonArray& input, const ChatMessage& message) {
    for (const auto& result : message.results) {
        input.append(QJsonObject{
            {QStringLiteral("type"), QStringLiteral("function_call_output")}, {kCallId, result.id}, {QStringLiteral("output"), outputOf(result)}
        });
    }
}

QJsonArray toolsOf(const Conversation& conversation) {
    QJsonArray out;
    for (const auto& tool : conversation.tools) {
        out.append(QJsonObject{
            {QStringLiteral("type"), QStringLiteral("function")},
            {QStringLiteral("name"), tool.name},
            {QStringLiteral("description"), tool.description},
            {QStringLiteral("parameters"), tool.parameters},
            {QStringLiteral("strict"), false}, // it would want every property each time
        });
    }
    return out;
}

void addMessage(QJsonArray& input, const ChatMessage& message) {
    addResults(input, message);
    if (message.provider == kOpenAi && !message.blocks.isEmpty()) {
        for (const auto& item : message.blocks) {
            input.append(item); // the thinking too, which only the service can read
        }
        return;
    }
    if (!message.pictures.empty()) {
        input.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("user")}, {QStringLiteral("content"), contentWithPictures(message)}});
    } else if (const auto text = sentText(message); !text.isEmpty()) {
        input.append(QJsonObject{
            {QStringLiteral("role"), message.author == Author::User ? QStringLiteral("user") : QStringLiteral("assistant")},
            {QStringLiteral("content"), text},
        });
    }
    for (const auto& call : message.calls) {
        input.append(QJsonObject{
            {QStringLiteral("type"), QStringLiteral("function_call")},
            {kCallId, call.id},
            {QStringLiteral("name"), call.name},
            {QStringLiteral("arguments"), compactText(call.arguments)},
        });
    }
}

} // namespace

OpenAiClient::OpenAiClient(QObject* parent, QUrl address) : WebProvider{std::move(address), parent} {}

const ProviderInfo& OpenAiClient::info() const {
    static const ProviderInfo kInfo{
        kOpenAi,
        QStringLiteral("OpenAI"),
        true,
        QStringLiteral("OpenAI Platform"),
        QUrl{QStringLiteral("https://platform.openai.com/settings/organization/api-keys")},
        "GPT models are made by OpenAI. You create the key in OpenAI Platform. "
        "It is an account separate from the ChatGPT subscription and needs its own credit.",
    };
    return kInfo;
}

std::span<const ChatModel> OpenAiClient::models() const { return allModels(); }

std::vector<ChatEffort> OpenAiClient::efforts(const QString& /*model*/) const {
    return effortsNamed({"low", "medium", "high", "xhigh", "max"});
}

ChatChoice OpenAiClient::valid(ChatChoice choice) const { return validFrom(*this, std::move(choice), QStringLiteral("medium")); }

QJsonObject OpenAiClient::requestBody(const Conversation& conversation, const ChatChoice& choice) {
    QJsonArray input;
    for (const auto& message : conversation.messages) {
        if (!message.leftOut) {
            addMessage(input, message);
        }
    }
    QJsonObject body{
        {QStringLiteral("model"), choice.model},
        {QStringLiteral("instructions"), conversation.instructions},
        {QStringLiteral("input"), input},
        {QStringLiteral("reasoning"), QJsonObject{{QStringLiteral("effort"), choice.effort}}},
        {QStringLiteral("stream"), true},
        // Otherwise the service keeps the answers for a month.
        {QStringLiteral("store"), false},
    };
    if (!conversation.tools.empty()) {
        body.insert(QStringLiteral("tools"), toolsOf(conversation));
    }
    return body;
}

WebProvider::Question OpenAiClient::questionFor(const Conversation& conversation, const ChatChoice& choice) const {
    return {QStringLiteral("v1/responses"), requestBody(conversation, choice)};
}

std::unique_ptr<AnswerReader> OpenAiClient::readerFor(const ChatChoice& choice) const { return std::make_unique<OpenAiReader>(choice.model); }

void OpenAiClient::authorize(QNetworkRequest& request, const QString& key) const {
    request.setRawHeader("Authorization", "Bearer " + key.toUtf8());
}

QString OpenAiClient::checkPath() const { return QStringLiteral("v1/models?limit=1"); }

QString OpenAiClient::explainRefusal(int status, const QJsonObject& body) const {
    return explainError(status, body.value(QStringLiteral("error")).toObject());
}

} // namespace microcad::assistant
