#include <microcad/ui/MarketClient.hpp>

#include "Translated.hpp"

#include <QHostAddress>
#include <QMetaObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>

#include <memory>
#include <utility>

namespace microcad::ui {

namespace {

constexpr auto kAddress = "https://gitea.jerzytab.pl/jerzytab/MicroCAD-Marketplace/raw/branch/main/";
constexpr int kPatienceMs = 20'000; ///< without a single new byte

} // namespace

MarketClient::MarketClient(QUrl root, QObject* parent)
    : QObject{parent}, root_{std::move(root)}, network_{new QNetworkAccessManager{this}} {
    if (!root_.path().endsWith(u'/')) {
        root_.setPath(root_.path() + u'/'); // else the last part gives way to the file
    }
}

QUrl MarketClient::address() {
    return QUrl{QSettings{}.value(QStringLiteral("library/marketplace"), QString::fromLatin1(kAddress)).toString()};
}

bool MarketClient::isAllowed(const QUrl& url) {
    const bool here = url.host() == QStringLiteral("localhost") || QHostAddress{url.host()}.isLoopback();
    return url.isValid() && (url.scheme() == QStringLiteral("https") || (url.scheme() == QStringLiteral("http") && here));
}

QString MarketClient::explain(const QNetworkReply& reply) {
    switch (reply.error()) {
        case QNetworkReply::ContentNotFoundError:
            return tl("This file is not on the server.");
        case QNetworkReply::HostNotFoundError:
        case QNetworkReply::ConnectionRefusedError:
        case QNetworkReply::NetworkSessionFailedError:
        case QNetworkReply::TemporaryNetworkFailureError:
            return tl("Cannot connect to the server. Check your internet connection.");
        case QNetworkReply::TimeoutError:
        case QNetworkReply::OperationCanceledError: // what the transfer timeout ends with
            return tl("The server takes too long to answer.");
        case QNetworkReply::SslHandshakeFailedError:
            return tl("A secure connection to the server could not be made.");
        case QNetworkReply::InsecureRedirectError:
            return tl("The server redirects to another address, so the download was stopped.");
        default:
            return tl("The download failed: %1").arg(reply.errorString());
    }
}

void MarketClient::get(const QString& path, qint64 most, Done done, Progress progress) {
    const QUrl url = root_.resolved(QUrl{path});
    if (!isAllowed(url)) {
        QMetaObject::invokeMethod(this, [done = std::move(done)] {
            done(std::unexpected{tl("The Marketplace address must start with https://.")});
        }, Qt::QueuedConnection);
        return;
    }
    QNetworkRequest request{url};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("MicroCAD"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(kPatienceMs);
    auto* reply = network_->get(request);
    const auto tooLong = std::make_shared<bool>(false);
    connect(reply, &QNetworkReply::downloadProgress, this, [=, progress = std::move(progress)](qint64 received, qint64 total) {
        if (received > most || total > most) {
            *tooLong = true;
            reply->abort();
        } else if (progress) {
            progress(received);
        }
    });
    connect(reply, &QNetworkReply::finished, this, [=, done = std::move(done)] {
        reply->deleteLater();
        if (*tooLong) {
            done(std::unexpected{tl("The file on the server is larger than it should be. The download was stopped.")});
        } else if (reply->error() != QNetworkReply::NoError) {
            done(std::unexpected{explain(*reply)});
        } else {
            done(reply->readAll());
        }
    });
}

} // namespace microcad::ui
