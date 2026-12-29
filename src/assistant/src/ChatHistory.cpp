#include <pongocad/assistant/ChatHistory.hpp>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>
#include <functional>
#include <utility>

namespace pongocad::assistant {

namespace {

const QString kSuffix = QStringLiteral(".json");
const QString kFile = QStringLiteral("file:"); ///< never at the beginning of base64

/// Named after what is in it, so it is written once however often the chat is saved.
QString writePicture(const QString& folder, const QByteArray& picture) {
    const auto name = QString::fromLatin1(QCryptographicHash::hash(picture, QCryptographicHash::Sha256).toHex());
    const auto path = QDir{folder}.filePath(name);
    if (!QFile::exists(path)) {
        QSaveFile file{path};
        if (!QDir{}.mkpath(folder) || !file.open(QIODevice::WriteOnly) || file.write(picture) != picture.size() || !file.commit()) {
            return QString::fromLatin1(picture.toBase64());
        }
    }
    return kFile + name;
}

QByteArray readPicture(const QString& folder, const QString& written) {
    if (!written.startsWith(kFile)) {
        return QByteArray::fromBase64(written.toLatin1());
    }
    static const QRegularExpression kName{QStringLiteral("^[0-9a-f]{64}$")};
    const auto name = written.mid(kFile.size());
    QFile file{QDir{folder}.filePath(name)};
    return kName.match(name).hasMatch() && file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

std::optional<Conversation> readChat(const QString& path, const ReadPicture& read) {
    QFile file{path};
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    return conversationFromJson(QJsonDocument::fromJson(file.readAll()).object(), read);
}

} // namespace

ChatHistory::ChatHistory(QString folder) : folder_{std::move(folder)} {}

QString ChatHistory::usualFolder() {
    return QDir{QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)}.filePath(QStringLiteral("chats"));
}

QString ChatHistory::fileOf(const QString& id) const {
    // An id is also a file name, so it must not lead anywhere else.
    return QUuid::fromString(id).isNull() ? QString{} : QDir{folder_}.filePath(id + kSuffix);
}

QString ChatHistory::pictureFolder(const QString& id) const { return QDir{folder_}.filePath(QUuid::fromString(id).toString(QUuid::WithoutBraces)); }

std::vector<ChatEntry> ChatHistory::entries() const {
    std::vector<ChatEntry> out;
    for (const auto& name : QDir{folder_}.entryList({QLatin1Char{'*'} + kSuffix}, QDir::Files)) {
        const auto id = name.chopped(kSuffix.size());
        if (auto chat = readChat(fileOf(id), [](const QString&) { return QByteArray{}; }); chat && chat->id == id) {
            out.push_back({std::move(chat->id), std::move(chat->title), std::move(chat->changed)});
        }
    }
    std::ranges::sort(out, std::greater{}, &ChatEntry::changed);
    return out;
}

std::optional<Conversation> ChatHistory::load(const QString& id) const {
    auto chat = readChat(fileOf(id), [folder = pictureFolder(id)](const QString& written) { return readPicture(folder, written); });
    return chat && chat->id == id ? chat : std::nullopt;
}

bool ChatHistory::save(const Conversation& conversation) const {
    const auto path = fileOf(conversation.id);
    if (path.isEmpty() || !QDir{}.mkpath(folder_)) {
        return false;
    }
    const auto json = toJson(conversation, [folder = pictureFolder(conversation.id)](const QByteArray& picture) { return writePicture(folder, picture); });
    QSaveFile file{path};
    return file.open(QIODevice::WriteOnly) && file.write(QJsonDocument{json}.toJson(QJsonDocument::Compact)) > 0
        && file.commit();
}

bool ChatHistory::remove(const QString& id) const {
    const auto path = fileOf(id);
    return !path.isEmpty() && QDir{pictureFolder(id)}.removeRecursively() && QFile::remove(path);
}

bool ChatHistory::removeAll() const {
    return std::ranges::all_of(entries(), [this](const ChatEntry& entry) { return remove(entry.id); });
}

} // namespace pongocad::assistant
