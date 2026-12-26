#include <pongocad/assistant/GeminiClient.hpp>

#include "Calls.hpp"
#include "Efforts.hpp"
#include "Faults.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkRequest>

#include <algorithm>
#include <array>
#include <utility>

namespace pongocad::assistant {

namespace {

const QString kGemini = QStringLiteral("gemini");
const QString kText = QStringLiteral("text");
const QString kCall = QStringLiteral("functionCall");

const std::array<ChatModel, 6>& allModels() {
    static const std::array<ChatModel, 6> kModels{{
        {QStringLiteral("gemini-helium"), QStringLiteral("Gemini Helium"), "Fast and capable, with a free limit"},
        {QStringLiteral("gemini-4-hydrogen"), QStringLiteral("Gemini Hydrogen"), "For everyday questions, with a free limit"},
        {QStringLiteral("gemini-3.8-flash"), QStringLiteral("Gemini 3.8 Flash"), "The previous generation, with a free limit"},
        {QStringLiteral("gemini-3.5-flash-lite"), QStringLiteral("Gemini 3.5 Flash-Lite"), "The cheapest Gemini, with a free limit"},
        {QStringLiteral("gemini-4-neon"), QStringLiteral("Gemini Neon"), "More capable, only paid"},
        {QStringLiteral("gemini-4-carbon"), QStringLiteral("Gemini Carbon"), "The most capable Gemini, only paid"},
    }};
    return kModels;
}

QString explainError(int status, const QJsonObject& body) {
    const auto error = body.value(QStringLiteral("error")).toObject();
    const auto message = error.value(QStringLiteral("message")).toString();
    for (const auto& detail : error.value(QStringLiteral("details")).toArray()) {
        if (detail.toObject().value(QStringLiteral("reason")).toString() == QStringLiteral("API_KEY_INVALID")) {
            return explain(Fault::Key); // comes as an ordinary bad request
        }
    }
    switch (status != 200 ? status : error.value(QStringLiteral("code")).toInt()) {
        case 401:
            return explain(Fault::Key);
        case 402:
            return explain(Fault::Billing);
        case 403:
            return explain(Fault::NotAllowed, message);
        case 404:
            return explain(Fault::NoModel);
        case 429:
            return explain(Fault::TooMany, message);
        case 500:
        case 503:
        case 504:
            return explain(Fault::Overloaded);
        default:
            return explain(Fault::Other, message);
    }
}

class GeminiReader final : public AnswerReader {
public:
    explicit GeminiReader(QString model) : model_{std::move(model)} {}

    QString read(const QByteArray& bytes) override {
        QString added;
        for (const auto& data : events_.add(bytes)) {
            added += readChunk(QJsonDocument::fromJson(data).object());
        }
        return added;
    }

    [[nodiscard]] bool isFinished() const override { return !reason_.isEmpty(); }
    [[nodiscard]] QString problem() const override { return problem_; }

    [[nodiscard]] ChatMessage answer(Ending unfinished) const override {
        ChatMessage out{.author = Author::Assistant, .text = text_, .model = model_};
        out.ending = isFinished() && problem_.isEmpty() ? ending() : unfinished;
        out.usage = usageOf(model_, count_);
        if (out.ending == Ending::Complete) {
            out.blocks = parts_; // a part of an answer goes back as plain text
            out.calls = calls_;
        }
        return out;
    }

private:
    [[nodiscard]] Ending ending() const {
        if (reason_ == QStringLiteral("MAX_TOKENS")) {
            return Ending::TooLong;
        }
        return reason_ == QStringLiteral("STOP") ? Ending::Complete : Ending::Refused;
    }

    /// The reasons that are neither an end nor a refusal.
    [[nodiscard]] static bool isFailure(const QString& reason) {
        static const std::array kKnown{
            "STOP", "MAX_TOKENS", "SAFETY", "RECITATION", "LANGUAGE", "BLOCKLIST", "PROHIBITED_CONTENT", "SPII",
        };
        return std::ranges::none_of(kKnown, [&](const char* known) { return reason == QLatin1String{known}; });
    }

    [[nodiscard]] static TokenCount countOf(const QJsonObject& usage) {
        const auto number = [&](const char* name) { return usage.value(QLatin1String{name}).toInteger(); };
        const auto cached = number("cachedContentTokenCount");
        return {
            number("promptTokenCount") + number("toolUsePromptTokenCount") - cached, cached, 0,
            number("candidatesTokenCount") + number("thoughtsTokenCount")
        };
    }

