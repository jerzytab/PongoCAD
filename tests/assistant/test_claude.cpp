// Claude, against a small server on this computer.

#include <microcad/assistant/ClaudeClient.hpp>
#include <microcad/assistant/ClaudeStream.hpp>
#include <microcad/core/text/Language.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QJsonDocument>
#include <QStringList>
#include <QTcpServer>
#include <QTcpSocket>

#include <optional>

using namespace microcad::assistant;

namespace {

template <typename Condition>
bool eventually(Condition condition) {
    const QDeadlineTimer deadline{5000};
    while (!condition() && !deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return condition();
}

QByteArray event(const QByteArray& json) { return "event: x\ndata: " + json + "\n\n"; }

const QByteArray kStart = event(R"({"type":"message_start","message":{"model":"claude-opus-5-6","content":[]}})");
const QByteArray kThinking = event(R"({"type":"content_block_start","index":0,"content_block":{"type":"thinking","thinking":"","signature":""}})")
    + event(R"({"type":"content_block_delta","index":0,"delta":{"type":"thinking_delta","thinking":""}})")
    + event(R"({"type":"content_block_delta","index":0,"delta":{"type":"signature_delta","signature":"abc"}})")
    + event(R"({"type":"content_block_stop","index":0})");

QByteArray textBlock(int index, const QByteArray& first, const QByteArray& second) {
    const auto at = QByteArray::number(index);
    return event(R"({"type":"content_block_start","index":)" + at + R"(,"content_block":{"type":"text","text":""}})")
        + event(R"({"type":"ping"})")
        + event(R"({"type":"content_block_delta","index":)" + at + R"(,"delta":{"type":"text_delta","text":")" + first + R"("}})")
        + event(R"({"type":"content_block_delta","index":)" + at + R"(,"delta":{"type":"text_delta","text":")" + second + R"("}})")
        + event(R"({"type":"content_block_stop","index":)" + at + "}");
}

QByteArray ending(const QByteArray& reason) {
    return event(R"({"type":"message_delta","delta":{"stop_reason":")" + reason + R"("},"usage":{"output_tokens":5}})")
        + event(R"({"type":"something_new","index":0})") + event(R"({"type":"message_stop"})");
}

struct Service {
    QTcpServer server;
    QByteArray received;
    QByteArray status{"200 OK"};
    QByteArray answer;
    bool leaveOpen{false};

    Service() {
        REQUIRE(server.listen(QHostAddress::LocalHost));
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
            auto* socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                received += socket->readAll();
                if (!isWhole()) {
                    return;
                }
                socket->write("HTTP/1.1 " + status + "\r\nContent-Type: text/event-stream\r\nConnection: close\r\n\r\n" + answer);
                if (!leaveOpen) {
                    socket->disconnectFromHost();
                }
            });
            QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        });
    }

    [[nodiscard]] QUrl address() const { return QUrl{QStringLiteral("http://127.0.0.1:%1/").arg(server.serverPort())}; }
    [[nodiscard]] QByteArray head() const { return received.first(received.indexOf("\r\n\r\n")).toLower(); }
    [[nodiscard]] QJsonObject body() const { return QJsonDocument::fromJson(received.sliced(received.indexOf("\r\n\r\n") + 4)).object(); }

private:
    [[nodiscard]] bool isWhole() const {
        const auto end = received.indexOf("\r\n\r\n");
        if (end < 0) {
            return false;
        }
        const auto at = head().indexOf("content-length: ");
        return at < 0 || received.size() - end - 4 >= head().sliced(at + 16).split('\r').first().toLongLong();
    }
};

struct Listener {
    QString text;
    QString problem;
    std::optional<ChatMessage> answer;

    explicit Listener(ClaudeClient& client) {
        QObject::connect(&client, &ChatProvider::textAdded, &client, [this](const QString& added) { text += added; });
        QObject::connect(&client, &ChatProvider::answered, &client, [this](const ChatMessage& message) { answer = message; });
        QObject::connect(&client, &ChatProvider::failed, &client, [this](const QString& why, const ChatMessage& soFar) {
            problem = why;
            answer = soFar;
        });
    }
};

Conversation asking(const QString& question) {
    auto out = Conversation::begin(QStringLiteral("You are the assistant."));
    out.add({.text = question});
    return out;
}

const QString kKey = QStringLiteral("made-up-key");

} // namespace

