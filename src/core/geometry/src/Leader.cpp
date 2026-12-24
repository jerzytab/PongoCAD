#include <microcad/core/geometry/Leader.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

namespace microcad::core::geometry {

namespace {

/// Away from the arrow, along the text.
Vec2 landingDirection(const Leader& leader) {
    const auto along = Vec2::fromPolar(1.0, readableAngle(leader.rotation));
    const auto& points = leader.points;
    const auto last = points.size() < 2 ? Vec2{} : points.back() - points[points.size() - 2];
    return last.dot(along) >= -kDefaultEps ? along : -along;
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

DimensionParts Leader::parts() const {
    DimensionParts out;
    for (std::size_t i = 1; i < points.size(); ++i) {
        out.lines.emplace_back(points[i - 1], points[i]);
    }
    const auto end = landingEnd();
    if (!text.empty() && !areClose(points.back(), end)) {
        out.lines.emplace_back(points.back(), end);
    }
    if (points.size() > 1 && style.arrowSize > 0.0 && !areClose(points[0], points[1])) {
        out.arrows.push_back(arrowTriangle(points[0], (points[1] - points[0]).normalized(), style.arrowSize * style.shownScale(annotation)));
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

Leader Leader::withGripMoved(std::size_t grip, const Vec2& to) const {
    auto out = *this;
    if (grip < out.points.size()) {
        out.points[grip] = to;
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

} // namespace microcad::core::geometry
