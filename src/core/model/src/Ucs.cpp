#include <pongocad/core/model/Ucs.hpp>

#include <pongocad/core/model/Names.hpp>

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Document.hpp>

#include <algorithm>
#include <limits>
#include <variant>

namespace pongocad::core::model {

namespace geo = geometry;
using geo::Vec2;

bool Ucs::isWorld() const noexcept {
    return *this == Ucs{};
}

bool Ucs::isTurned() const noexcept {
    return angle.radians() != 0.0;
}

Vec2 Ucs::directionToWorld(const Vec2& direction) const noexcept {
    return isTurned() ? direction.rotated(angle) : direction;
}

Vec2 Ucs::directionFromWorld(const Vec2& direction) const noexcept {
    return isTurned() ? direction.rotated(-angle) : direction;
}

Vec2 Ucs::toWorld(const Vec2& point) const noexcept {
    return origin + directionToWorld(point);
}

Vec2 Ucs::fromWorld(const Vec2& point) const noexcept {
    return directionFromWorld(point - origin);
}

geo::Polyline Ucs::rectangle(const Vec2& cornerA, const Vec2& cornerB) const {
    if (!isTurned()) {
        return geo::Polyline::makeRectangle(cornerA, cornerB);
    }
    auto out = geo::Polyline::makeRectangle(fromWorld(cornerA), fromWorld(cornerB));
    for (auto& vertex : out.vertices) {
        vertex.position = toWorld(vertex.position);
    }
    return out;
}

bool Ucs::operator==(const Ucs& other) const noexcept {
    return origin.x == other.origin.x && origin.y == other.origin.y && angle.radians() == other.angle.radians();
}

UcsState UcsState::changedTo(const Ucs& next) const {
    auto out = *this;
    out.previous.push_back(current);
    if (out.previous.size() > kMostPrevious) {
        out.previous.erase(out.previous.begin());
    }
    out.current = next;
    return out;
}

UcsState UcsState::savedAs(const std::string& name) const {
    auto out = *this;
    const auto same = std::ranges::find_if(out.named, [&](const auto& saved) { return sameName(saved.name, name); });
    if (same != out.named.end()) {
        *same = {name, current};
    } else {
        out.named.push_back({name, current});
    }
    return out;
}

std::string UcsState::nameOfCurrent() const {
    const auto same = std::ranges::find(named, current, &NamedUcs::ucs);
    return same != named.end() ? same->name : std::string{};
}

namespace {

Ucs along(const Vec2& origin, const Vec2& direction) {
    return {origin, direction.angle().normalizedTwoPi()};
}

std::optional<Ucs> ofSegment(const geo::LineSegment& line, const Vec2& at) {
    if (geo::areClose(line.start, line.end)) {
        return std::nullopt;
    }
    const bool fromStart = at.distanceTo(line.start) <= at.distanceTo(line.end);
    return fromStart ? along(line.start, line.end - line.start) : along(line.end, line.start - line.end);
}

/// A circle has no direction of its own: X goes to the place pointed at.
Ucs ofCentre(const Vec2& centre, const Vec2& at) {
    return geo::areClose(centre, at) ? Ucs{centre, {}} : along(centre, at - centre);
}

/// The side of a polyline nearest to the place pointed at.
std::optional<Ucs> ofNearestPart(const EntityGeometry& geometry, const Vec2& at) {
    std::optional<Ucs> best;
    double nearest = std::numeric_limits<double>::max();
    for (const auto& part : explodeGeometry(geometry)) {
        const double distance = std::visit([&](const auto& shape) { return shape.distanceToPoint(at); }, part);
        if (distance < nearest) {
            if (auto found = ucsOf(part, at)) {
                nearest = distance;
                best = found;
            }
        }
    }
    return best;
}

} // namespace

std::optional<Ucs> ucsOf(const EntityGeometry& geometry, const Vec2& at) {
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        return ofSegment(*line, at);
    }
    if (const auto* endless = std::get_if<geo::ConstructionLine>(&geometry)) {
        return along(endless->base, endless->direction);
    }
    if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        return ofCentre(circle->center, at);
    }
    if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        return ofCentre(arc->center, at);
    }
    if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
        return along(ellipse->center, ellipse->majorAxis);
    }
    if (const auto* point = std::get_if<geo::Point>(&geometry)) {
        return Ucs{point->position, {}};
    }
    if (const auto* text = std::get_if<geo::Text>(&geometry)) {
        return Ucs{text->position, text->rotation.normalizedTwoPi()};
    }
    if (const auto* insert = std::get_if<Insert>(&geometry)) {
        return Ucs{insert->position, insert->rotation.normalizedTwoPi()};
    }
    if (const auto* table = std::get_if<geo::Table>(&geometry)) {
        return Ucs{table->position, table->rotation.normalizedTwoPi()};
    }
    if (const auto* image = std::get_if<RasterImage>(&geometry)) {
        return along(image->position, image->u);
    }
    if (std::holds_alternative<geo::Polyline>(geometry) || std::holds_alternative<geo::Region>(geometry)
        || std::holds_alternative<Multiline>(geometry)) {
        return ofNearestPart(geometry, at);
    }
    return std::nullopt;
}

std::string formatDirection(const Document& document, double radians) {
    return formatDirection(document.units(), radians - document.ucs().angle.radians());
}

std::string formatTurn(const Document& document, double radians) {
    return formatTurn(document.units(), radians - document.ucs().angle.radians());
}

std::optional<double> parseDirection(const Document& document, std::string_view text) {
    return parseDirection(document.units(), text).transform([&](double radians) {
        return radians + document.ucs().angle.radians();
    });
}

} // namespace pongocad::core::model
