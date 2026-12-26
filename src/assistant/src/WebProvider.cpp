#include <pongocad/assistant/WebProvider.hpp>

#include "Faults.hpp"
#include "Said.hpp"

#include <QHostAddress>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <algorithm>
#include <utility>

namespace pongocad::assistant {

namespace {

constexpr int kPatienceMs = 300'000; ///< without a single new byte: the model may think long
constexpr int kCheckPatienceMs = 20'000;

bool isAllowed(const QUrl& url) {
    const bool here = QHostAddress{url.host()}.isLoopback();
    return url.scheme() == QStringLiteral("https") || (url.scheme() == QStringLiteral("http") && here);
}

int statusOf(const QNetworkReply& reply) { return reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); }

} // namespace

WebProvider::WebProvider(QUrl address, QObject* parent)
    : ChatProvider{parent}, address_{std::move(address)}, network_{new QNetworkAccessManager{this}} {}

WebProvider::~WebProvider() { dropReply(); }

QNetworkRequest WebProvider::requestFor(const QString& path, const QString& key) const {
    // Not resolved(): a ":" in the path would be taken for the end of a scheme.
    QNetworkRequest request{QUrl{address_.toString() + path}};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PongoCAD"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    // The key must not go anywhere else.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(kPatienceMs);
    authorize(request, key);
    return request;
}

void WebProvider::ask(const Conversation& conversation, const ChatChoice& choice, const QString& key) {
    stop();
    if (!isAllowed(address_)) {
        QMetaObject::invokeMethod(this, [this] {
            emit failed(said("A secure connection to the server could not be made."), {.author = Author::Assistant});
        }, Qt::QueuedConnection);
        return;
    }
    const auto chosen = valid(choice);
    const auto question = questionFor(conversation, chosen);
    reader_ = readerFor(chosen);
    reply_ = network_->post(requestFor(question.path, key), QJsonDocument{question.body}.toJson(QJsonDocument::Compact));
    connect(reply_, &QNetworkReply::readyRead, this, &WebProvider::readReply);
    connect(reply_, &QNetworkReply::finished, this, &WebProvider::finishReply);
}

void WebProvider::readReply() {
    if (statusOf(*reply_) != 200) {
        return; // an error, read as a whole at the end
    }
    if (const auto added = reader_->read(reply_->readAll()); !added.isEmpty()) {
        emit textAdded(added);
    }
}

void WebProvider::finishReply() {
    const bool accepted = statusOf(*reply_) == 200;
    if (accepted) {
        readReply();
        if (reply_ == nullptr) {
            return; // stopped by who got the text
        }
    }
    QString problem = accepted ? reader_->problem() : explainReply(*reply_);
    if (problem.isEmpty() && !reader_->isFinished()) {
        problem = explainFailure(*reply_);
    }
    dropReply();
    if (problem.isEmpty()) {
        emit answered(signedAnswer(Ending::Interrupted));
    } else {
        emit failed(problem, signedAnswer(Ending::Interrupted));
    }
}

ChatMessage WebProvider::signedAnswer(Ending unfinished) const {
    auto answer = reader_->answer(unfinished);
    answer.provider = info().id;
    return answer;
}

QString WebProvider::explainReply(QNetworkReply& reply) const {
    const auto body = QJsonDocument::fromJson(reply.readAll()).object();
    return body.contains(QStringLiteral("error")) ? explainRefusal(statusOf(reply), body) : explainFailure(reply);
}

QString WebProvider::explainFailure(const QNetworkReply& reply) const {
    return statusOf(reply) >= 500 ? explain(Fault::Overloaded) : explainConnection(reply);
}

void WebProvider::stop() {
    if (reply_ != nullptr) {
        dropReply();
        emit answered(signedAnswer(Ending::Stopped));
    }
}

void WebProvider::dropReply() {
    if (auto* reply = std::exchange(reply_, nullptr)) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void WebProvider::request(
    const QString& path, const QJsonObject& body, const QString& key, std::function<void(QNetworkReply& reply)> done
) {
    auto asked = requestFor(path, key);
    asked.setTransferTimeout(kCheckPatienceMs);
    auto* reply = body.isEmpty() ? network_->get(asked) : network_->post(asked, QJsonDocument{body}.toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [reply, done = std::move(done)] {
        reply->deleteLater();
        done(*reply);
    });
}

void WebProvider::checkKey(const QString& key, std::function<void(QString problem)> done) {
    if (!isAllowed(address_)) {
        done(said("A secure connection to the server could not be made."));
        return;
    }
    request(checkPath(), {}, key, [this, done = std::move(done)](QNetworkReply& reply) {
        done(statusOf(reply) == 200 ? QString{} : explainReply(reply));
    });
}

ChatChoice validFrom(const ChatProvider& provider, ChatChoice choice, const QString& usualEffort) {
    choice.provider = provider.info().id;
    const auto models = provider.models();
    if (!models.empty() && !std::ranges::contains(models, choice.model, &ChatModel::id)) {
        choice.model = models.front().id;
    }
    const auto efforts = provider.efforts(choice.model);
    if (!efforts.empty() && !std::ranges::contains(efforts, choice.effort, &ChatEffort::id)) {
        choice.effort = usualEffort;
    }
    return choice;
}

} // namespace pongocad::assistant
