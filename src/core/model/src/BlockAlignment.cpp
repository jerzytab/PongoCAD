#include <microcad/core/model/BlockAlignment.hpp>

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/BlockParameters.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace microcad::core::model {

using geometry::Vec2;

std::optional<Insert> alignedTo(const Insert& insert, const CurvePoint& line, const Vec2& cursor) {
    const auto grips = blockGrips(insert);
    const auto own = std::ranges::find(grips, BlockGrip::Kind::Align, &BlockGrip::kind);
    if (own == grips.end()) {
        return std::nullopt;
    }
    const auto box = insert.boundingBox();
    const double body = own->direction.cross(box.center() - own->position);
    const double side = line.direction.cross(cursor - line.point);
    const double slack = 1e-6 * std::max(box.width(), box.height());
    double turn = std::remainder((line.direction.angle() - own->direction.angle()).radians(), 2.0 * std::numbers::pi);
    const bool tells = std::abs(body) > slack && std::abs(side) > geometry::kDefaultEps;
    if (tells ? body * side < 0.0 : std::abs(turn) > std::numbers::pi / 2.0 + geometry::kDefaultEps) {
        turn += turn > 0.0 ? -std::numbers::pi : std::numbers::pi;
    }
    const auto angle = geometry::Angle::fromRadians(turn);
    auto out = insert;
    out.rotation = insert.rotation + angle;
    out.position = line.point + (insert.position - own->position).rotated(angle);
    return out;
}

std::optional<Insert> alignedInDrawing(
    const Document& document, const Insert& insert, const Vec2& cursor, double reach, std::optional<EntityId> itself
) {
    if (!insert.block || !insert.block->traits.behavior.alignment) {
        return std::nullopt;
    }
    std::optional<CurvePoint> best;
    double nearest = reach;
    const Vec2 margin{reach, reach};
    for (const auto* entity : document.queryEntities({cursor - margin, cursor + margin})) {
        const auto* layer = document.findLayer(entity->layerId);
        if (entity->id == itself || (layer != nullptr && (!layer->visible || layer->frozen))) {
            continue;
        }
        const auto on = nearestOn(entity->geometry, cursor);
        if (const double distance = on ? on->point.distanceTo(cursor) : nearest; on && distance <= nearest) {
            nearest = distance;
            best = on;
        }
    }
    return best ? alignedTo(insert, *best, cursor) : std::nullopt;
}

} // namespace microcad::core::model
