#include <opencad2d/tools/ToolInput.hpp>

#include <charconv>
#include <cmath>
#include <optional>
#include <system_error>

namespace opencad2d::tools {

namespace {

std::string_view trim(std::string_view text) noexcept {
    const auto first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = text.find_last_not_of(" \t");
    return text.substr(first, last - first + 1);
}

std::optional<double> parseNumber(std::string_view text) noexcept {
    text = trim(text);
    if (text.starts_with('+')) {
        text.remove_prefix(1);
    }
    if (text.empty()) {
        return std::nullopt;
    }
    double value = 0.0;
    const auto* end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, value);
    if (ec != std::errc{} || ptr != end || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

/// Splits "a<sep>b" into two numbers.
std::optional<std::pair<double, double>> parsePair(std::string_view text, char separator) noexcept {
    const auto pos = text.find(separator);
    if (pos == std::string_view::npos || text.find(separator, pos + 1) != std::string_view::npos) {
        return std::nullopt;
    }
    const auto a = parseNumber(text.substr(0, pos));
    const auto b = parseNumber(text.substr(pos + 1));
    if (!a || !b) {
        return std::nullopt;
    }
    return std::pair{*a, *b};
}

} // namespace

ParsedInput parseToolInput(std::string_view text) {
    text = trim(text);
    const bool relative = text.starts_with('@');
    const auto body = relative ? text.substr(1) : text;

    if (body.find('<') != std::string_view::npos) {
        if (const auto polar = parsePair(body, '<')) {
            return PolarInput{polar->first, polar->second};
        }
        return InvalidInput{};
    }
    if (body.find(',') != std::string_view::npos) {
        if (const auto pair = parsePair(body, ',')) {
            const core::geometry::Vec2 v{pair->first, pair->second};
            if (relative) {
                return RelativePointInput{v};
            }
            return AbsolutePointInput{v};
        }
        return InvalidInput{};
    }
    if (!relative) {
        if (const auto number = parseNumber(body)) {
            return NumberInput{*number};
        }
    }
    if (relative || text.empty()) {
        return InvalidInput{};
    }
    return KeywordInput{std::string{text}};
}

bool applyTypedInput(Tool& tool, ToolHost& host, std::string_view text, const core::geometry::Vec2& cursorTarget) {
    const auto parsed = parseToolInput(text);
    const auto last = tool.lastPoint();

    if (const auto* polar = std::get_if<PolarInput>(&parsed)) {
        if (!last) {
            return false;
        }
        tool.onPoint(host, *last + core::geometry::Vec2::fromPolar(
            polar->distance, core::geometry::Angle::fromDegrees(polar->angleDegrees)
        ));
        return true;
    }
    if (const auto* rel = std::get_if<RelativePointInput>(&parsed)) {
        tool.onPoint(host, last ? *last + rel->delta : rel->delta);
        return true;
    }
    if (const auto* abs = std::get_if<AbsolutePointInput>(&parsed)) {
        const bool asOffset = last.has_value() && tool.treatsPairAsRelative();
        tool.onPoint(host, asOffset ? *last + abs->point : abs->point);
        return true;
    }
    if (const auto* number = std::get_if<NumberInput>(&parsed)) {
        return tool.onNumber(host, number->value, cursorTarget);
    }
    if (const auto* keyword = std::get_if<KeywordInput>(&parsed)) {
        return tool.onKeyword(host, keyword->keyword);
    }
    return false;
}

} // namespace opencad2d::tools
