#include <pongocad/assistant/ClaudeClient.hpp>

#include <pongocad/assistant/ClaudeStream.hpp>

#include "Calls.hpp"
#include "Efforts.hpp"

#include <QJsonArray>
#include <QNetworkRequest>
#include <QRegularExpression>

#include <array>
#include <utility>

namespace pongocad::assistant {

namespace {

const QString kClaude = QStringLiteral("claude");
constexpr int kMostTokens = 64'000; ///< of one answer, with the thinking

const std::array<ChatModel, 4>& allModels() {
    static const std::array<ChatModel, 4> kModels{{
        {QStringLiteral("claude-opus-5-6"), QStringLiteral("Claude Opus 5.6"), "Good for most questions"},
        {QStringLiteral("claude-sonnet-5-6"), QStringLiteral("Claude Sonnet 5.6"), "Cheaper than Opus"},
        {QStringLiteral("claude-haiku-5-5"), QStringLiteral("Claude Haiku 5.5"), "The cheapest and the fastest"},
        {QStringLiteral("claude-fable-5-2"), QStringLiteral("Claude Fable 5.2"), "The most capable and the most expensive"},
    }};
    return kModels;
}

/// Haiku has no other model to pass a refused question to.
bool hasFallback(const QString& model) { return model != QStringLiteral("claude-haiku-5-5"); }

QJsonObject textBlock(const QString& text) { return {{QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("text"), text}}; }

/// The service takes only some characters; other ones may have any.
QString idFor(QString id) {
    static const QRegularExpression kOther{QStringLiteral("[^a-zA-Z0-9_-]")};
    return id.replace(kOther, QStringLiteral("_"));
}

QJsonObject imageBlock(const QByteArray& picture, const QString& type) {
    const QJsonObject source{
        {QStringLiteral("type"), QStringLiteral("base64")}, {QStringLiteral("media_type"), type}, {QStringLiteral("data"), pictureText(picture)}
    };
    return {{QStringLiteral("type"), QStringLiteral("image")}, {QStringLiteral("source"), source}};
}

QJsonObject resultBlock(const ToolResult& result) {
    QJsonArray content{textBlock(result.text)};
    if (!result.picture.isEmpty()) {
        content.append(imageBlock(result.picture, QStringLiteral("image/png")));
    }
    return {
        {QStringLiteral("type"), QStringLiteral("tool_result")},
        {QStringLiteral("tool_use_id"), idFor(result.id)},
        {QStringLiteral("content"), content},
        {QStringLiteral("is_error"), result.failed},
    };
}

QJsonArray contentOf(const ChatMessage& message) {
    if (message.author == Author::Assistant && message.provider == kClaude) {
        return message.blocks;
    }
    QJsonArray out;
    for (const auto& result : message.results) {
        out.append(resultBlock(result));
    }
    for (const auto& picture : message.pictures) {
        out.append(imageBlock(picture.data, picture.type));
    }
    if (const auto text = sentText(message); !text.trimmed().isEmpty()) {
        out.append(textBlock(text));
    }
    for (const auto& call : message.calls) {
        out.append(QJsonObject{
            {QStringLiteral("type"), QStringLiteral("tool_use")},
            {QStringLiteral("id"), idFor(call.id)},
            {QStringLiteral("name"), call.name},
            {QStringLiteral("input"), call.arguments},
        });
    }
    return out;
}

QJsonArray toolsOf(const Conversation& conversation) {
    QJsonArray out;
    for (const auto& tool : conversation.tools) {
        out.append(QJsonObject{
            {QStringLiteral("name"), tool.name},
            {QStringLiteral("description"), tool.description},
            {QStringLiteral("input_schema"), tool.parameters},
        });
    }
    return out;
}

} // namespace

ClaudeClient::ClaudeClient(QObject* parent, QUrl address) : WebProvider{std::move(address), parent} {}

const ProviderInfo& ClaudeClient::info() const {
    static const ProviderInfo kInfo{
        kClaude,
        QStringLiteral("Claude"),
        true,
        QStringLiteral("Claude Console"),
        QUrl{QStringLiteral("https://platform.claude.com/keys/api-keys")},
        "Claude is made by Anthropic. You create the key in Claude Console, with the scope of one workspace. "
        "It is an account separate from claude.ai and needs its own credit. A question that the chosen model declines "
        "for safety reasons may be passed to another Claude model; the name under the answer says which one answered.",
    };
    return kInfo;
}

std::span<const ChatModel> ClaudeClient::models() const { return allModels(); }

std::vector<ChatEffort> ClaudeClient::efforts(const QString& /*model*/) const {
    return effortsNamed({"low", "medium", "high", "xhigh", "max"});
}

ChatChoice ClaudeClient::valid(ChatChoice choice) const { return validFrom(*this, std::move(choice), QStringLiteral("medium")); }

QJsonObject ClaudeClient::requestBody(const Conversation& conversation, const ChatChoice& choice) {
    QJsonArray messages;
    for (const auto& message : conversation.messages) {
        const auto content = contentOf(message);
        if (message.leftOut || content.isEmpty()) {
            continue;
        }
        messages.append(QJsonObject{
            {QStringLiteral("role"), message.author == Author::User ? QStringLiteral("user") : QStringLiteral("assistant")},
            {QStringLiteral("content"), content},
        });
    }
    QJsonObject body{
        {QStringLiteral("model"), choice.model},
        {QStringLiteral("max_tokens"), kMostTokens},
        {QStringLiteral("stream"), true},
        {QStringLiteral("system"), conversation.instructions},
        {QStringLiteral("messages"), messages},
        {QStringLiteral("thinking"), QJsonObject{{QStringLiteral("type"), QStringLiteral("adaptive")}}},
        {QStringLiteral("output_config"), QJsonObject{{QStringLiteral("effort"), choice.effort}}},
        // The beginning of a chat is sent with every question; this makes it cheaper.
        {QStringLiteral("cache_control"), QJsonObject{{QStringLiteral("type"), QStringLiteral("ephemeral")}}},
    };
    if (!conversation.tools.empty()) {
        body.insert(QStringLiteral("tools"), toolsOf(conversation));
    }
    if (hasFallback(choice.model)) {
        body.insert(QStringLiteral("fallbacks"), QStringLiteral("default"));
    }
    return body;
}

WebProvider::Question ClaudeClient::questionFor(const Conversation& conversation, const ChatChoice& choice) const {
    return {QStringLiteral("v1/messages"), requestBody(conversation, choice)};
}

std::unique_ptr<AnswerReader> ClaudeClient::readerFor(const ChatChoice& /*choice*/) const { return std::make_unique<ClaudeStream>(); }

void ClaudeClient::authorize(QNetworkRequest& request, const QString& key) const {
    request.setRawHeader("x-api-key", key.toUtf8());
    request.setRawHeader("anthropic-version", "2026-10-21");
    // Also without "fallbacks": a chat may have the mark of an earlier one.
    request.setRawHeader("anthropic-beta", "server-side-fallback-2026-07-01");
}

QString ClaudeClient::checkPath() const { return QStringLiteral("v1/models?limit=1"); }

QString ClaudeClient::explainRefusal(int /*status*/, const QJsonObject& body) const { return explainClaudeError(body); }

} // namespace pongocad::assistant