TEST_CASE("An answer is put together from pieces cut anywhere", "[assistant][claude]") {
    const auto whole = kStart + kThinking + textBlock(1, "Łuk", " 45°") + ending("end_turn");
    for (const int size : {1, 7, 1000}) {
        ClaudeStream stream;
        QString text;
        for (qsizetype at = 0; at < whole.size(); at += size) {
            text += stream.read(whole.sliced(at, std::min<qsizetype>(size, whole.size() - at)));
        }
        CHECK(text == QStringLiteral("Łuk 45°"));
        REQUIRE(stream.isFinished());
        const auto answer = stream.answer(Ending::Interrupted);
        CHECK(answer.text == text);
        CHECK(answer.ending == Ending::Complete);
        CHECK(answer.model == QStringLiteral("claude-opus-5-6"));
        // The thinking goes back to Claude as it came.
        REQUIRE(answer.blocks.size() == 2);
        CHECK(answer.blocks.at(0).toObject().value(QStringLiteral("signature")).toString() == QStringLiteral("abc"));
    }
}

TEST_CASE("An unfinished answer keeps only its text", "[assistant][claude]") {
    ClaudeStream stream;
    stream.read(kStart + kThinking + textBlock(1, "Half", ""));
    const auto answer = stream.answer(Ending::Stopped);
    CHECK(answer.ending == Ending::Stopped);
    REQUIRE(answer.blocks.size() == 1);
    CHECK(answer.text == QStringLiteral("Half"));
}

TEST_CASE("After a change of the model only what the next one read is sent back", "[assistant][claude]") {
    ClaudeStream stream;
    stream.read(
        kStart + kThinking + textBlock(1, "One, ", "")
        + event(R"({"type":"content_block_start","index":2,"content_block":{"type":"fallback","from":{"model":"claude-opus-5-6"},"to":{"model":"claude-opus-4-8"}}})")
        + event(R"({"type":"content_block_stop","index":2})") + textBlock(3, "two", "") + ending("end_turn")
    );
    const auto answer = stream.answer(Ending::Interrupted);
    CHECK(answer.text == QStringLiteral("One, two"));
    CHECK(answer.model == QStringLiteral("claude-opus-4-8"));
    REQUIRE(answer.blocks.size() == 3);
    CHECK(answer.blocks.at(1).toObject().value(QStringLiteral("type")).toString() == QStringLiteral("fallback"));
}

TEST_CASE("A question is sent with the whole chat", "[assistant][claude]") {
    Service service;
    service.answer = kStart + kThinking + textBlock(1, "Hel", "lo") + ending("end_turn");
    ClaudeClient client{nullptr, service.address()};
    Listener listener{client};

    auto chat = asking(QStringLiteral("Dzień dobry"));
    chat.leaveOutLastQuestion();
    chat.add({.text = QStringLiteral("Cześć")});
    client.ask(chat, {QStringLiteral("claude-sonnet-5-6"), QStringLiteral("high")}, kKey);
    CHECK(client.isAnswering());
    REQUIRE(eventually([&] { return listener.answer.has_value(); }));
    CHECK_FALSE(client.isAnswering());
    CHECK(listener.problem.isEmpty());
    CHECK(listener.text == QStringLiteral("Hello"));
    CHECK(listener.answer->provider == client.id());

    CHECK(service.head().startsWith("post /v1/messages "));
    CHECK(service.head().contains("x-api-key: made-up-key"));
    CHECK(service.head().contains("anthropic-version: 2026-10-21"));
    CHECK(service.head().contains("anthropic-beta: server-side-fallback-2026-07-01"));
    auto body = service.body();
    CHECK(body.value(QStringLiteral("model")).toString() == QStringLiteral("claude-sonnet-5-6"));
    CHECK(body.value(QStringLiteral("stream")).toBool());
    CHECK(body.value(QStringLiteral("system")).toString() == chat.instructions);
    CHECK(body.value(QStringLiteral("output_config")).toObject().value(QStringLiteral("effort")).toString() == QStringLiteral("high"));
    CHECK(body.value(QStringLiteral("fallbacks")).toString() == QStringLiteral("default"));
    CHECK(body.value(QStringLiteral("messages")).toArray().size() == 1); // without the one left out

    // The next question repeats the answer as it came, and what was before it.
    const auto before = body.value(QStringLiteral("messages")).toArray();
    chat.add(*listener.answer);
    chat.add({.text = QStringLiteral("I co dalej?")});
    body = ClaudeClient::requestBody(chat, {QStringLiteral("claude-haiku-5-5"), QStringLiteral("low")});
    const auto messages = body.value(QStringLiteral("messages")).toArray();
    REQUIRE(messages.size() == 3);
    CHECK(messages.at(0) == before.at(0));
    CHECK(messages.at(1).toObject().value(QStringLiteral("content")).toArray() == listener.answer->blocks);
    CHECK_FALSE(body.contains(QStringLiteral("fallbacks"))); // Haiku has none
}

