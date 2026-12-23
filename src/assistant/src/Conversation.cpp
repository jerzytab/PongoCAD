#include <microcad/assistant/Conversation.hpp>

#include <QUuid>

#include <algorithm>
#include <array>
#include <iterator>
#include <ranges>
#include <utility>

namespace microcad::assistant {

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

QString titleFrom(const QString& text) {
    const QString line = text.trimmed().section(QLatin1Char{'\n'}, 0, 0).simplified();
    return line.size() <= kTitleLength ? line : line.first(kTitleLength - 1).trimmed() + QChar{0x2026};
}

} // namespace

Conversation Conversation::begin(QString instructions) {
    return {QUuid::createUuid().toString(QUuid::WithoutBraces), {}, QDateTime::currentDateTimeUtc(), std::move(instructions), {}};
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
        if (message.author == Author::User) {
            return;
        }
    }
}

bool Conversation::endsWithQuestion() const {
    return !messages.empty() && messages.back().author == Author::User && !messages.back().leftOut;
}

QJsonObject toJson(const Conversation& conversation) {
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
        {QStringLiteral("messages"), messages},
    };
}

std::optional<Conversation> conversationFromJson(const QJsonObject& json) {
    if (json.value(QStringLiteral("version")).toInt() != kVersion || !json.value(QStringLiteral("messages")).isArray()) {
        return std::nullopt;
    }
    Conversation out{
        json.value(QStringLiteral("id")).toString(),
        json.value(QStringLiteral("title")).toString(),
        QDateTime::fromString(json.value(QStringLiteral("changed")).toString(), Qt::ISODateWithMs),
        json.value(QStringLiteral("instructions")).toString(),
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
        });
    }
    if (out.id.isEmpty() || !out.changed.isValid()) {
        return std::nullopt;
    }
    return out;
}

} // namespace microcad::assistant
