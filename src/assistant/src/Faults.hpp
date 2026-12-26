#pragma once

#include <QString>

class QNetworkReply;

namespace pongocad::assistant {

/// What services refuse for, each with its own names for it.
enum class Fault {
    Key,
    Billing,
    NotAllowed,
    NoModel,
    TooLong,
    SpendingLimit,
    TooMany,
    Overloaded,
    Other,
};

/// For the user. `details` of the service are added where they can help.
[[nodiscard]] QString explain(Fault fault, const QString& details = {});
/// The network has failed, not the service.
[[nodiscard]] QString explainConnection(const QNetworkReply& reply);

} // namespace pongocad::assistant
