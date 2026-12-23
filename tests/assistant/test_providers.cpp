// Gemini, OpenAI and Ollama, against a small server on this computer.

#include "Service.hpp"

#include <microcad/assistant/ClaudeClient.hpp>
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
    service.answerTo = [](const QByteArray& request) -> QByteArray {
        if (request.startsWith("GET /api/tags ")) {
            return R"({"models":[{"name":"gemma:4b"},{"name":"embed"},{"name":"big:cloud","remote_host":"https://ollama.com"}]})";
        }
        if (request.contains("embed")) {
            return R"({"capabilities":["embedding"]})";
        }
        return request.contains("gemma") ? R"({"capabilities":["completion","tools"]})" : R"({"capabilities":["completion","vision"]})";
    };
    CHECK(client.models().empty());
    CHECK(client.valid({{}, QStringLiteral("gemma:4b"), {}}).model == QStringLiteral("gemma:4b")); // not known yet
    int changes = 0;
    QObject::connect(&client, &ChatProvider::modelsChanged, &client, [&] { ++changes; });
    client.refreshModels();
    REQUIRE(eventually([&] { return changes == 1; }));
    REQUIRE(client.models().size() == 2);
    CHECK(QString::fromLatin1(client.models()[0].about) == QStringLiteral("Works on the servers of Ollama, cannot draw"));
    CHECK(client.models()[1].id == QStringLiteral("gemma:4b"));
    CHECK(client.usesTools(QStringLiteral("gemma:4b")));
    CHECK_FALSE(client.seesPictures(QStringLiteral("gemma:4b")));
    CHECK(client.seesPictures(QStringLiteral("big:cloud")));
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

namespace {

/// A drawing asked for, a call that is done, and one with a picture.
Conversation drawing(const ChatMessage& calling) {
    auto chat = Conversation::begin(QStringLiteral("Draw."), {{
        QStringLiteral("add"), QStringLiteral("Adds."), {{QStringLiteral("type"), QStringLiteral("object")}}
    }});
    chat.add({.text = QStringLiteral("A line"), .context = QStringLiteral("[state]")});
    chat.add(calling);
    ChatMessage done;
    for (const auto& call : calling.calls) {
        done.results.push_back({call.id, call.name, QStringLiteral("ok"), false, QByteArrayLiteral("png")});
    }
    chat.add(done);
    return chat;
}

ChatMessage foreignCall() {
    ChatMessage out{.author = Author::Assistant, .provider = QStringLiteral("elsewhere")};
    out.calls = {{QStringLiteral("made_1"), QStringLiteral("add"), {{QStringLiteral("n"), 1}}}};
    return out;
}

const QJsonObject kOne{{QStringLiteral("n"), 1}};

} // namespace

TEST_CASE("Gemini calls tools", "[assistant][gemini][tools]") {
    Service service;
    GeminiClient client{nullptr, service.address()};
    service.answer = data(R"({"candidates":[{"content":{"parts":[{"functionCall":{"id":"x1","name":"add","args":{"n":1}},"thoughtSignature":"abc"}]}}]})")
        + data(R"({"candidates":[{"content":{"parts":[{"functionCall":{"name":"add","args":{"n":2}}}]},"finishReason":"STOP"}]})");
    const auto calling = answerOf(client, asking(QStringLiteral("?")), {{}, QStringLiteral("gemini-helium"), {}});
    REQUIRE(calling.calls.size() == 2);
    CHECK(calling.calls[0] == ToolCall{QStringLiteral("x1"), QStringLiteral("add"), kOne});
    CHECK_FALSE(calling.calls[1].id.isEmpty());

    const auto body = GeminiClient::requestBody(drawing(calling), {{}, QStringLiteral("gemini-helium"), QStringLiteral("low")});
    CHECK(body[QStringLiteral("tools")][0][QStringLiteral("functionDeclarations")].toArray().size() == 1);
    const auto contents = body[QStringLiteral("contents")];
    CHECK(contents[0][QStringLiteral("parts")][0][QStringLiteral("text")].toString() == QStringLiteral("A line\n\n[state]"));
    CHECK(contents[1][QStringLiteral("parts")].toArray() == calling.blocks);
    const auto results = contents[2][QStringLiteral("parts")];
    CHECK(contents[2][QStringLiteral("role")].toString() == QStringLiteral("user"));
    const auto first = results[0][QStringLiteral("functionResponse")];
    CHECK(first[QStringLiteral("id")].toString() == QStringLiteral("x1"));
    CHECK(first[QStringLiteral("parts")][0][QStringLiteral("inlineData")][QStringLiteral("data")].toString() == QStringLiteral("cG5n"));
    CHECK(results[1][QStringLiteral("functionResponse")][QStringLiteral("id")].isUndefined()); // the service gave none

    // A call of another model has no signature, and the service wants one.
    const auto foreign = GeminiClient::requestBody(drawing(foreignCall()), {{}, QStringLiteral("gemini-helium"), {}});
    CHECK(foreign[QStringLiteral("contents")][1][QStringLiteral("parts")][0][QStringLiteral("thoughtSignature")].isString());
}

