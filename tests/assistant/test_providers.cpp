// Gemini, OpenAI and Ollama, against a small server on this computer.

#include "Service.hpp"

#include <microcad/assistant/GeminiClient.hpp>
#include <microcad/assistant/OllamaClient.hpp>
#include <microcad/assistant/OpenAiClient.hpp>
#include <microcad/core/text/Language.hpp>

#include <QJsonArray>

#include <array>

using namespace microcad::assistant;
using namespace microcad::assistant::testing;

namespace {

const QString kKey = QStringLiteral("made-up-key");

QByteArray data(const QByteArray& json) { return "data: " + json + "\r\n\r\n"; }

/// Problems are compared in English.
struct InEnglish {
    InEnglish() { microcad::core::text::setLanguage(microcad::core::text::Language::English); }
    InEnglish(const InEnglish&) = delete;
    InEnglish& operator=(const InEnglish&) = delete;
    ~InEnglish() { microcad::core::text::setLanguage(microcad::core::text::Language::Polish); }
};

ChatMessage answerOf(ChatProvider& client, const Conversation& chat, const ChatChoice& choice = {}) {
    Listener listener{client};
    client.ask(chat, choice, kKey);
    REQUIRE(eventually([&] { return listener.answer.has_value(); }));
    client.disconnect(&client);
    CHECK(listener.problem.isEmpty());
    CHECK(listener.answer->text == listener.text);
    return *listener.answer;
}

QString problemOf(ChatProvider& client) {
    Listener listener{client};
    client.ask(asking(QStringLiteral("?")), {}, kKey);
    REQUIRE(eventually([&] { return listener.answer.has_value(); }));
    client.disconnect(&client);
    return listener.problem;
}

Conversation goingOn(const ChatMessage& answer) {
    auto chat = asking(QStringLiteral("First"));
    chat.add(answer);
    chat.add({.text = QStringLiteral("Second")});
    return chat;
}

} // namespace

