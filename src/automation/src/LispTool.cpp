#include <pongocad/automation/LispTool.hpp>

#include <pongocad/core/geometry/Tolerance.hpp>

#include "Said.hpp"

#include <QStringList>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace pongocad::automation {

namespace geo = core::geometry;
using Kind = lisp::Question::Kind;

namespace {

/// "eXit" takes X and EXIT, "LType,LT" also what follows the comma.
bool means(const QString& keyword, const QString& typed) {
    const auto parts = keyword.split(QLatin1Char{','});
    const QString& word = parts.front();
    const QString upper = word.toUpper();
    if (typed == upper || (parts.size() > 1 && typed == parts[1].toUpper())) {
        return true;
    }
    const auto isCapital = [](QChar c) { return c.isUpper() || c.isDigit(); };
    const auto first = std::ranges::find_if(word, isCapital);
    const auto last = std::find_if_not(first, word.end(), isCapital);
    const auto begin = first - word.begin();
    const auto length = last - first;
    if (length == 0) {
        return false;
    }
    return typed == word.mid(begin, length) || (typed.size() >= begin + length && upper.startsWith(typed));
}

} // namespace

LispTool::LispTool(lisp::Question question, std::function<void(const lisp::Answer&)> answer, std::function<void()> left)
    : question_{std::move(question)}, answer_{std::move(answer)}, left_{std::move(left)} {}

LispTool::~LispTool() {
    if (!answered_) {
        left_();
    }
}

bool LispTool::acquiresPoints() const noexcept {
    return question_.kind == Kind::Point || question_.kind == Kind::Corner || question_.kind == Kind::Distance || question_.kind == Kind::Angle;
}

tools::NumberKind LispTool::numberKind() const noexcept {
    return question_.kind == Kind::Angle ? tools::NumberKind::Direction : tools::NumberKind::Length;
}

std::optional<geo::Vec2> LispTool::trackingBase() const noexcept { return lastPoint(); }

std::string LispTool::prompt() const {
    QString text = QString::fromStdString(question_.prompt).simplified();
    while (text.endsWith(QLatin1Char{':'}) || text.endsWith(QLatin1Char{' '})) {
        text.chop(1);
    }
    if (text.isEmpty()) {
        text = question_.kind == Kind::Object ? said("Select an object") : acquiresPoints() ? said("Specify a point") : said("Enter a value");
    }
    if (!question_.keywords.empty() && !text.contains(QLatin1Char{'['})) {
        QStringList names;
        for (const auto& word : question_.keywords) {
            names.append(QString::fromStdString(word).section(QLatin1Char{','}, 0, 0));
        }
        text += QStringLiteral(" [%1]").arg(names.join(QLatin1Char{'/'}));
    }
    return (text + QLatin1Char{':'}).toStdString();
}

void LispTool::start(tools::ToolHost& host) {
    if (question_.kind == Kind::Objects) {
        std::vector<lisp::ObjectName> chosen;
        std::ranges::transform(host.selection(), std::back_inserter(chosen), [](auto id) { return lisp::ObjectName{.id = id.value}; });
        host.clearSelection();
        reply(chosen.empty() ? lisp::Answer{} : lisp::Answer{std::move(chosen)});
        return;
    }
    if (question_.base) {
        points_.push_back(host.document().ucs().toWorld({(*question_.base)[0], (*question_.base)[1]}));
    }
    host.prompt(tools::Message::verbatim(prompt()));
}

void LispTool::reply(const lisp::Answer& answer) {
    answered_ = true;
    markFinished();
    answer_(answer);
}

bool LispTool::takeNumber(double value) {
    if ((question_.notZero && value == 0.0) || (question_.notNegative && value < 0.0)) {
        return false;
    }
    reply(value);
    return true;
}