TEST_CASE("OpenAI calls tools", "[assistant][openai][tools]") {
    Service service;
    OpenAiClient client{nullptr, service.address()};
    service.answer = data(R"({"type":"response.output_item.done","item":{"type":"function_call","call_id":"c1","name":"add","arguments":"{\"n\":1}"}})")
        + data(R"({"type":"response.completed","response":{}})");
    const auto calling = answerOf(client, asking(QStringLiteral("?")));
    REQUIRE(calling.calls.size() == 1);
    CHECK(calling.calls[0] == ToolCall{QStringLiteral("c1"), QStringLiteral("add"), kOne});

    const auto body = OpenAiClient::requestBody(drawing(calling), {});
    CHECK(body[QStringLiteral("tools")][0][QStringLiteral("name")].toString() == QStringLiteral("add"));
    const auto input = body[QStringLiteral("input")];
    CHECK(input[1].toObject() == calling.blocks[0].toObject());
    CHECK(input[2][QStringLiteral("call_id")].toString() == QStringLiteral("c1"));
    CHECK(input[2][QStringLiteral("output")][1][QStringLiteral("image_url")].toString() == QStringLiteral("data:image/png;base64,cG5n"));

    const auto foreign = OpenAiClient::requestBody(drawing(foreignCall()), {}).value(QStringLiteral("input"));
    CHECK(foreign[1][QStringLiteral("arguments")].toString() == QStringLiteral("{\"n\":1}"));
}

TEST_CASE("Ollama calls tools when the model can", "[assistant][ollama][tools]") {
    Service service;
    OllamaClient client{nullptr, service.address()};
    const ChatChoice choice{{}, QStringLiteral("gemma:4b"), {}};
    service.answer = "{\"message\":{\"content\":\"\",\"thinking\":\"hm\",\"tool_calls\":[{\"function\":{\"name\":\"add\",\"arguments\":{\"n\":1}}}]},\"done\":false}\n"
                     "{\"message\":{\"content\":\"\"},\"done\":true,\"done_reason\":\"stop\"}\n";
    const auto calling = answerOf(client, asking(QStringLiteral("?")), choice);
    REQUIRE(calling.calls.size() == 1);
    CHECK(calling.calls[0].arguments == kOne);

    const auto body = OllamaClient::requestBody(drawing(calling), choice, {true, true});
    CHECK(body[QStringLiteral("tools")][0][QStringLiteral("function")][QStringLiteral("name")].toString() == QStringLiteral("add"));
    const auto messages = body[QStringLiteral("messages")];
    CHECK(messages[2][QStringLiteral("thinking")].toString() == QStringLiteral("hm"));
    CHECK(messages[2][QStringLiteral("tool_calls")][0][QStringLiteral("function")][QStringLiteral("arguments")].toObject() == kOne);
    CHECK(messages[3][QStringLiteral("role")].toString() == QStringLiteral("tool"));
    CHECK(messages[4][QStringLiteral("images")][0].toString() == QStringLiteral("cG5n"));

    const auto plain = OllamaClient::requestBody(drawing(calling), choice, {});
    CHECK_FALSE(plain.contains(QStringLiteral("tools")));
    REQUIRE(plain[QStringLiteral("messages")].toArray().size() == 2);
    CHECK(plain[QStringLiteral("messages")][1][QStringLiteral("content")].toString() == QStringLiteral("A line")); // nor of the drawing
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

TEST_CASE("Every provider gets the pictures of a question", "[assistant][pictures]") {
    auto chat = Conversation::begin(QStringLiteral("i"));
    chat.add({.text = QStringLiteral("Draw this"), .pictures = {{QByteArrayLiteral("png"), QStringLiteral("image/jpeg")}}});
    const auto claude = ClaudeClient::requestBody(chat, {{}, QStringLiteral("claude-opus-5-6"), QStringLiteral("low")})
                            .value(QStringLiteral("messages"))[0][QStringLiteral("content")];
    CHECK(claude[0][QStringLiteral("source")][QStringLiteral("media_type")].toString() == QStringLiteral("image/jpeg"));
    CHECK(claude[1][QStringLiteral("text")].toString() == QStringLiteral("Draw this"));
    const auto gemini = GeminiClient::requestBody(chat, {{}, QStringLiteral("gemini-helium"), {}}).value(QStringLiteral("contents"))[0][QStringLiteral("parts")];
    CHECK(gemini[0][QStringLiteral("inlineData")][QStringLiteral("data")].toString() == QStringLiteral("cG5n"));
    CHECK(gemini[1][QStringLiteral("text")].toString() == QStringLiteral("Draw this"));
    const auto openAi = OpenAiClient::requestBody(chat, {}).value(QStringLiteral("input"))[0][QStringLiteral("content")];
    CHECK(openAi[0][QStringLiteral("image_url")].toString() == QStringLiteral("data:image/jpeg;base64,cG5n"));
    CHECK(openAi[1][QStringLiteral("text")].toString() == QStringLiteral("Draw this"));
    const auto ollama = [&](bool sees) { return OllamaClient::requestBody(chat, {}, {false, sees}).value(QStringLiteral("messages"))[1]; };
    CHECK(ollama(true)[QStringLiteral("images")][0].toString() == QStringLiteral("cG5n"));
    CHECK(ollama(false)[QStringLiteral("images")].isUndefined());
    CHECK(ollama(false)[QStringLiteral("content")].toString().contains(QStringLiteral("cannot see")));
}
