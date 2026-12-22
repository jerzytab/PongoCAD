#include <microcad/core/model/Regions.hpp>

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/HatchBoundary.hpp>

#include <algorithm>
#include <utility>

namespace microcad::core::model {

namespace {

namespace geo = geometry;

constexpr double kTouch = 1e-6;

bool isAlong(const geo::Polyline& curve, std::span<const geo::Polyline> loops, double tolerance) {
    for (std::size_t i = 0; i < curve.segmentCount(); ++i) {
        const auto& from = curve.vertices[i];
        const auto to = curve.vertices[(i + 1) % curve.vertices.size()].position;
        const auto arc = geo::bulgeToArc(from.position, to, from.bulge);
        const auto middle = arc ? arc->midPoint() : geo::midpoint(from.position, to);
        if (std::ranges::any_of(loops, [&](const auto& loop) { return loop.distanceToPoint(middle) <= tolerance; })) {
            return true;
        }
    }
    return false;
}

} // namespace

std::optional<geo::Region> asRegion(const EntityGeometry& geometry) {
    if (const auto* region = std::get_if<geo::Region>(&geometry)) {
        return *region;
    }
    auto curve = boundaryCurve(geometry, {}, CurveDetail::Fine);
    if (!curve || curve->vertices.size() < 2) {
        return std::nullopt;
    }
    if (!curve->closed) {
        if (!geo::areClose(curve->vertices.front().position, curve->vertices.back().position, kTouch)) {
            return std::nullopt;
        }
        curve->vertices.pop_back();
        curve->closed = true;
    }
    auto region = geo::regionWithin(*curve);
    return region.loops.empty() ? std::nullopt : std::optional{std::move(region)};
}

NewRegions makeRegions(const Document& document, std::span<const EntityId> ids) {
    NewRegions out;
    std::vector<EntityId> open;
    for (const auto id : ids) {
        const auto* entity = document.findEntity(id);
        if (entity == nullptr || std::holds_alternative<geo::Region>(entity->geometry)) {
            continue;
        }
        if (auto region = asRegion(entity->geometry)) {
            out.made.push_back({std::move(*region), id, true});
            out.used.push_back(id);
        } else if (boundaryCurve(entity->geometry)) {
            open.push_back(id);
        }
    }
    if (open.empty()) {
        return out;
    }
    std::ranges::sort(open);
    std::vector<geo::Polyline> outlines;
    for (auto& loops : areasOf(document, open, CurveDetail::Fine)) {
        const auto& outline = outlines.emplace_back(std::move(loops.front()));
        const auto* first = document.findEntity(open.front());
        const auto along = objectsAlong(document, std::span{&outline, 1}, first->space, open);
        out.made.push_back({geo::regionWithin(outline), along.empty() ? open.front() : along.front(), false});
        out.used.insert(out.used.end(), along.begin(), along.end());
    }
    // A line on several areas, or one whose middle lies beyond the outline.
    std::ranges::sort(out.used);
    out.used.erase(std::ranges::unique(out.used).begin(), out.used.end());
    std::vector<EntityId> more;
    for (const auto id : open) {
        const auto* entity = document.findEntity(id);
        const bool curved = std::holds_alternative<geo::Ellipse>(entity->geometry)
            || std::holds_alternative<geo::Spline>(entity->geometry);
        const auto box = entity->boundingBox();
        const double tolerance = curved ? 1e-3 * std::max(box.width(), box.height()) : kTouch;
        if (!std::ranges::binary_search(out.used, id) && isAlong(*boundaryCurve(entity->geometry), outlines, tolerance)) {
            more.push_back(id);
        }
    }
    out.used.insert(out.used.end(), more.begin(), more.end());
    return out;
}

} // namespace microcad::core::model
