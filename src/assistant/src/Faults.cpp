#include "Faults.hpp"

#include "Said.hpp"

#include <QNetworkReply>

namespace microcad::assistant {

namespace {

QString withDetails(const char* english, const QString& details) {
    return details.isEmpty() ? said(english) : said(english) + QLatin1Char{'\n'} + details;
}

} // namespace

QString explain(Fault fault, const QString& details) {
    switch (fault) {
        case Fault::Key:
            return said("The API key is not valid or has expired. Enter another one in the settings.");
        case Fault::Billing:
            return said("Your account has no credit, or there is a problem with the payment. Check it on the page of the provider.");
        case Fault::NotAllowed:
            return withDetails("This API key is not allowed to do this.", details);
        case Fault::NoModel:
            return said("This model is not available for your account. Choose another one.");
        case Fault::TooLong:
            return said("This chat has become too long. Start a new one.");
        case Fault::SpendingLimit:
            return said("The spending limit of your account has been reached.");
        case Fault::TooMany:
            return withDetails("Too many questions for now, or the free limit of this model is used up. Wait a moment or choose another model.", details);
        case Fault::Overloaded:
            return said("The service is overloaded or has a failure. Try again in a moment.");
        case Fault::Other:
            break;
    }
    return withDetails("The service did not accept the question.", details);
}

QString explainConnection(const QNetworkReply& reply) {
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

} // namespace microcad::assistant
