// Tokens and what they cost. The prices are those of December 2026.

#include "Service.hpp"

#include <microcad/assistant/ClaudeStream.hpp>
#include <microcad/assistant/GeminiClient.hpp>
#include <microcad/assistant/OllamaClient.hpp>
#include <microcad/assistant/OpenAiClient.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace microcad::assistant;
using namespace microcad::assistant::testing;
using Catch::Approx;

namespace {

const QDate kDay{2026, 12, 23};
constexpr qint64 kMillion = 1'000'000;

double dollars(const char* model, const TokenCount& count, QDate day = kDay) {
    return usageOf(QString::fromLatin1(model), count, day).dollars.value_or(-1.0);
}

QByteArray event(const char* json) { return QByteArray{"data: "} + json + "\n\n"; }

} // namespace

TEST_CASE("Tokens are counted by the prices of their model", "[assistant][usage]") {
    CHECK(dollars("claude-opus-5-6", {kMillion, kMillion, kMillion, kMillion}) == Approx(4.0 + 0.2 + 5.0 + 20.0));
    CHECK(dollars("claude-opus-5-5-20260901", {kMillion}) == Approx(4.0));
    CHECK(dollars("claude-opus-5", {kMillion}) == Approx(5.0));
    CHECK_FALSE(usageOf(QStringLiteral("gemma:4b"), {10, 0, 0, 5}).dollars);
    CHECK(usageOf(QStringLiteral("gemma:4b"), {10, 0, 0, 5}).tokens() == 15);
    // Long questions are dearer, also when most of them is read again.
    CHECK(dollars("claude-haiku-5-5", {100'000, 0, 0, 1000}) == Approx(0.0105));
    CHECK(dollars("claude-haiku-5-5", {1, 100'000, 0, 0}) == Approx(0.005).epsilon(0.001));
    CHECK(dollars("gpt-6.2-sol", {300'000, 0, 0, 100'000}) == Approx(1.2 + 1.5));
    // Announced for January 2027.
    CHECK(dollars("gemini-3.8-flash", {kMillion}, {2026, 12, 31}) == Approx(0.75));
    CHECK(dollars("gemini-3.8-flash", {kMillion}, {2027, 1, 1}) == Approx(1.5));
    CHECK(dollars("gemini-4-neon", {kMillion}, {2027, 1, 12}) == Approx(3.75));
}

TEST_CASE("Claude tells what an answer took", "[assistant][usage][claude]") {
    ClaudeStream stream;
    static_cast<void>(stream.read(event(
        R"({"type":"message_start","message":{"model":"claude-opus-5-6","usage":{"input_tokens":10,"cache_read_input_tokens":200,"cache_creation_input_tokens":30,"output_tokens":1}}})"
    )));
    CHECK(stream.answer(Ending::Stopped).usage.sent == 240);
    SECTION("the last numbers count, not their sum") {
        static_cast<void>(stream.read(event(R"({"type":"message_delta","delta":{"stop_reason":"end_turn"},"usage":{"output_tokens":50}})")));
        const auto usage = stream.answer(Ending::Complete).usage;
        CHECK(usage.sent == 240);
        CHECK(usage.received == 50);
        CHECK(usage.dollars.value_or(0.0) == Approx((10 * 4.0 + 200 * 0.2 + 30 * 5.0 + 50 * 20.0) / 1e6));
    }
    SECTION("two models, each by its own prices") {
        static_cast<void>(stream.read(event(
            R"({"type":"message_delta","delta":{},"usage":{"output_tokens":100,"iterations":[{"type":"message","model":"claude-opus-5-6","input_tokens":10,"output_tokens":20},{"type":"fallback_message","model":"claude-opus-4-8","input_tokens":30,"output_tokens":100}]}})"
        )));
        const auto usage = stream.answer(Ending::Complete).usage;
        CHECK(usage.tokens() == 160);
        CHECK(usage.dollars.value_or(0.0) == Approx((10 * 4.0 + 20 * 20.0 + 30 * 5.0 + 100 * 25.0) / 1e6));
    }
}

TEST_CASE("The other providers tell it too", "[assistant][usage]") {
    Service service;
    SECTION("Gemini counts the thinking apart and the kept part twice") {
        GeminiClient client{nullptr, service.address()};
        service.answer = event(R"({"candidates":[{"content":{"parts":[{"text":"4"}]}}],"usageMetadata":{"promptTokenCount":100,"candidatesTokenCount":1}})")
            + event(R"({"candidates":[{"finishReason":"STOP"}],"usageMetadata":{"promptTokenCount":100,"cachedContentTokenCount":60,"candidatesTokenCount":5,"thoughtsTokenCount":20}})");
        const auto usage = answerOf(client, asking(QStringLiteral("?")), {{}, QStringLiteral("gemini-helium"), QStringLiteral("low")}).usage;
        CHECK(usage.sent == 100);
        CHECK(usage.received == 25);
        CHECK(usage.dollars.value_or(0.0) == Approx((40 * 1.5 + 60 * 0.075 + 25 * 7.5) / 1e6));
    }
    SECTION("OpenAI") {
        OpenAiClient client{nullptr, service.address()};
        service.answer = event(
            R"({"type":"response.completed","response":{"usage":{"input_tokens":100,"input_tokens_details":{"cached_tokens":50,"cache_write_tokens":30},"output_tokens":10}}})"
        );
        const auto usage = answerOf(client, asking(QStringLiteral("?")), {{}, QStringLiteral("gpt-6.2-sol"), QStringLiteral("low")}).usage;
        CHECK(usage.tokens() == 110);
        CHECK(usage.dollars.value_or(0.0) == Approx((20 * 2.0 + 50 * 0.1 + 30 * 2.5 + 10 * 10.0) / 1e6));
    }
    SECTION("Ollama, which costs nothing") {
        OllamaClient client{nullptr, service.address()};
        service.answer = "{\"message\":{\"content\":\"4\"},\"done\":true,\"prompt_eval_count\":12,\"eval_count\":3}\n";
        CHECK(answerOf(client, asking(QStringLiteral("?")), {{}, QStringLiteral("gemma:4b"), {}}).usage == ChatUsage{12, 3, {}});
    }
}

TEST_CASE("A chat adds up what its answers took", "[assistant][usage][history]") {
    auto chat = Conversation::begin({});
    const auto answer = [&](double cost) { chat.add({.author = Author::Assistant, .text = QStringLiteral("a"), .usage = {10, 1, cost}}); };
    chat.add({.text = QStringLiteral("One")});
    answer(0.5);
    chat.add({.text = QStringLiteral("Two")});
    answer(0.25);
    ChatMessage done;
    done.results = {{QStringLiteral("1"), QStringLiteral("draw"), QStringLiteral("ok"), false, {}}};
    chat.add(done); // a step of the same answer, not a question
    answer(0.125);
    CHECK(chat.usage() == ChatUsage{30, 3, 0.875});
    CHECK(chat.usageSinceQuestion(5) == ChatUsage{20, 2, 0.375});
    CHECK(chat.usageSinceQuestion(1) == ChatUsage{10, 1, 0.5});
    CHECK(conversationFromJson(toJson(chat)) == chat);
}