    QString readChunk(const QJsonObject& chunk) {
        if (chunk.contains(QStringLiteral("error"))) {
            problem_ = explainError(200, chunk);
            return {};
        }
        if (chunk.value(QStringLiteral("promptFeedback")).toObject().contains(QStringLiteral("blockReason"))) {
            reason_ = QStringLiteral("SAFETY"); // the question itself was refused
        }
        if (const auto usage = chunk.value(QStringLiteral("usageMetadata")).toObject(); !usage.isEmpty()) {
            count_ = countOf(usage); // so far, not only of this chunk
        }
        const auto candidate = chunk.value(QStringLiteral("candidates")).toArray().first().toObject();
        QString added;
        for (const auto& part : candidate.value(QStringLiteral("content")).toObject().value(QStringLiteral("parts")).toArray()) {
            added += addPart(part.toObject());
        }
        text_ += added;
        if (const auto reason = candidate.value(QStringLiteral("finishReason")).toString(); !reason.isEmpty()) {
            reason_ = reason;
            if (isFailure(reason)) {
                problem_ = explain(Fault::Overloaded);
            }
        }
        return added;
    }

    /// Pieces of a text become one part again; one with a signature must stay as it came.
    QString addPart(const QJsonObject& part) {
        if (const auto call = part.value(kCall).toObject(); !call.isEmpty()) {
            const auto id = call.value(QStringLiteral("id")).toString();
            calls_.push_back({id.isEmpty() ? makeCallId() : id, call.value(QStringLiteral("name")).toString(), call.value(QStringLiteral("args")).toObject()});
        }
        const bool thought = part.value(QStringLiteral("thought")).toBool();
        const auto added = part.value(kText).toString();
        const auto last = parts_.isEmpty() ? QJsonObject{} : parts_.last().toObject();
        const auto isPlain = [](const QJsonObject& some) { return some.size() == 1 && some.contains(kText); };
        if (isPlain(part) && isPlain(last)) {
            parts_.replace(parts_.size() - 1, QJsonObject{{kText, last.value(kText).toString() + added}});
        } else if (!part.isEmpty() && !(isPlain(part) && added.isEmpty())) {
            parts_.append(part);
        }
        return thought ? QString{} : added;
    }

