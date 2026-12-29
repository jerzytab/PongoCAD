#pragma once

#include <pongocad/assistant/Conversation.hpp>

#include <QJsonDocument>
#include <QUuid>

namespace pongocad::assistant {

inline const QString kMadeId = QStringLiteral("made_");

/// For a call that its service has not given one.
[[nodiscard]] inline QString makeCallId() { return kMadeId + QUuid::createUuid().toString(QUuid::Id128); }

[[nodiscard]] inline QString pictureText(const QByteArray& picture) { return QString::fromLatin1(picture.toBase64()); }

[[nodiscard]] inline QString compactText(const QJsonObject& json) {
    return QString::fromUtf8(QJsonDocument{json}.toJson(QJsonDocument::Compact));
}

} // namespace pongocad::assistant