void LispTool::onPoint(tools::ToolHost& host, const geo::Vec2& point) {
    const auto ucs = host.document().ucs();
    if (question_.kind == Kind::Object) {
        const auto own = ucs.fromWorld(point);
        const lisp::Point at{own.x, own.y, 0.0};
        const auto id = host.pickEntity(point);
        reply(id ? lisp::Answer{lisp::Pointed{lisp::ObjectName{.id = id->value}, at}} : lisp::Answer{at});
        return;
    }
    if (question_.kind == Kind::Point || question_.kind == Kind::Corner) {
        const auto own = ucs.fromWorld(point);
        reply(lisp::Point{own.x, own.y, 0.0});
        return;
    }
    if (question_.kind != Kind::Distance && question_.kind != Kind::Angle) {
        return;
    }
    const auto from = lastPoint();
    if (!from) {
        points_.push_back(point);
        host.prompt(tools::Message::verbatim(said("Specify the second point:").toStdString()));
        return;
    }
    const auto along = point - *from;
    if (question_.kind == Kind::Distance) {
        (void)takeNumber(along.length());
    } else {
        const double turn = std::remainder(along.angle().radians() - ucs.angle.radians(), 2.0 * geo::kPi);
        (void)takeNumber(turn < 0.0 ? turn + 2.0 * geo::kPi : turn);
    }
}

bool LispTool::onNumber(tools::ToolHost& host, double value, const geo::Vec2& cursor) {
    switch (question_.kind) {
        case Kind::Point:
        case Kind::Corner:
            if (const auto from = lastPoint(); from && !geo::areClose(*from, cursor)) {
                onPoint(host, *from + (cursor - *from).normalized() * value);
                return true;
            }
            return false;
        case Kind::Angle: return takeNumber(geo::Angle::fromDegrees(value - host.document().ucs().angle.degrees()).radians());
        case Kind::Integer: return value == std::round(value) && takeNumber(value);
        case Kind::Distance:
        case Kind::Real: return takeNumber(value);
        case Kind::Keyword: return onKeyword(host, QString::number(value, 'g', 15).toStdString());
        case Kind::Text:
        case Kind::Object:
        case Kind::Objects: return false;
    }
    return false;
}

bool LispTool::onKeyword(tools::ToolHost& /*host*/, std::string_view keyword) {
    const auto typed = QString::fromUtf8(keyword.data(), static_cast<qsizetype>(keyword.size())).toUpper();
    const auto found = std::ranges::find_if(question_.keywords, [&](const auto& word) { return means(QString::fromStdString(word), typed); });
    if (found != question_.keywords.end()) {
        reply(*found);
        return true;
    }
    if (question_.anyText) {
        reply(std::string{keyword});
    }
    return question_.anyText;
}

void LispTool::onText(tools::ToolHost& /*host*/, std::string_view line) { reply(std::string{line}); }

void LispTool::finish(tools::ToolHost& host) {
    if (question_.needsAnswer) {
        host.prompt(tools::Message::verbatim(prompt()));
    } else {
        reply({});
    }
}

tools::ToolPreview LispTool::preview(
    const core::model::Document& document, std::span<const core::model::EntityId> /*selection*/, const geo::Vec2& target
) const {
    tools::ToolPreview out;
    const auto from = lastPoint();
    if (!from) {
        return out;
    }
    if (question_.kind == Kind::Corner) {
        const auto ucs = document.ucs();
        const auto a = ucs.fromWorld(*from);
        const auto b = ucs.fromWorld(target);
        const auto side = [&](const geo::Vec2& p, const geo::Vec2& q) {
            out.shapes.push_back({geo::LineSegment{ucs.toWorld(p), ucs.toWorld(q)}});
        };
        side(a, {b.x, a.y});
        side({b.x, a.y}, b);
        side(b, {a.x, b.y});
        side({a.x, b.y}, a);
    } else {
        out.shapes.push_back({geo::LineSegment{*from, target}});
    }
    return out;
}

} // namespace pongocad::automation