TEST_CASE("Gemini is asked and gets its signed parts back", "[assistant][gemini]") {
    Service service;
    GeminiClient client{nullptr, service.address()};
    service.answer = data(R"({"candidates":[{"content":{"parts":[{"text":"plan","thought":true}],"role":"model"},"index":0}]})")
        + data(R"({"candidates":[{"content":{"parts":[{"text":"Łuk "}]}}]})") + data(R"({"candidates":[{"content":{"parts":[{"text":"45°"}]}}]})")
        + data(R"({"candidates":[{"content":{"parts":[{"text":"","thoughtSignature":"abc"}]},"finishReason":"STOP"}],"usageMetadata":{}})");
    const auto answer = answerOf(client, asking(QStringLiteral("?")), {{}, QStringLiteral("gemini-4-hydrogen"), QStringLiteral("high")});
    CHECK(answer.text == QStringLiteral("Łuk 45°"));
    CHECK(answer.ending == Ending::Complete);
    CHECK(answer.provider == QStringLiteral("gemini"));
    CHECK(service.head().startsWith("post /v1beta/models/gemini-4-hydrogen:streamgeneratecontent?alt=sse "));
    CHECK(service.head().contains("x-goog-api-key: made-up-key"));
    const auto config = service.body().value(QStringLiteral("generationConfig")).toObject();
    CHECK(config.value(QStringLiteral("thinkingConfig")).toObject().value(QStringLiteral("thinkingLevel")).toString() == QStringLiteral("HIGH"));

    const auto partsFor = [&](const char* model) {
        const auto body = GeminiClient::requestBody(goingOn(answer), {{}, QString::fromLatin1(model), QStringLiteral("low")});
        const auto contents = body.value(QStringLiteral("contents")).toArray();
        REQUIRE(contents.size() == 3);
        CHECK(contents.at(1).toObject().value(QStringLiteral("role")).toString() == QStringLiteral("model"));
        return contents.at(1).toObject().value(QStringLiteral("parts")).toArray();
    };
    const auto same = partsFor("gemini-4-hydrogen");
    REQUIRE(same.size() == 3);
    CHECK(same.at(1).toObject() == QJsonObject{{QStringLiteral("text"), QStringLiteral("Łuk 45°")}});
    CHECK(same.at(2).toObject().value(QStringLiteral("thoughtSignature")).toString() == QStringLiteral("abc"));
    CHECK(partsFor("gemini-helium") == QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Łuk 45°")}}});
}

TEST_CASE("Gemini says why there is no answer", "[assistant][gemini]") {
    const InEnglish english;
    Service service;
    GeminiClient client{nullptr, service.address()};
    SECTION("a wrong key comes as a bad request") {
        service.status = "400 Bad Request";
        service.answer = R"({"error":{"code":400,"message":"x","status":"INVALID_ARGUMENT","details":[{"reason":"API_KEY_INVALID"}]}})";
        CHECK(problemOf(client).contains(QStringLiteral("API key is not valid")));
    }
    SECTION("the free limit") {
        service.status = "429 Too Many Requests";
        service.answer = R"({"error":{"code":429,"message":"Quota","status":"RESOURCE_EXHAUSTED"}})";
        CHECK(problemOf(client).contains(QStringLiteral("free limit")));
    }
    SECTION("a question that is refused") {
        service.answer = data(R"({"promptFeedback":{"blockReason":"SAFETY"}})");
        CHECK(answerOf(client, asking(QStringLiteral("?"))).ending == Ending::Refused);
    }
    SECTION("an answer that is too long") {
        service.answer = data(R"({"candidates":[{"content":{"parts":[{"text":"Half"}]},"finishReason":"MAX_TOKENS"}]})");
        const auto answer = answerOf(client, asking(QStringLiteral("?")));
        CHECK(answer.ending == Ending::TooLong);
        CHECK(answer.blocks.isEmpty());
    }
    SECTION("a broken connection") {
        service.answer = data(R"({"candidates":[{"content":{"parts":[{"text":"Half"}]}}]})");
        CHECK(problemOf(client).contains(QStringLiteral("connection was broken")));
    }
}

TEST_CASE("OpenAI is asked, keeps nothing and gets its items back", "[assistant][openai]") {
    Service service;
    OpenAiClient client{nullptr, service.address()};
    service.answer = data(R"({"type":"response.created","response":{}})")
        + data(R"({"type":"response.output_item.done","item":{"type":"reasoning","id":"r","encrypted_content":"abc","summary":[]}})")
        + data(R"({"type":"response.output_text.delta","delta":"To "})") + data(R"({"type":"response.output_text.delta","delta":"4."})")
        + data(R"({"type":"response.output_item.done","item":{"type":"message","id":"m","role":"assistant","phase":"final_answer","content":[]}})")
        + data(R"({"type":"response.completed","response":{"status":"completed"}})");
    const auto answer = answerOf(client, asking(QStringLiteral("2+2?")));
    CHECK(answer.text == QStringLiteral("To 4."));
    CHECK(answer.ending == Ending::Complete);
    CHECK(service.head().startsWith("post /v1/responses "));
    CHECK(service.received.contains("Bearer made-up-key"));
    CHECK(service.body().value(QStringLiteral("store")) == QJsonValue{false});

    const auto input = OpenAiClient::requestBody(goingOn(answer), {}).value(QStringLiteral("input")).toArray();
    REQUIRE(input.size() == 4);
    CHECK(input.at(1).toObject().value(QStringLiteral("encrypted_content")).toString() == QStringLiteral("abc"));
    CHECK(input.at(2).toObject().value(QStringLiteral("phase")).toString() == QStringLiteral("final_answer"));

    // What another provider answered goes as plain text.
    auto foreign = answer;
    foreign.provider = QStringLiteral("claude");
    CHECK(OpenAiClient::requestBody(goingOn(foreign), {}).value(QStringLiteral("input")).toArray().at(1).toObject()
          == QJsonObject{{QStringLiteral("role"), QStringLiteral("assistant")}, {QStringLiteral("content"), QStringLiteral("To 4.")}});
}

TEST_CASE("OpenAI says why there is no answer", "[assistant][openai]") {
    const InEnglish english;
    Service service;
    OpenAiClient client{nullptr, service.address()};
    SECTION("a wrong key") {
        service.status = "401 Unauthorized";
        service.answer = R"({"error":{"message":"x","type":"invalid_request_error","param":null,"code":"invalid_api_key"}})";
        CHECK(problemOf(client).contains(QStringLiteral("API key is not valid")));
    }
    SECTION("no credit") {
        service.status = "429 Too Many Requests";
        service.answer = R"({"error":{"message":"x","type":"insufficient_quota","code":"credit_balance_exhausted"}})";
        CHECK(problemOf(client).contains(QStringLiteral("no credit")));
    }
    SECTION("a failure in the middle") {
        service.answer = data(R"({"type":"response.failed","response":{"error":{"code":"server_error","message":"x"}}})");
        CHECK(problemOf(client).contains(QStringLiteral("overloaded")));
    }
    SECTION("a filtered answer") {
        service.answer = data(R"({"type":"response.incomplete","response":{"incomplete_details":{"reason":"content_filter"}}})");
        CHECK(answerOf(client, asking(QStringLiteral("?"))).ending == Ending::Refused);
    }
}

TEST_CASE("Ollama has the models of this computer", "[assistant][ollama]") {
    Service service;
    OllamaClient client{nullptr, service.address()};
    service.answer = R"({"models":[{"name":"gemma:4b","details":{"family":"gemma"}},{"name":"embed","details":{"family":"nomic-bert"}},)"
                     R"({"name":"big:cloud","remote_host":"https://ollama.com","details":{"family":"x"}}]})";
    CHECK(client.models().empty());
    CHECK(client.valid({{}, QStringLiteral("gemma:4b"), {}}).model == QStringLiteral("gemma:4b")); // not known yet
    int changes = 0;
    QObject::connect(&client, &ChatProvider::modelsChanged, &client, [&] { ++changes; });
    client.refreshModels();
    REQUIRE(eventually([&] { return changes == 1; }));
    REQUIRE(client.models().size() == 2);
    CHECK(client.models()[0].id == QStringLiteral("gemma:4b"));
    CHECK(QString::fromLatin1(client.models()[1].about).contains(QStringLiteral("servers")));
}

TEST_CASE("Ollama answers in lines", "[assistant][ollama]") {
    const InEnglish english;
    Service service;
    OllamaClient client{nullptr, service.address()};
    const ChatChoice choice{{}, QStringLiteral("gemma:4b"), {}};
    SECTION("an answer") {
        service.answer = "{\"message\":{\"role\":\"assistant\",\"content\":\"\",\"thinking\":\"hm\"},\"done\":false}\n"
                         "{\"message\":{\"content\":\"To 4.\"},\"done\":false}\n{\"message\":{\"content\":\"\"},\"done\":true,\"done_reason\":\"stop\"}\n";
        const auto answer = answerOf(client, asking(QStringLiteral("2+2?")), choice);
        CHECK(answer.text == QStringLiteral("To 4."));
        CHECK(answer.ending == Ending::Complete);
        CHECK(service.body().value(QStringLiteral("model")).toString() == QStringLiteral("gemma:4b"));
        CHECK(service.body().value(QStringLiteral("messages")).toArray().size() == 2);
        CHECK_FALSE(service.received.contains("made-up-key"));
    }
    SECTION("an error in the middle") {
        service.answer = "{\"message\":{\"content\":\"Half\"},\"done\":false}\n{\"error\":\"out of memory\"}\n";
        CHECK(problemOf(client).contains(QStringLiteral("out of memory")));
    }
    SECTION("not running") {
        service.server.close();
        CHECK(problemOf(client).contains(QStringLiteral("Ollama is not running")));
    }
}

TEST_CASE("Every model has the usual effort", "[assistant]") {
    const GeminiClient gemini;
    const OpenAiClient openAi;
    for (const ChatProvider* client : std::array<const ChatProvider*, 2>{&gemini, &openAi}) {
        for (const auto& model : client->models()) {
            const auto efforts = client->efforts(model.id);
            const auto choice = client->valid({{}, model.id, QStringLiteral("none")});
            CHECK(choice.model == model.id);
            CHECK(std::ranges::contains(efforts, choice.effort, &ChatEffort::id));
        }
    }
}
