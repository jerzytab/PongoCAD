#include <pongocad/assistant/Conversation.hpp>

#include <QUuid>

#include <algorithm>
#include <array>
#include <iterator>
#include <ranges>
#include <utility>

namespace pongocad::assistant {

namespace {

constexpr int kVersion = 1;
constexpr qsizetype kTitleLength = 60;

constexpr std::array kEndings{
    std::pair{Ending::Complete, "complete"},
    std::pair{Ending::Stopped, "stopped"},
    std::pair{Ending::TooLong, "tooLong"},
    std::pair{Ending::Refused, "refused"},
    std::pair{Ending::Interrupted, "interrupted"},
};

QString nameOf(Ending ending) {
    const auto* found = std::ranges::find(kEndings, ending, &std::pair<Ending, const char*>::first);
    return QString::fromLatin1(found->second);
}

Ending endingNamed(const QString& name) {
    const auto* found = std::ranges::find_if(kEndings, [&](const auto& entry) { return name == QLatin1String{entry.second}; });
    return found != kEndings.end() ? found->first : Ending::Complete;
}

const QString kId = QStringLiteral("id");
const QString kName = QStringLiteral("name");

QJsonArray toolsToJson(const std::vector<ToolSpec>& tools) {
    QJsonArray out;
    for (const auto& tool : tools) {
        out.append(QJsonObject{
            {kName, tool.name}, {QStringLiteral("description"), tool.description}, {QStringLiteral("parameters"), tool.parameters}
        });
    }
    return out;
}

std::vector<ToolSpec> toolsFrom(const QJsonArray& json) {
    std::vector<ToolSpec> out;
    for (const auto& tool : json) {
        out.push_back({
            tool[kName].toString(), tool[QStringLiteral("description")].toString(), tool[QStringLiteral("parameters")].toObject()
        });
    }
    return out;
}

QJsonArray callsToJson(const std::vector<ToolCall>& calls) {
    QJsonArray out;
    for (const auto& call : calls) {
        out.append(QJsonObject{{kId, call.id}, {kName, call.name}, {QStringLiteral("arguments"), call.arguments}});
    }
    return out;
}

std::vector<ToolCall> callsFrom(const QJsonArray& json) {
    std::vector<ToolCall> out;
    for (const auto& call : json) {
        out.push_back({call[kId].toString(), call[kName].toString(), call[QStringLiteral("arguments")].toObject()});
    }
    return out;
}

QString inBase64(const QByteArray& picture) { return QString::fromLatin1(picture.toBase64()); }
QByteArray fromBase64(const QString& written) { return QByteArray::fromBase64(written.toLatin1()); }

const QString kType = QStringLiteral("type");
const QString kData = QStringLiteral("data");

QJsonArray picturesToJson(const std::vector<ChatPicture>& pictures, const WritePicture& write) {
    QJsonArray out;
    for (const auto& picture : pictures) {
        out.append(QJsonObject{{kType, picture.type}, {kData, write(picture.data)}});
    }
    return out;
}

std::vector<ChatPicture> picturesFrom(const QJsonArray& json, const ReadPicture& read) {
    std::vector<ChatPicture> out;
    for (const auto& picture : json) {
        if (auto data = read(picture[kData].toString()); !data.isEmpty()) { // the file may have been deleted
            out.push_back({std::move(data), picture[kType].toString()});
        }
    }
    return out;
}

QJsonArray resultsToJson(const std::vector<ToolResult>& results, const WritePicture& write) {
    QJsonArray out;
    for (const auto& result : results) {
        QJsonObject json{
            {kId, result.id}, {kName, result.name}, {QStringLiteral("text"), result.text}, {QStringLiteral("failed"), result.failed}
        };
        if (!result.picture.isEmpty()) {
            json.insert(QStringLiteral("picture"), write(result.picture));
        }
        out.append(json);
    }
    return out;
}

std::vector<ToolResult> resultsFrom(const QJsonArray& json, const ReadPicture& read) {
    std::vector<ToolResult> out;
    for (const auto& result : json) {
        out.push_back({
            result[kId].toString(), result[kName].toString(), result[QStringLiteral("text")].toString(),
            result[QStringLiteral("failed")].toBool(), read(result[QStringLiteral("picture")].toString())
        });
    }
    return out;
}

QJsonObject usageToJson(const ChatUsage& usage) {
    QJsonObject out{{QStringLiteral("sent"), usage.sent}, {QStringLiteral("received"), usage.received}};
    if (usage.dollars) {
        out.insert(QStringLiteral("dollars"), *usage.dollars);
    }
    return out;
}

ChatUsage usageFrom(const QJsonObject& json) {
    const auto dollars = json.value(QStringLiteral("dollars"));
    return {
        json.value(QStringLiteral("sent")).toInteger(), json.value(QStringLiteral("received")).toInteger(),
        dollars.isDouble() ? std::optional{dollars.toDouble()} : std::nullopt
    };
}

/// Not the results of the tools.
bool isQuestion(const ChatMessage& message) { return message.author == Author::User && message.results.empty(); }

QString titleFrom(const QString& text) {
    const QString line = text.trimmed().section(QLatin1Char{'\n'}, 0, 0).simplified();
    return line.size() <= kTitleLength ? line : line.first(kTitleLength - 1).trimmed() + QChar{0x2026};
}

} // namespace

Conversation Conversation::begin(QString instructions, std::vector<ToolSpec> tools) {
    return {QUuid::createUuid().toString(QUuid::WithoutBraces), {}, QDateTime::currentDateTimeUtc(), std::move(instructions), std::move(tools), {}};
}

void Conversation::add(ChatMessage message) {
    if (title.isEmpty() && message.author == Author::User) {
        title = titleFrom(message.text);
    }
    changed = QDateTime::currentDateTimeUtc();
    messages.push_back(std::move(message));
}

void Conversation::leaveOutLastQuestion() {
    for (auto& message : std::views::reverse(messages)) {
        message.leftOut = true;
        if (isQuestion(message)) {
            return;
        }
    }
}

bool Conversation::endsWithQuestion() const {
    return !messages.empty() && messages.back().author == Author::User && !messages.back().leftOut;
}

ChatUsage Conversation::usage() const {
    ChatUsage out;
    for (const auto& message : messages) {
        out += message.usage;
    }
    return out;
}

ChatUsage Conversation::usageSinceQuestion(std::size_t message) const {
    ChatUsage out;
    for (std::size_t i = message + 1; i-- > 0;) {
        out += messages[i].usage;
        if (isQuestion(messages[i])) {
            break;
        }
    }
    return out;
}

QString sentText(const ChatMessage& message) {
    return message.context.isEmpty() ? message.text : message.text + QStringLiteral("\n\n") + message.context;
}

QJsonObject toJson(const Conversation& conversation, const WritePicture& write) {
    const auto writes = write ? write : WritePicture{&inBase64};
    QJsonArray messages;
    for (const auto& message : conversation.messages) {
        QJsonObject json{
            {QStringLiteral("author"), message.author == Author::User ? QStringLiteral("user") : QStringLiteral("assistant")},
            {QStringLiteral("text"), message.text},
        };
        if (message.author == Author::Assistant) {
            json.insert(QStringLiteral("blocks"), message.blocks);
            json.insert(QStringLiteral("provider"), message.provider);
            json.insert(QStringLiteral("model"), message.model);
            json.insert(QStringLiteral("ending"), nameOf(message.ending));
        }
        if (!message.calls.empty()) {
            json.insert(QStringLiteral("calls"), callsToJson(message.calls));
        }
        if (!message.results.empty()) {
            json.insert(QStringLiteral("results"), resultsToJson(message.results, writes));
        }
        if (!message.pictures.empty()) {
            json.insert(QStringLiteral("pictures"), picturesToJson(message.pictures, writes));
        }
        if (!message.context.isEmpty()) {
            json.insert(QStringLiteral("context"), message.context);
        }
        if (message.usage.tokens() > 0) {
            json.insert(QStringLiteral("usage"), usageToJson(message.usage));
        }
        if (message.leftOut) {
            json.insert(QStringLiteral("leftOut"), true);
        }
        messages.append(json);
    }
    return {
        {QStringLiteral("version"), kVersion},
        {QStringLiteral("id"), conversation.id},
        {QStringLiteral("title"), conversation.title},
        {QStringLiteral("changed"), conversation.changed.toString(Qt::ISODateWithMs)},
        {QStringLiteral("instructions"), conversation.instructions},
        {QStringLiteral("tools"), toolsToJson(conversation.tools)},
        {QStringLiteral("messages"), messages},
    };
}

std::optional<Conversation> conversationFromJson(const QJsonObject& json, const ReadPicture& read) {
    const auto reads = read ? read : ReadPicture{&fromBase64};
    if (json.value(QStringLiteral("version")).toInt() != kVersion || !json.value(QStringLiteral("messages")).isArray()) {
        return std::nullopt;
    }
    Conversation out{
        json.value(QStringLiteral("id")).toString(),
        json.value(QStringLiteral("title")).toString(),
        QDateTime::fromString(json.value(QStringLiteral("changed")).toString(), Qt::ISODateWithMs),
        json.value(QStringLiteral("instructions")).toString(),
        toolsFrom(json.value(QStringLiteral("tools")).toArray()),
        {},
    };
    for (const auto& value : json.value(QStringLiteral("messages")).toArray()) {
        const auto message = value.toObject();
        const bool answered = message.value(QStringLiteral("author")).toString() == QStringLiteral("assistant");
        out.messages.push_back({
            answered ? Author::Assistant : Author::User,
            message.value(QStringLiteral("text")).toString(),
            message.value(QStringLiteral("blocks")).toArray(),
            message.value(QStringLiteral("provider")).toString(),
            message.value(QStringLiteral("model")).toString(),
            endingNamed(message.value(QStringLiteral("ending")).toString()),
            message.value(QStringLiteral("leftOut")).toBool(),
            callsFrom(message.value(QStringLiteral("calls")).toArray()),
            resultsFrom(message.value(QStringLiteral("results")).toArray(), reads),
            message.value(QStringLiteral("context")).toString(),
            picturesFrom(message.value(QStringLiteral("pictures")).toArray(), reads),
            usageFrom(message.value(QStringLiteral("usage")).toObject()),
        });
    }
    if (out.id.isEmpty() || !out.changed.isValid()) {
        return std::nullopt;
    }
    return out;
}

} // namespace pongocad::assistant
