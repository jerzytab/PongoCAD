#include <microcad/automation/ScriptTool.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include <QJsonArray>

#include <algorithm>
#include <utility>

namespace microcad::automation {

namespace geo = core::geometry;

ScriptTool::ScriptTool(Callbacks callbacks)
    : callbacks_{std::move(callbacks)} {}

ScriptTool::~ScriptTool() {
    callbacks_.ended();
}

void ScriptTool::done() {
    markFinished();
}

void ScriptTool::ask(tools::ToolHost& host, const QJsonObject& question) {
    const QString kind = question.value(QStringLiteral("kind")).toString();
    const auto value = question.value(QStringLiteral("default"));
    default_ = value.isNull() || value.isUndefined() ? std::nullopt : std::optional{value};
    base_.reset();
    points_.clear();
    keys_.clear();
    labels_.clear();
    if (const auto base = question.value(QStringLiteral("base")).toArray(); base.size() == 2) {
        base_ = geo::Vec2{base[0].toDouble(), base[1].toDouble()};
        points_.push_back(*base_); // "@10,0" counts from there
    }
    for (const auto& key : question.value(QStringLiteral("keys")).toArray()) {
        keys_.push_back(key.toString());
    }
    for (const auto& label : question.value(QStringLiteral("labels")).toArray()) {
        labels_.push_back(label.toString().toUpper());
    }
    asked_ = kind == QStringLiteral("point")    ? Asked::Point
             : kind == QStringLiteral("number") ? Asked::Number
             : kind == QStringLiteral("text")   ? Asked::Text
             : kind == QStringLiteral("choice") ? Asked::Choice
                                                : Asked::Objects;
    if (asked_ == Asked::Objects) {
        if (!std::exchange(askedForObjects_, true) && !host.selection().empty()) {
            start(host);
            return;
        }
        host.clearSelection();
    }
    host.prompt(tools::Message::verbatim(question.value(QStringLiteral("prompt")).toString().toStdString()));
}

void ScriptTool::reply(const QJsonValue& value) {
    asked_ = Asked::Nothing;
    base_.reset();
    callbacks_.answer(value);
}

void ScriptTool::start(tools::ToolHost& host) {
    if (asked_ != Asked::Objects) {
        return;
    }
    QJsonArray ids;
    for (const auto id : host.selection()) {
        ids.append(static_cast<qint64>(id.value));
    }
    host.clearSelection();
    reply(ids);
}

void ScriptTool::onPoint(tools::ToolHost& /*host*/, const geo::Vec2& point) {
    if (asked_ == Asked::Point) {
        reply(QJsonArray{point.x, point.y});
    }
}

bool ScriptTool::onNumber(tools::ToolHost& host, double value, const geo::Vec2& cursor) {
    if (asked_ == Asked::Number) {
        reply(value);
        return true;
    }
    if (asked_ == Asked::Point && base_ && !geo::areClose(*base_, cursor)) {
        onPoint(host, *base_ + (cursor - *base_).normalized() * value);
        return true;
    }
    return asked_ == Asked::Choice && onKeyword(host, QString::number(value, 'g', 15).toStdString());
}

bool ScriptTool::onKeyword(tools::ToolHost& /*host*/, std::string_view keyword) {
    if (asked_ != Asked::Choice) {
        return false;
    }
    const auto typed = QString::fromUtf8(keyword.data(), static_cast<qsizetype>(keyword.size())).toUpper();
    // The words before the letters: "B" may be a choice of its own.
    for (const auto* names : {&labels_, &keys_}) {
        if (const auto at = std::ranges::find(*names, typed); at != names->end()) {
            reply(static_cast<qint64>(at - names->begin()));
            return true;
        }
    }
    return false;
}

void ScriptTool::onText(tools::ToolHost& host, std::string_view line) {
    if (line.empty()) {
        finish(host);
    } else if (asked_ == Asked::Text) {
        reply(QString::fromUtf8(line.data(), static_cast<qsizetype>(line.size())));
    }
}

void ScriptTool::finish(tools::ToolHost& host) {
    if (asked_ == Asked::Nothing) {
        return; // the script is at work
    }
    if (default_) {
        reply(*default_);
    } else {
        cancel(host);
    }
}

tools::ToolPreview ScriptTool::preview(
    const core::model::Document& /*document*/,
    std::span<const core::model::EntityId> /*selection*/,
    const geo::Vec2& target
) const {
    tools::ToolPreview out;
    if (base_) {
        out.shapes.push_back({geo::LineSegment{*base_, target}});
    }
    if (asked_ != Asked::Nothing) {
        for (const auto* entity : callbacks_.added()) {
            out.shapes.push_back({entity->geometry, tools::PreviewStyle::Ghost});
        }
    }
    return out;
}

} // namespace microcad::automation