TEST_CASE("Errors of Claude are explained", "[assistant][claude]") {
    microcad::core::text::setLanguage(microcad::core::text::Language::English);
    Service service;
    ClaudeClient client{nullptr, service.address()};
    Listener listener{client};
    const auto ask = [&] {
        client.ask(asking(QStringLiteral("?")), {}, kKey);
        REQUIRE(eventually([&] { return listener.answer.has_value(); }));
    };
    SECTION("a wrong key") {
        service.status = "401 Unauthorized";
        service.answer = R"({"type":"error","error":{"type":"authentication_error","message":"invalid x-api-key"}})";
        ask();
        CHECK(listener.problem.contains(QStringLiteral("API key is not valid")));
        CHECK(listener.answer->text.isEmpty());
    }
    SECTION("the spending limit") {
        service.status = "429 Too Many Requests";
        service.answer = R"({"type":"error","error":{"type":"rate_limit_error","message":"x","details":{"error_code":"enforced_spend_limit_reached"}}})";
        ask();
        CHECK(listener.problem.contains(QStringLiteral("spending limit")));
    }
    SECTION("an error in the middle of an answer") {
        service.answer = kStart + textBlock(0, "Half", "") + event(R"({"type":"error","error":{"type":"overloaded_error","message":"Overloaded"}})");
        ask();
        CHECK(listener.problem.contains(QStringLiteral("overloaded")));
        CHECK(listener.answer->text == QStringLiteral("Half"));
        CHECK(listener.answer->ending == Ending::Interrupted);
    }
    SECTION("a broken connection") {
        service.answer = kStart + textBlock(0, "Half", "");
        ask();
        CHECK(listener.problem.contains(QStringLiteral("connection was broken")));
    }
    SECTION("a refusal is an answer") {
        service.answer = kStart + ending("refusal");
        ask();
        CHECK(listener.problem.isEmpty());
        CHECK(listener.answer->ending == Ending::Refused);
    }
    microcad::core::text::setLanguage(microcad::core::text::Language::Polish);
}

TEST_CASE("A stopped answer keeps what has come", "[assistant][claude]") {
    Service service;
    service.leaveOpen = true;
    service.answer = kStart + textBlock(0, "So ", "far");
    ClaudeClient client{nullptr, service.address()};
    Listener listener{client};
    client.ask(asking(QStringLiteral("?")), {}, kKey);
    REQUIRE(eventually([&] { return listener.text == QStringLiteral("So far"); }));
    client.stop();
    REQUIRE(listener.answer);
    CHECK(listener.answer->ending == Ending::Stopped);
    CHECK(listener.answer->text == QStringLiteral("So far"));
    CHECK_FALSE(client.isAnswering());
}

TEST_CASE("The key is sent only over a secure connection", "[assistant][claude]") {
    ClaudeClient client{nullptr, QUrl{QStringLiteral("http://example.com/")}};
    Listener listener{client};
    client.ask(asking(QStringLiteral("?")), {}, kKey);
    CHECK_FALSE(client.isAnswering());
    REQUIRE(eventually([&] { return !listener.problem.isEmpty(); }));
}

TEST_CASE("A key can be checked", "[assistant][claude]") {
    Service service;
    ClaudeClient client{nullptr, service.address()};
    std::optional<QString> problem;
    SECTION("good") {
        service.answer = R"({"data":[]})";
        client.checkKey(kKey, [&](const QString& found) { problem = found; });
        REQUIRE(eventually([&] { return problem.has_value(); }));
        CHECK(problem->isEmpty());
        CHECK(service.head().startsWith("get /v1/models?limit=1 "));
    }
    SECTION("wrong") {
        service.status = "401 Unauthorized";
        service.answer = R"({"type":"error","error":{"type":"authentication_error","message":"x"}})";
        client.checkKey(kKey, [&](const QString& found) { problem = found; });
        REQUIRE(eventually([&] { return problem.has_value(); }));
        CHECK_FALSE(problem->isEmpty());
    }
}

TEST_CASE("A model or an effort that is not offered gives way to the usual one", "[assistant][claude]") {
    const ClaudeClient client;
    CHECK(client.valid({}) == ChatChoice{QStringLiteral("claude-opus-5-6"), QStringLiteral("medium")});
    CHECK(client.valid({QStringLiteral("claude-haiku-5-5"), QStringLiteral("none")}) == ChatChoice{QStringLiteral("claude-haiku-5-5"), QStringLiteral("medium")});
}
