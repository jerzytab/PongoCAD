#include <microcad/core/commands/Audit.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>

namespace microcad::core::commands {

namespace {

namespace geo = geometry;

bool isBlank(const geo::Text& text) {
    return !text.attribute && std::string_view{text.content}.find_first_not_of(" \t\r\n") == std::string_view::npos;
}

bool isFinite(const geo::BoundingBox& box) {
    return std::isfinite(box.min.x) && std::isfinite(box.min.y) && std::isfinite(box.max.x) && std::isfinite(box.max.y);
}

bool isEmpty(const model::EntityGeometry& geometry) {
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        return !isFinite(line->boundingBox()) || geo::areClose(line->start, line->end);
    }
    if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        return !isFinite(circle->boundingBox()) || circle->radius <= geo::kDefaultEps;
    }
    if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        return !isFinite(arc->boundingBox()) || arc->radius <= geo::kDefaultEps;
    }
    if (const auto* polyline = std::get_if<geo::Polyline>(&geometry)) {
        return polyline->vertices.empty() || !isFinite(polyline->boundingBox())
            || std::ranges::all_of(polyline->vertices, [&](const geo::PolylineVertex& vertex) {
                   return geo::areClose(vertex.position, polyline->vertices.front().position);
               });
    }
    if (const auto* text = std::get_if<geo::Text>(&geometry)) {
        return isBlank(*text);
    }
    return false;
}

/// Equal only for the same shape; empty for objects that are not compared.
std::vector<double> shapeOf(const model::EntityGeometry& geometry) {
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        auto from = std::pair{line->start.x, line->start.y};
        auto to = std::pair{line->end.x, line->end.y};
        if (to < from) {
            std::swap(from, to); // drawn the other way it looks the same
        }
        return {from.first, from.second, to.first, to.second};
    }
    if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        return {circle->center.x, circle->center.y, circle->radius};
    }
    if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        return {arc->center.x, arc->center.y, arc->radius, arc->startAngle.radians(), arc->endAngle.radians()};
    }
    if (const auto* point = std::get_if<geo::Point>(&geometry)) {
        return {point->position.x, point->position.y};
    }
    if (const auto* polyline = std::get_if<geo::Polyline>(&geometry)) {
        std::vector<double> out{polyline->closed ? 1.0 : 0.0};
        for (const auto& vertex : polyline->vertices) {
            out.insert(out.end(), {vertex.position.x, vertex.position.y, vertex.bulge, vertex.startWidth, vertex.endWidth});
        }
        return out;
    }
    return {};
}

} // namespace

AuditFindings findFaults(const model::Document& document) {
    AuditFindings found;
    using Look = std::tuple<
        std::size_t, std::uint64_t, std::uint64_t, std::uint64_t, int, double, std::uint32_t, std::string, std::vector<double>>;
    std::map<Look, std::vector<model::ColorRgb>> seen;
    for (const auto& entity : document.entities()) {
        if (const auto* layer = document.findLayer(entity.layerId); layer != nullptr && layer->locked) {
            continue;
        }
        if (isEmpty(entity.geometry)) {
            found.empty.push_back(entity.id);
            continue;
        }
        auto shape = shapeOf(entity.geometry);
        if (shape.empty()) {
            continue;
        }
        const auto opens = entity.hyperlink ? entity.hyperlink->address + '#' + entity.hyperlink->place : std::string{};
        auto& colors = seen[Look{
            entity.geometry.index(), entity.space.value, entity.layerId.value, entity.linetype.value, entity.lineweight.hundredths,
            entity.linetypeScale, entity.hiddenIn, opens, std::move(shape)
        }];
        if (std::ranges::find(colors, entity.color) != colors.end()) {
            found.doubles.push_back(entity.id);
        } else {
            colors.push_back(entity.color);
        }
    }
    return found;
}

} // namespace microcad::core::commands
