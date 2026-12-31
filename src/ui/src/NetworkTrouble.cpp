#include "NetworkTrouble.hpp"

#include "Translated.hpp"

#include <QNetworkReply>

namespace pongocad::ui {

QString networkTrouble(const QNetworkReply& reply) {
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
        case QNetworkReply::AuthenticationRequiredError:
        case QNetworkReply::ContentAccessDenied:
            return tl("The server does not let everybody in.");
        default:
            return tl("The download failed: %1").arg(reply.errorString());
    }
}

} // namespace pongocad::ui
