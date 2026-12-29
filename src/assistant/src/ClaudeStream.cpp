#include <pongocad/assistant/ClaudeStream.hpp>

#include "Faults.hpp"

#include <QJsonDocument>

#include <array>
#include <utility>

namespace pongocad::assistant {

namespace {

QString typeOf(const QJsonValue& block) { return block.toObject().value(QStringLiteral("type")).toString(); }

/// Another model took over after such a block and did not read these.
bool isPrivate(const QString& type) {
    return type == QStringLiteral("thinking") || type == QStringLiteral("redacted_thinking") || type == QStringLiteral("connector_text")
        || type == QStringLiteral("tool_use");
}

/// The blocks as they are to be sent back.
QJsonArray replayable(const QJsonArray& blocks, bool finished, bool wantsTools) {
    qsizetype lastFallback = -1;
    for (qsizetype i = 0; i < blocks.size(); ++i) {
        if (typeOf(blocks.at(i)) == QStringLiteral("fallback")) {
            lastFallback = i;
        }
    }
    QJsonArray out;
    for (qsizetype i = 0; i < blocks.size(); ++i) {
        const auto type = typeOf(blocks.at(i));
        const bool isText = type == QStringLiteral("text");
        if (isText && blocks.at(i).toObject().value(QStringLiteral("text")).toString().trimmed().isEmpty()) {
            continue; // the service does not take an empty text
        }
        if (type == QStringLiteral("tool_use") && !wantsTools) {
            continue; // cut off, and nothing will answer it
        }
        if (finished ? !(i < lastFallback && isPrivate(type)) : isText) {
            out.append(blocks.at(i));
        }
    }
    return out;
}

TokenCount countOf(const QJsonObject& usage) {
    return {
        usage.value(QStringLiteral("input_tokens")).toInteger(), usage.value(QStringLiteral("cache_read_input_tokens")).toInteger(),
        usage.value(QStringLiteral("cache_creation_input_tokens")).toInteger(), usage.value(QStringLiteral("output_tokens")).toInteger()
    };
}

Ending endingFor(const QString& stopReason) {
    if (stopReason == QStringLiteral("refusal")) {
        return Ending::Refused;
    }
    const bool cut = stopReason == QStringLiteral("max_tokens") || stopReason == QStringLiteral("model_context_window_exceeded");
    return cut ? Ending::TooLong : Ending::Complete;
}

} // namespace

QString explainClaudeError(const QJsonObject& json) {
    const auto error = json.value(QStringLiteral("error")).toObject();
    const auto type = error.value(QStringLiteral("type")).toString();
    const auto code = error.value(QStringLiteral("details")).toObject().value(QStringLiteral("error_code")).toString();
    const auto message = error.value(QStringLiteral("message")).toString();
    if (code == QStringLiteral("enforced_spend_limit_reached")) {
        return explain(Fault::SpendingLimit);
    }
    static const std::array kFaults{
        std::pair{"authentication_error", Fault::Key},      std::pair{"billing_error", Fault::Billing},
        std::pair{"permission_error", Fault::NotAllowed},   std::pair{"not_found_error", Fault::NoModel},
        std::pair{"request_too_large", Fault::TooLong},     std::pair{"rate_limit_error", Fault::TooMany},
        std::pair{"overloaded_error", Fault::Overloaded},   std::pair{"api_error", Fault::Overloaded},
        std::pair{"timeout_error", Fault::Overloaded},
    };
    for (const auto& [name, fault] : kFaults) {
        if (type == QLatin1String{name}) {
            return explain(fault, message);
        }
    }
    return explain(Fault::Other, message);
}

QString ClaudeStream::read(const QByteArray& bytes) {
    QString added;
    for (const auto& data : events_.add(bytes)) {
        added += readEvent(data);
    }
    return added;
}

QString ClaudeStream::readEvent(const QByteArray& data) {
    const auto event = QJsonDocument::fromJson(data).object();
    const auto type = event.value(QStringLiteral("type")).toString();
    const int index = event.value(QStringLiteral("index")).toInt(-1);
    if (type == QStringLiteral("message_start")) {
        const auto message = event.value(QStringLiteral("message")).toObject();
        model_ = message.value(QStringLiteral("model")).toString();
        addUsage(message.value(QStringLiteral("usage")).toObject());
    } else if (type == QStringLiteral("content_block_start")) {
        const auto block = event.value(QStringLiteral("content_block")).toObject();
        if (typeOf(block) == QStringLiteral("fallback")) {
            model_ = block.value(QStringLiteral("to")).toObject().value(QStringLiteral("model")).toString();
        }
        setBlock(index, block);
        return typeOf(block) == QStringLiteral("text") ? block.value(QStringLiteral("text")).toString() : QString{};
    } else if (type == QStringLiteral("content_block_delta") && index >= 0 && index < blocks_.size()) {
        static const std::array<std::pair<QString, QString>, 3> kDeltas{{
            {QStringLiteral("text_delta"), QStringLiteral("text")},
            {QStringLiteral("thinking_delta"), QStringLiteral("thinking")},
            {QStringLiteral("signature_delta"), QStringLiteral("signature")},
        }};
        const auto delta = event.value(QStringLiteral("delta")).toObject();
        if (typeOf(delta) == QStringLiteral("input_json_delta")) {
            input_ += delta.value(QStringLiteral("partial_json")).toString();
        }
        for (const auto& [name, member] : kDeltas) {
            if (typeOf(delta) == name) {
                const auto added = delta.value(member).toString();
                auto block = blocks_.at(index).toObject();
                block.insert(member, block.value(member).toString() + added);
                blocks_.replace(index, block);
                return member == QStringLiteral("text") ? added : QString{};
            }
        }
    } else if (type == QStringLiteral("content_block_stop") && !input_.isEmpty() && index >= 0 && index < blocks_.size()) {
        auto block = blocks_.at(index).toObject();
        block.insert(QStringLiteral("input"), QJsonDocument::fromJson(input_.toUtf8()).object());
        blocks_.replace(index, block);
        input_.clear();
    } else if (type == QStringLiteral("message_delta")) {
        addUsage(event.value(QStringLiteral("usage")).toObject());
        stopReason_ = event.value(QStringLiteral("delta")).toObject().value(QStringLiteral("stop_reason")).toString(stopReason_);
    } else if (type == QStringLiteral("message_stop")) {
        finished_ = true;
    } else if (type == QStringLiteral("error")) {
        problem_ = explainClaudeError(event);
    }
    return {}; // others are new and may be passed over
}

/// The later numbers are totals too, but not all of them come again.
void ClaudeStream::addUsage(const QJsonObject& usage) {
    for (auto it = usage.begin(); it != usage.end(); ++it) {
        if (!it.value().isNull()) {
            usage_.insert(it.key(), it.value());
        }
    }
}

ChatUsage ClaudeStream::usage() const {
    const auto iterations = usage_.value(QStringLiteral("iterations")).toArray();
    if (iterations.size() < 2) {
        return usageOf(model_, countOf(usage_));
    }
    ChatUsage out;
    for (const auto& one : iterations) { // each by the prices of its own model
        const auto count = countOf(one.toObject());
        if (count.output > 0) { // a refusal before the first word is usually free
            out += usageOf(one[QStringLiteral("model")].toString(model_), count);
        }
    }
    return out;
}

void ClaudeStream::setBlock(int index, const QJsonObject& block) {
    if (index == blocks_.size()) {
        blocks_.append(block);
    } else if (index >= 0 && index < blocks_.size()) {
        blocks_.replace(index, block);
    }
}

ChatMessage ClaudeStream::answer(Ending unfinished) const {
    ChatMessage out{.author = Author::Assistant, .model = model_};
    out.ending = finished_ ? endingFor(stopReason_) : unfinished;
    out.usage = usage();
    out.blocks = replayable(blocks_, finished_, stopReason_ == QStringLiteral("tool_use"));
    for (const auto& block : out.blocks) {
        if (typeOf(block) == QStringLiteral("text")) {
            out.text += block.toObject().value(QStringLiteral("text")).toString();
        } else if (typeOf(block) == QStringLiteral("tool_use")) {
            out.calls.push_back({
                block[QStringLiteral("id")].toString(), block[QStringLiteral("name")].toString(), block[QStringLiteral("input")].toObject()
            });
        }
    }
    return out;
}

} // namespace pongocad::assistant
