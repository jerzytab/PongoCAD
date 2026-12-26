#pragma once

// A small server on this computer in the place of a service.

#include <pongocad/assistant/ChatProvider.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTcpSocket>

#include <functional>
#include <optional>

namespace pongocad::assistant::testing {

template <typename Condition>
bool eventually(Condition condition) {
    const QDeadlineTimer deadline{5000};
    while (!condition() && !deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return condition();
}

struct Service {
    QTcpServer server;
    QByteArray received;
    QByteArray status{"200 OK"};
    QByteArray answer;
    std::function<QByteArray(const QByteArray& request)> answerTo{}; ///< instead, for each of several requests
    bool leaveOpen{false};

    Service() {
        REQUIRE(server.listen(QHostAddress::LocalHost));
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
            auto* socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                if (answerTo && socket->property("begun").isNull()) {
                    received.clear();
                    socket->setProperty("begun", true);
                }
                received += socket->readAll();
                if (!isWhole()) {
                    return;
                }
                socket->write("HTTP/1.1 " + status + "\r\nContent-Type: text/event-stream\r\nConnection: close\r\n\r\n" + (answerTo ? answerTo(received) : answer));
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

    explicit Listener(ChatProvider& client) {
        QObject::connect(&client, &ChatProvider::textAdded, &client, [this](const QString& added) { text += added; });
        QObject::connect(&client, &ChatProvider::answered, &client, [this](const ChatMessage& message) { answer = message; });
        QObject::connect(&client, &ChatProvider::failed, &client, [this](const QString& why, const ChatMessage& soFar) {
            problem = why;
            answer = soFar;
        });
    }
};

inline Conversation asking(const QString& question) {
    auto out = Conversation::begin(QStringLiteral("You are the assistant."));
    out.add({.text = question});
    return out;
}

inline ChatMessage answerOf(ChatProvider& client, const Conversation& chat, const ChatChoice& choice = {}) {
    Listener listener{client};
    client.ask(chat, choice, QStringLiteral("made-up-key"));
    REQUIRE(eventually([&] { return listener.answer.has_value(); }));
    client.disconnect(&client);
    CHECK(listener.problem.isEmpty());
    CHECK(listener.answer->text == listener.text);
    return *listener.answer;
}

} // namespace pongocad::assistant::testing