    EventCutter events_{};
    QString model_;
    QJsonArray parts_{};
    std::vector<ToolCall> calls_{};
    QString text_{};
    QString reason_{};
    TokenCount count_{};
    QString problem_{};
};

/// Only the ids that came from the service go back to it.
QJsonObject withId(QJsonObject json, const QString& id) {
    if (!id.startsWith(kMadeId)) {
        json.insert(QStringLiteral("id"), id);
    }
    return json;
}

QJsonObject resultPart(const ToolResult& result) {
    QJsonObject response{{result.failed ? QStringLiteral("error") : QStringLiteral("result"), result.text}};
    QJsonObject out{{QStringLiteral("name"), result.name}};
    if (!result.picture.isEmpty()) {
        const auto name = QStringLiteral("drawing.png");
        response.insert(QStringLiteral("picture"), QJsonObject{{QStringLiteral("$ref"), name}});
        const QJsonObject data{
            {QStringLiteral("mimeType"), QStringLiteral("image/png")}, {QStringLiteral("displayName"), name}, {QStringLiteral("data"), pictureText(result.picture)}
        };
        out.insert(QStringLiteral("parts"), QJsonArray{QJsonObject{{QStringLiteral("inlineData"), data}}});
    }
    out.insert(QStringLiteral("response"), response);
    return {{QStringLiteral("functionResponse"), withId(out, result.id)}};
}

QJsonArray toolsOf(const Conversation& conversation) {
    QJsonArray functions;
    for (const auto& tool : conversation.tools) {
        functions.append(QJsonObject{
            {QStringLiteral("name"), tool.name}, {QStringLiteral("description"), tool.description}, {QStringLiteral("parameters"), tool.parameters}
        });
    }
    return {QJsonObject{{QStringLiteral("functionDeclarations"), functions}}};
}

/// Signatures of thoughts are of the model that made them.
QJsonArray partsOf(const ChatMessage& message, const QString& model) {
    if (message.provider == kGemini && message.model == model && !message.blocks.isEmpty()) {
        return message.blocks;
    }
    QJsonArray out;
    for (const auto& result : message.results) {
        out.append(resultPart(result));
    }
    for (const auto& picture : message.pictures) {
        const QJsonObject data{{QStringLiteral("mimeType"), picture.type}, {QStringLiteral("data"), pictureText(picture.data)}};
        out.append(QJsonObject{{QStringLiteral("inlineData"), data}});
    }
    if (const auto text = sentText(message); !text.isEmpty()) {
        out.append(QJsonObject{{kText, text}});
    }
    bool first = true;
    for (const auto& call : message.calls) {
        QJsonObject part{{kCall, withId({{QStringLiteral("name"), call.name}, {QStringLiteral("args"), call.arguments}}, call.id)}};
        if (std::exchange(first, false)) {
            // The value the service gives for calls that this model did not make.
            part.insert(QStringLiteral("thoughtSignature"), QStringLiteral("skip_thought_signature_validator"));
        }
        out.append(part);
    }
    return out;
}

} // namespace

GeminiClient::GeminiClient(QObject* parent, QUrl address) : WebProvider{std::move(address), parent} {}

const ProviderInfo& GeminiClient::info() const {
    static const ProviderInfo kInfo{
        kGemini,
        QStringLiteral("Gemini"),
        true,
        QStringLiteral("Google AI Studio"),
        QUrl{QStringLiteral("https://aistudio.google.com/apikeys")},
        "Gemini is made by Google. You create the key in Google AI Studio. Some models can be used for free up to a limit, "
        "but then Google may use your questions and the answers to improve its products. With a paid key it does not.",
    };
    return kInfo;
}

std::span<const ChatModel> GeminiClient::models() const { return allModels(); }

std::vector<ChatEffort> GeminiClient::efforts(const QString& model) const {
    if (model == QStringLiteral("gemini-helium")) {
        return effortsNamed({"minimal", "low", "medium", "high", "xhigh"});
    }
    if (model == QStringLiteral("gemini-4-hydrogen") || model == QStringLiteral("gemini-4-neon")) {
        return effortsNamed({"low", "medium", "high", "xhigh"});
    }
    if (model == QStringLiteral("gemini-3.5-flash-lite")) {
        return effortsNamed({"minimal", "low", "medium", "high"});
    }
    return effortsNamed({"low", "medium", "high"});
}

ChatChoice GeminiClient::valid(ChatChoice choice) const { return validFrom(*this, std::move(choice), QStringLiteral("medium")); }

QJsonObject GeminiClient::requestBody(const Conversation& conversation, const ChatChoice& choice) {
    QJsonArray contents;
    for (const auto& message : conversation.messages) {
        const auto parts = partsOf(message, choice.model);
        if (message.leftOut || parts.isEmpty()) {
            continue;
        }
        contents.append(QJsonObject{
            {QStringLiteral("role"), message.author == Author::User ? QStringLiteral("user") : QStringLiteral("model")},
            {QStringLiteral("parts"), parts},
        });
    }
    const QJsonArray instructions{QJsonObject{{kText, conversation.instructions}}};
    const QJsonObject thinking{{QStringLiteral("thinkingLevel"), choice.effort.toUpper()}};
    QJsonObject body{
        {QStringLiteral("systemInstruction"), QJsonObject{{QStringLiteral("parts"), instructions}}},
        {QStringLiteral("contents"), contents},
        {QStringLiteral("generationConfig"), QJsonObject{{QStringLiteral("thinkingConfig"), thinking}}},
    };
    if (!conversation.tools.empty()) {
        body.insert(QStringLiteral("tools"), toolsOf(conversation));
    }
    return body;
}

WebProvider::Question GeminiClient::questionFor(const Conversation& conversation, const ChatChoice& choice) const {
    return {QStringLiteral("v1beta/models/%1:streamGenerateContent?alt=sse").arg(choice.model), requestBody(conversation, choice)};
}

std::unique_ptr<AnswerReader> GeminiClient::readerFor(const ChatChoice& choice) const { return std::make_unique<GeminiReader>(choice.model); }

void GeminiClient::authorize(QNetworkRequest& request, const QString& key) const {
    request.setRawHeader("x-goog-api-key", key.toUtf8()); // not in the address, which may get into logs
}

QString GeminiClient::checkPath() const { return QStringLiteral("v1beta/models?pageSize=1"); }

QString GeminiClient::explainRefusal(int status, const QJsonObject& body) const { return explainError(status, body); }

} // namespace pongocad::assistant
