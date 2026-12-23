#pragma once

#include <microcad/assistant/Conversation.hpp>

#include <QJsonDocument>
#include <QUuid>

namespace microcad::assistant {

inline const QString kMadeId = QStringLiteral("made_");

/// For a call that its service has not given one.
[[nodiscard]] inline QString makeCallId() { return kMadeId + QUuid::createUuid().toString(QUuid::Id128); }

/// "PNG in base64".
[[nodiscard]] inline QString pictureText(const ToolResult& result) { return QString::fromLatin1(result.picture.toBase64()); }

[[nodiscard]] inline QString compactText(const QJsonObject& json) {
    return QString::fromUtf8(QJsonDocument{json}.toJson(QJsonDocument::Compact));
}

} // namespace microcad::assistant
