#include <microcad/assistant/ClaudeClient.hpp>

#include "Said.hpp"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <algorithm>
#include <array>
#include <utility>

namespace microcad::assistant {

namespace {

const QString kClaude = QStringLiteral("claude");
const QString kUsualEffort = QStringLiteral("medium");
constexpr int kMostTokens = 64'000; ///< of one answer, with the thinking
constexpr int kPatienceMs = 300'000; ///< without a single new byte: the model may think long
constexpr int kCheckPatienceMs = 20'000;

const std::array<ChatModel, 4>& allModels() {
    static const std::array<ChatModel, 4> kModels{{
        {QStringLiteral("claude-opus-5-6"), QStringLiteral("Claude Opus 5.6"), "Good for most questions"},
        {QStringLiteral("claude-sonnet-5-6"), QStringLiteral("Claude Sonnet 5.6"), "Cheaper than Opus"},
        {QStringLiteral("claude-haiku-5-5"), QStringLiteral("Claude Haiku 5.5"), "The cheapest and the fastest"},
        {QStringLiteral("claude-fable-5-2"), QStringLiteral("Claude Fable 5.2"), "The most capable and the most expensive"},
    }};
    return kModels;
}

const std::array<ChatEffort, 5>& allEfforts() {
    static const std::array<ChatEffort, 5> kEfforts{{
        {QStringLiteral("low"), "Low"},
        {QStringLiteral("medium"), "Medium"},
        {QStringLiteral("high"), "High"},
        {QStringLiteral("xhigh"), "Very High"},
        {QStringLiteral("max"), "Maximum"},
    }};
    return kEfforts;
}

/// Haiku has no other model to pass a refused question to.
bool hasFallback(const QString& model) { return model != QStringLiteral("claude-haiku-5-5"); }

bool isAllowed(const QUrl& url) {
    const bool here = QHostAddress{url.host()}.isLoopback();
    return url.scheme() == QStringLiteral("https") || (url.scheme() == QStringLiteral("http") && here);
}

QJsonArray contentOf(const ChatMessage& message) {
    if (message.author == Author::Assistant && message.provider == kClaude) {
        return message.blocks;
    }
    return {QJsonObject{{QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("text"), message.text}}};
}

QString withDetails(const char* english, const QString& details) {
    return details.isEmpty() ? said(english) : said(english) + QLatin1Char{'\n'} + details;
}

QString explain(const ClaudeError& error) {
    const auto is = [&](const char* type) { return error.type == QLatin1String{type}; };
    if (is("authentication_error")) {
        return said("The API key is not valid or has expired. Enter another one in the settings.");
    }
    if (is("billing_error")) {
        return said("There is a problem with the payment for your Claude Console account. Check its billing page.");
    }
    if (is("permission_error")) {
        return withDetails("This API key is not allowed to do this.", error.message);
    }
    if (is("not_found_error")) {
        return said("This model is not available for your account. Choose another one.");
    }
    if (is("request_too_large")) {
        return said("This chat has become too long. Start a new one.");
    }
    if (is("rate_limit_error")) {
        return error.code == QStringLiteral("enforced_spend_limit_reached")
            ? said("The monthly spending limit of your Claude Console account has been reached.")
            : said("Too many questions in a short time. Wait a moment and try again.");
    }
    if (is("overloaded_error") || is("api_error") || is("timeout_error")) {
        return said("Claude is overloaded or has a failure. Try again in a moment.");
    }
    return withDetails("Claude did not accept the question.", error.message);
}

QString explain(const QNetworkReply& reply) {
    switch (reply.error()) {
        case QNetworkReply::HostNotFoundError:
        case QNetworkReply::ConnectionRefusedError:
        case QNetworkReply::NetworkSessionFailedError:
        case QNetworkReply::TemporaryNetworkFailureError:
        case QNetworkReply::UnknownNetworkError:
            return said("Cannot connect to the server. Check your internet connection.");
        case QNetworkReply::TimeoutError:
        case QNetworkReply::OperationCanceledError: // what the transfer timeout ends with
            return said("The server takes too long to answer.");
        case QNetworkReply::SslHandshakeFailedError:
            return said("A secure connection to the server could not be made.");
        default:
            return said("The connection was broken before the end of the answer.");
    }
}

int statusOf(const QNetworkReply& reply) { return reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); }

/// What went wrong with a reply that is not an answer.
QString explainRefusedRequest(QNetworkReply& reply) {
    const auto error = claudeErrorFrom(QJsonDocument::fromJson(reply.readAll()).object());
    return error.type.isEmpty() ? explain(reply) : explain(error);
}

} // namespace

