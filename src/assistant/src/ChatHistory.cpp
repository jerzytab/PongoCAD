#include <microcad/assistant/ChatHistory.hpp>

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>
#include <functional>
#include <utility>

namespace microcad::assistant {

namespace {

const QString kSuffix = QStringLiteral(".json");

} // namespace

ChatHistory::ChatHistory(QString folder) : folder_{std::move(folder)} {}

QString ChatHistory::usualFolder() {
    return QDir{QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)}.filePath(QStringLiteral("chats"));
}

QString ChatHistory::fileOf(const QString& id) const {
    // An id is also a file name, so it must not lead anywhere else.
    return QUuid::fromString(id).isNull() ? QString{} : QDir{folder_}.filePath(id + kSuffix);
}

std::vector<ChatEntry> ChatHistory::entries() const {
    std::vector<ChatEntry> out;
    for (const auto& name : QDir{folder_}.entryList({QLatin1Char{'*'} + kSuffix}, QDir::Files)) {
        if (auto chat = load(name.chopped(kSuffix.size()))) {
            out.push_back({std::move(chat->id), std::move(chat->title), std::move(chat->changed)});
        }
    }
    std::ranges::sort(out, std::greater{}, &ChatEntry::changed);
    return out;
}

std::optional<Conversation> ChatHistory::load(const QString& id) const {
    QFile file{fileOf(id)};
    if (file.fileName().isEmpty() || !file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    auto chat = conversationFromJson(QJsonDocument::fromJson(file.readAll()).object());
    return chat && chat->id == id ? chat : std::nullopt;
}

bool ChatHistory::save(const Conversation& conversation) const {
    const auto path = fileOf(conversation.id);
    if (path.isEmpty() || !QDir{}.mkpath(folder_)) {
        return false;
    }
    QSaveFile file{path};
    return file.open(QIODevice::WriteOnly) && file.write(QJsonDocument{toJson(conversation)}.toJson(QJsonDocument::Compact)) > 0
        && file.commit();
}

bool ChatHistory::remove(const QString& id) const {
    const auto path = fileOf(id);
    return !path.isEmpty() && QFile::remove(path);
}

bool ChatHistory::removeAll() const {
    return std::ranges::all_of(entries(), [this](const ChatEntry& entry) { return remove(entry.id); });
}

} // namespace microcad::assistant
