#include <microcad/core/model/SlopeStrokes.hpp>

#include <microcad/core/geometry/Flatten.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/HatchBoundary.hpp>

#include <algorithm>
#include <utility>
#include <variant>

namespace microcad::core::model {

namespace geo = geometry;

std::optional<geo::SlopeEdge> slopeEdgeOf(const EntityGeometry& geometry) {
    const auto line = boundaryCurve(geometry, {}, CurveDetail::Fine);
    if (!line || line->vertices.size() < 2) {
        return std::nullopt;
    }
    const auto box = line->boundingBox();
    const double size = box.min.distanceTo(box.max);
    if (!(size > 0.0)) {
        return std::nullopt;
    }
    geo::SlopeEdge out{geo::flattened(*line, size * 1e-4), line->closed};
    if (out.closed && out.points.size() > 1) {
        out.points.pop_back(); // the first one again
    }
    return out;
}

Insert slopeInsert(const std::vector<geo::LineSegment>& strokes, Entity look, std::string name) {
    look.layerId = LayerId{1};
    look.color = ColorRgb::fromByBlock();
    std::vector<Entity> parts;
    for (const auto& stroke : strokes) {
        parts.push_back(look);
        parts.back().geometry = stroke;
    }
    const auto base = strokes.front().start;
    BlockTraits traits;
    traits.uniformScale = true;
    return {makeBlock(std::move(name), base, std::move(parts), std::move(traits)), base, 1.0, 1.0, {}, {}};
}

bool isSlopeInsert(const EntityGeometry& geometry) noexcept {
    const auto* insert = std::get_if<Insert>(&geometry);
    if (insert == nullptr || !insert->block || insert->block->entities.empty() || !insert->block->traits.uniformScale) {
        return false;
    }
    const auto& parts = insert->block->entities;
    const auto* first = std::get_if<geo::LineSegment>(&parts.front().geometry);
    return first != nullptr && geo::areClose(first->start, insert->block->base) && std::ranges::all_of(parts, [](const Entity& part) {
        return std::holds_alternative<geo::LineSegment>(part.geometry) && part.layerId == LayerId{1} && part.color.byBlock;
    });
}

} // namespace microcad::core::model
