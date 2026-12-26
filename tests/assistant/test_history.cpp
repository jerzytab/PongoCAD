// The chats and the keys that stay on the computer.

#include <pongocad/assistant/ChatHistory.hpp>
#include <pongocad/assistant/KeyStore.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

using namespace pongocad::assistant;

namespace {

Conversation chat(const QString& question, const QDateTime& changed) {
    auto out = Conversation::begin(QStringLiteral("You are the assistant."));
    out.add({.text = question});
    out.add({
        .author = Author::Assistant,
        .text = QStringLiteral("Tak."),
        .blocks = {QJsonObject{{QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("text"), QStringLiteral("Tak.")}}},
        .provider = QStringLiteral("claude"),
        .model = QStringLiteral("claude-opus-5-6"),
        .ending = Ending::TooLong,
    });
    out.changed = changed;
    return out;
}

} // namespace

TEST_CASE("Chats are kept, listed from the newest and removed", "[assistant][history]") {
    const QTemporaryDir folder;
    const ChatHistory history{folder.filePath(QStringLiteral("chats"))};
    CHECK(history.entries().empty());

    const auto now = QDateTime::fromString(QStringLiteral("2026-12-23T10:00:00.000Z"), Qt::ISODateWithMs);
    const auto older = chat(QStringLiteral("Ile to 2+2?"), now.addDays(-2));
    const auto newer = chat(QStringLiteral("Jak zrobić łuk?\nBo nie wiem."), now);
    REQUIRE(history.save(older));
    REQUIRE(history.save(newer));

    const auto entries = history.entries();
    REQUIRE(entries.size() == 2);
    CHECK(entries[0].title == QStringLiteral("Jak zrobić łuk?"));
    CHECK(entries[1].id == older.id);
    CHECK(history.load(newer.id) == newer);

    CHECK(history.remove(older.id));
    CHECK_FALSE(history.load(older.id));
    CHECK(history.removeAll());
    CHECK(history.entries().empty());
}

TEST_CASE("Only files of chats are read", "[assistant][history]") {
    const QTemporaryDir folder;
    const ChatHistory history{folder.path()};
    const auto id = Conversation::begin({}).id;
    for (const auto& name : {id, QStringLiteral("notes")}) {
        QFile file{folder.filePath(name + QStringLiteral(".json"))};
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write("{\"version\": 7, \"messages\": []}");
    }
    CHECK(history.entries().empty());

    auto astray = chat(QStringLiteral("?"), QDateTime::currentDateTimeUtc());
    astray.id = QStringLiteral("../astray");
    CHECK_FALSE(history.save(astray));
    CHECK_FALSE(history.load(astray.id));
    CHECK_FALSE(history.remove(astray.id));
}

TEST_CASE("The title of a chat is the beginning of its first question", "[assistant][history]") {
    auto conversation = Conversation::begin({});
    conversation.add({.text = QString{100, QLatin1Char{'a'}}});
    CHECK(conversation.title.size() == 60);
    CHECK(conversation.title.endsWith(QChar{0x2026}));
    conversation.add({.text = QStringLiteral("Second")});
    CHECK(conversation.title.startsWith(QLatin1Char{'a'}));
}

TEST_CASE("The system keeps a key until it is removed", "[assistant][keys]") {
    const auto keys = systemKeyStore();
    const auto provider = QStringLiteral("test-provider");
    keys->remove(provider);
    CHECK(keys->read(provider).isEmpty());
    REQUIRE(keys->write(provider, QStringLiteral("made-up-1")));
    CHECK(keys->read(provider) == QStringLiteral("made-up-1"));
    REQUIRE(keys->write(provider, QStringLiteral("made-up-2")));
    CHECK(systemKeyStore()->read(provider) == (keys->isLasting() ? QStringLiteral("made-up-2") : QString{}));
    CHECK(keys->remove(provider));
    CHECK(keys->read(provider).isEmpty());
    CHECK(keys->remove(provider)); // there is none already
}

TEST_CASE("Pictures are kept beside the chat and go with it", "[assistant][history][pictures]") {
    const QTemporaryDir folder;
    const ChatHistory history{folder.path()};
    auto chat = Conversation::begin(QStringLiteral("i"));
    chat.add({.text = QStringLiteral("Draw this"), .pictures = {{QByteArrayLiteral("jpeg"), QStringLiteral("image/jpeg")}}});
    ChatMessage seen;
    seen.results = {{QStringLiteral("1"), QStringLiteral("look"), {}, false, QByteArrayLiteral("png")}};
    chat.add(seen);
    REQUIRE(history.save(chat));
    REQUIRE(history.save(chat));
    CHECK(QDir{folder.filePath(chat.id)}.entryList(QDir::Files).size() == 2);
    CHECK(history.load(chat.id) == chat);
    CHECK(history.entries().size() == 1);
    CHECK(history.remove(chat.id));
    CHECK(QDir{folder.path()}.isEmpty());
}
