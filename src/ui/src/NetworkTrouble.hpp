#pragma once

#include <QString>

class QNetworkReply;

namespace pongocad::ui {

/// Why a download failed, in words for the user.
[[nodiscard]] QString networkTrouble(const QNetworkReply& reply);

} // namespace pongocad::ui
