#pragma once

#include <microcad/assistant/Conversation.hpp>

#include <QDateTime>
#include <QString>

#include <optional>
#include <vector>

namespace microcad::assistant {

struct ChatEntry {
    QString id;
    QString title;
    QDateTime changed;
};

/// The chats of the user, each in a file of its own.
class ChatHistory {
public:
    explicit ChatHistory(QString folder);

    /// In the folder of the program's data.
    [[nodiscard]] static QString usualFolder();

    /// The newest first. Files that are not chats are passed over.
    [[nodiscard]] std::vector<ChatEntry> entries() const;
    [[nodiscard]] std::optional<Conversation> load(const QString& id) const;
    bool save(const Conversation& conversation) const;
    bool remove(const QString& id) const;
    /// False when some of them could not be removed.
    bool removeAll() const;

private:
    /// Of a chat, beside its file: the list of chats must not read them.
    [[nodiscard]] QString pictureFolder(const QString& id) const;
    [[nodiscard]] QString fileOf(const QString& id) const;

    QString folder_;
};

} // namespace microcad::assistant
