#include <pongocad/core/geometry/Leader.hpp>

#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <iterator>
#include <ranges>
#include <utility>

namespace pongocad::core::geometry {

namespace {

/// Away from the arrow, along the text.
Vec2 landingDirection(const Leader& leader, const std::vector<Vec2>& points) {
    const auto along = Vec2::fromPolar(1.0, readableAngle(leader.rotation));
    const auto last = points.size() < 2 ? Vec2{} : points.back() - points[points.size() - 2];
    return last.dot(along) >= -kDefaultEps ? along : -along;
}

Vec2 landingDirection(const Leader& leader) {
    return landingDirection(leader, leader.points);
}

} // namespace

double LeaderStyle::shownScale(const Annotation& of) const noexcept {
    return of.isOn() ? of.unitsPerMm() : scale;
}

double LeaderStyle::shownTextHeight(const Annotation& of) const noexcept {
    return textStyle.fixedHeight > 0.0 ? textStyle.fixedHeight * of.unitsPerMm() : textHeight * shownScale(of);
}

bool LeaderStyle::operator==(const LeaderStyle& other) const noexcept {
    return name == other.name && isClose(arrowSize, other.arrowSize) && isClose(textHeight, other.textHeight)
        && isClose(textGap, other.textGap) && isClose(scale, other.scale) && textStyle == other.textStyle
        && annotative == other.annotative;
}

LeaderStyle leaderStyleOf(const DimensionStyle& style) {
    return {style.name, style.arrowSize, style.textHeight, style.textGap, style.scale, style.textStyle, style.annotative};
}

LeaderStyle firstLeaderStyle(const DimensionStyle& current) {
    auto style = leaderStyleOf(current);
    LeaderStyle usual;
    usual.name = style.name;
    return style == usual ? LeaderStyle{} : style;
}

Vec2 Leader::landingEnd() const {
    if (points.empty()) {
        return {};
    }
    return text.empty() ? points.back() : points.back() + landingDirection(*this) * (style.arrowSize * style.shownScale(annotation));
}

std::vector<std::vector<Vec2>> Leader::lines() const {
    std::vector<std::vector<Vec2>> out{points};
    for (const auto& branch : branches) {
        out.push_back(branch);
        if (!points.empty()) {
            out.back().push_back(points.back());
        }
    }
    return out;
}

Leader Leader::withLines(std::vector<std::vector<Vec2>> lines) const {
    auto out = *this;
    // The text is on the side the first line comes to it from. One that keeps it there goes first.
    const auto side = landingDirection(*this);
    const auto same = std::ranges::find_if(lines, [&](const auto& line) { return landingDirection(*this, line).dot(side) > 0.0; });
    if (same != lines.end()) {
        std::rotate(lines.begin(), same, same + 1);
    }
    out.points = std::move(lines.front());
    out.branches.clear();
    for (auto& line : lines | std::views::drop(1)) {
        line.pop_back();
        out.branches.push_back(std::move(line));
    }
    return out;
}

DimensionParts Leader::parts() const {
    DimensionParts out;
    for (const auto& line : lines()) {
        for (std::size_t i = 1; i < line.size(); ++i) {
            out.lines.emplace_back(line[i - 1], line[i]);
        }
        if (line.size() > 1 && style.arrowSize > 0.0 && !areClose(line[0], line[1])) {
            out.arrows.push_back(arrowTriangle(line[0], (line[1] - line[0]).normalized(), style.arrowSize * style.shownScale(annotation)));
        }
    }
    const auto end = landingEnd();
    if (!text.empty() && !areClose(points.back(), end)) {
        out.lines.emplace_back(points.back(), end);
    }
    const auto away = landingDirection(*this);
    const auto angle = readableAngle(rotation);
    out.textAnchor = end;
    out.text.style = style.textStyle;
    out.text.height = style.shownTextHeight(annotation);
    out.text.content = text;
    out.text.rotation = angle.normalizedTwoPi();
    out.text.alignH = away.dot(Vec2::fromPolar(1.0, angle)) > 0.0 ? TextAlignH::Left : TextAlignH::Right;
    out.text.alignV = TextAlignV::Middle;
    out.text.position = text.empty() ? end : end + away * (style.textGap * style.shownScale(annotation));
    return out;
}

std::vector<Vec2> Leader::gripPoints() const {
    auto out = points;
    for (const auto& branch : branches) {
        std::ranges::copy(branch, std::back_inserter(out));
    }
    return out;
}

Leader Leader::withGripMoved(std::size_t grip, const Vec2& to) const {
    auto out = *this;
    if (grip < out.points.size()) {
        out.points[grip] = to;
        return out;
    }
    grip -= out.points.size();
    for (auto& branch : out.branches) {
        if (grip < branch.size()) {
            branch[grip] = to;
            break;
        }
        grip -= branch.size();
    }
    return out;
}

BoundingBox Leader::boundingBox() const {
    return parts().boundingBox();
}

Vec2 Leader::closestPoint(const Vec2& point) const {
    return parts().closestPoint(point);
}

double Leader::distanceToPoint(const Vec2& point) const {
    return closestPoint(point).distanceTo(point);
}

} // namespace pongocad::core::geometry