ClaudeClient::ClaudeClient(QObject* parent, QUrl address)
    : ChatProvider{parent}, address_{std::move(address)}, network_{new QNetworkAccessManager{this}} {}

ClaudeClient::~ClaudeClient() { dropReply(); }

QString ClaudeClient::id() const { return kClaude; }
std::span<const ChatModel> ClaudeClient::models() const { return allModels(); }
std::span<const ChatEffort> ClaudeClient::efforts() const { return allEfforts(); }

ChatChoice ClaudeClient::valid(ChatChoice choice) const {
    if (!std::ranges::contains(allModels(), choice.model, &ChatModel::id)) {
        choice.model = allModels().front().id;
    }
    if (!std::ranges::contains(allEfforts(), choice.effort, &ChatEffort::id)) {
        choice.effort = kUsualEffort;
    }
    return choice;
}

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
    if (hasFallback(choice.model)) {
        body.insert(QStringLiteral("fallbacks"), QStringLiteral("default"));
    }
    return body;
}

QNetworkRequest ClaudeClient::request(const QString& path, const QString& key) const {
    QNetworkRequest request{address_.resolved(QUrl{path})};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("MicroCAD"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("x-api-key", key.toUtf8());
    request.setRawHeader("anthropic-version", "2026-10-21");
    // Also without "fallbacks": a chat may have the mark of an earlier one.
    request.setRawHeader("anthropic-beta", "server-side-fallback-2026-07-01");
    // The key must not go anywhere else.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(kPatienceMs);
    return request;
}

void ClaudeClient::ask(const Conversation& conversation, const ChatChoice& choice, const QString& key) {
    stop();
    if (!isAllowed(address_)) {
        QMetaObject::invokeMethod(this, [this] {
            emit failed(said("A secure connection to the server could not be made."), {.author = Author::Assistant});
        }, Qt::QueuedConnection);
        return;
    }
    stream_ = {};
    const auto body = QJsonDocument{requestBody(conversation, valid(choice))}.toJson(QJsonDocument::Compact);
    reply_ = network_->post(request(QStringLiteral("v1/messages"), key), body);
    connect(reply_, &QNetworkReply::readyRead, this, &ClaudeClient::readReply);
    connect(reply_, &QNetworkReply::finished, this, &ClaudeClient::finishReply);
}

void ClaudeClient::readReply() {
    if (statusOf(*reply_) != 200) {
        return; // an error, read as a whole at the end
    }
    if (const auto added = stream_.read(reply_->readAll()); !added.isEmpty()) {
        emit textAdded(added);
    }
}

void ClaudeClient::finishReply() {
    const bool accepted = statusOf(*reply_) == 200;
    if (accepted) {
        readReply();
        if (reply_ == nullptr) {
            return; // stopped by who got the text
        }
    }
    QString problem;
    if (!accepted) {
        problem = explainRefusedRequest(*reply_);
    } else if (stream_.error()) {
        problem = explain(*stream_.error());
    } else if (!stream_.isFinished()) {
        problem = explain(*reply_);
    }
    dropReply();
    auto answer = stream_.answer(Ending::Interrupted);
    answer.provider = kClaude;
    if (problem.isEmpty()) {
        emit answered(answer);
    } else {
        emit failed(problem, answer);
    }
}

void ClaudeClient::stop() {
    if (reply_ == nullptr) {
        return;
    }
    dropReply();
    auto answer = stream_.answer(Ending::Stopped);
    answer.provider = kClaude;
    emit answered(answer);
}

void ClaudeClient::dropReply() {
    if (auto* reply = std::exchange(reply_, nullptr)) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void ClaudeClient::checkKey(const QString& key, std::function<void(QString problem)> done) {
    auto asked = request(QStringLiteral("v1/models?limit=1"), key);
    asked.setTransferTimeout(kCheckPatienceMs);
    auto* reply = isAllowed(address_) ? network_->get(asked) : nullptr;
    if (reply == nullptr) {
        done(said("A secure connection to the server could not be made."));
        return;
    }
    connect(reply, &QNetworkReply::finished, this, [reply, done = std::move(done)] {
        reply->deleteLater();
        done(statusOf(*reply) == 200 ? QString{} : explainRefusedRequest(*reply));
    });
}

} // namespace microcad::assistant
