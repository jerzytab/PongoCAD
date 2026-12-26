#include <pongocad/tools/ToolInput.hpp>

#include <pongocad/core/geometry/Angle.hpp>

#include <optional>

namespace pongocad::tools {

namespace {

using core::model::DrawingUnits;

std::string_view trim(std::string_view text) noexcept {
    const auto first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = text.find_last_not_of(" \t");
    return text.substr(first, last - first + 1);
}

constexpr double degreesOf(double radians) noexcept {
    return radians * 180.0 / core::geometry::kPi;
}

/// "x,y"
std::optional<core::geometry::Vec2> parsePoint(std::string_view text, const DrawingUnits& units) {
    const auto comma = text.find(',');
    if (text.find(',', comma + 1) != std::string_view::npos) {
        return std::nullopt;
    }
    const auto x = core::model::parseLength(units, text.substr(0, comma));
    const auto y = core::model::parseLength(units, text.substr(comma + 1));
    return x && y ? std::optional{core::geometry::Vec2{*x, *y}} : std::nullopt;
}

} // namespace

ParsedInput parseToolInput(std::string_view text, const DrawingUnits& units, NumberKind kind) {
    text = trim(text);
    const bool relative = text.starts_with('@');
    auto body = relative ? text.substr(1) : text;
    const bool world = body.starts_with('*') && body.find_first_of(",<") != std::string_view::npos;
    if (world) {
        body.remove_prefix(1);
    }

    if (const auto mark = body.find('<'); mark != std::string_view::npos && !body.starts_with("<<")) {
        const auto distance = core::model::parseLength(units, body.substr(0, mark));
        // In "10<<45" both marks belong to the angle.
        const bool absolute = body.substr(mark + 1).starts_with('<');
        const auto angle = core::model::parseDirection(units, body.substr(absolute ? mark : mark + 1));
        return distance && angle ? ParsedInput{PolarInput{*distance, degreesOf(*angle), world}} : InvalidInput{};
    }
    if (body.contains(',')) {
        const auto point = parsePoint(body, units);
        if (!point) {
            return InvalidInput{};
        }
        return relative ? ParsedInput{RelativePointInput{*point, world}} : AbsolutePointInput{*point, world};
    }
    if (relative || text.empty()) {
        return InvalidInput{};
    }
    if (kind == NumberKind::Length) {
        if (const auto number = core::model::parseLength(units, body)) {
            return NumberInput{*number};
        }
    } else if (const auto angle = kind == NumberKind::Direction ? core::model::parseDirection(units, body)
                                                                : core::model::parseTurn(units, body)) {
        return NumberInput{degreesOf(*angle)};
    }
    return KeywordInput{std::string{text}};
}

bool applyTypedInput(Tool& tool, ToolHost& host, std::string_view text, const core::geometry::Vec2& cursorTarget) {
    const auto parsed = parseToolInput(text, host.document().units(), tool.numberKind());
    const auto last = tool.lastPoint();
    const auto ucs = host.document().ucs();
    const auto along = [&](const core::geometry::Vec2& delta, bool world) { return world ? delta : ucs.directionToWorld(delta); };

    if (const auto* polar = std::get_if<PolarInput>(&parsed)) {
        if (!last) {
            return false;
        }
        tool.onPoint(host, *last + along(core::geometry::Vec2::fromPolar(
            polar->distance, core::geometry::Angle::fromDegrees(polar->angleDegrees)
        ), polar->world));
        return true;
    }
    if (const auto* rel = std::get_if<RelativePointInput>(&parsed)) {
        const auto delta = along(rel->delta, rel->world);
        tool.onPoint(host, last ? *last + delta : delta);
        return true;
    }
    if (const auto* abs = std::get_if<AbsolutePointInput>(&parsed)) {
        const bool asOffset = last.has_value() && tool.treatsPairAsRelative() && !abs->world;
        tool.onPoint(host, asOffset ? *last + along(abs->point, false) : abs->world ? abs->point : ucs.toWorld(abs->point));
        return true;
    }
    if (const auto* number = std::get_if<NumberInput>(&parsed)) {
        const double turned = tool.numberKind() == NumberKind::Direction ? ucs.angle.degrees() : 0.0;
        return tool.onNumber(host, number->value + turned, cursorTarget);
    }
    if (const auto* keyword = std::get_if<KeywordInput>(&parsed)) {
        const auto known = host.settings().choices.keyword(keyword->keyword);
        return !known.empty() && tool.onKeyword(host, known);
    }
    return false;
}

} // namespace pongocad::tools
