#include <pongocad/core/model/Associations.hpp>

#include <pongocad/core/geometry/Intersections.hpp>
#include <pongocad/core/geometry/Outline.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/DimensionBreaks.hpp>
#include <pongocad/core/model/EditGeometry.hpp>
#include <pongocad/core/model/HatchBoundary.hpp>
#include <pongocad/core/model/ObjectOutline.hpp>
#include <pongocad/core/model/SeenThrough.hpp>
#include <pongocad/core/model/SlopeStrokes.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <iterator>
#include <string>
#include <utility>

namespace pongocad::core::model {

namespace {

namespace geo = geometry;

/// How far a point may be from what it lies on.
constexpr double kReach = 1e-6;

bool meet(const geo::Vec2& a, const geo::Vec2& b) {
    return geo::areClose(a, b, kReach);
}

struct Spot {
    AnchorSpot kind;
    std::size_t index;
    geo::Vec2 point;
};

struct Spots {
    std::vector<Spot> list;
    std::size_t count{0};
};

/// The places on an object a dimension can hold on to, the best first.
Spots spotsOf(const Entity& entity) {
    Spots out;
    const auto add = [&](AnchorSpot kind, const geo::Vec2& p, std::size_t index = 0) {
        out.list.push_back({kind, index, p});
    };
    if (const auto* line = std::get_if<geo::LineSegment>(&entity.geometry)) {
        add(AnchorSpot::Start, line->start);
        add(AnchorSpot::End, line->end);
        add(AnchorSpot::Middle, line->midpoint());
    } else if (const auto* arc = std::get_if<geo::Arc>(&entity.geometry)) {
        add(AnchorSpot::Start, arc->startPoint());
        add(AnchorSpot::End, arc->endPoint());
        add(AnchorSpot::Center, arc->center);
        add(AnchorSpot::Middle, arc->midPoint());
    } else if (const auto* circle = std::get_if<geo::Circle>(&entity.geometry)) {
        add(AnchorSpot::Center, circle->center);
        for (std::size_t i = 0; i < 4; ++i) {
            add(AnchorSpot::Quadrant, circle->quadrantPoints()[i], i);
        }
    } else if (const auto* ellipse = std::get_if<geo::Ellipse>(&entity.geometry)) {
        if (ellipse->isFull()) {
            for (std::size_t i = 0; i < 4; ++i) {
                add(AnchorSpot::Quadrant, ellipse->pointAt(geo::Angle::fromDegrees(90.0 * static_cast<double>(i))), i);
            }
        } else {
            add(AnchorSpot::Start, ellipse->startPoint());
            add(AnchorSpot::End, ellipse->endPoint());
        }
        add(AnchorSpot::Center, ellipse->center);
    } else if (const auto* spline = std::get_if<geo::Spline>(&entity.geometry)) {
        add(AnchorSpot::Start, spline->startPoint());
        add(AnchorSpot::End, spline->endPoint());
    } else if (const auto* poly = std::get_if<geo::Polyline>(&entity.geometry)) {
        const std::size_t n = out.count = poly->vertices.size();
        for (std::size_t i = 0; i < n; ++i) {
            add(AnchorSpot::Vertex, poly->vertices[i].position, i);
        }
        for (std::size_t i = 0; i < poly->segmentCount(); ++i) {
            const auto& from = poly->vertices[i];
            const auto to = poly->vertices[(i + 1) % n].position;
            if (const auto bent = geo::bulgeToArc(from.position, to, from.bulge)) {
                add(AnchorSpot::Side, bent->midPoint(), i);
                add(AnchorSpot::Center, bent->center, i);
            } else {
                add(AnchorSpot::Side, geo::midpoint(from.position, to), i);
            }
        }
    } else if (const auto* region = std::get_if<geo::Region>(&entity.geometry)) {
        for (const auto& loop : region->loops) {
            for (const auto& v : loop.vertices) {
                add(AnchorSpot::Part, v.position, out.count++);
            }
        }
        add(AnchorSpot::Center, region->centroid());
    } else if (const auto* point = std::get_if<geo::Point>(&entity.geometry)) {
        add(AnchorSpot::Place, point->position);
    } else if (const auto* text = std::get_if<geo::Text>(&entity.geometry)) {
        add(AnchorSpot::Place, text->position);
    } else if (const auto* insert = std::get_if<Insert>(&entity.geometry)) {
        constexpr std::size_t kMostParts = 10'000;
        if (insert->block && insert->block->partCount <= kMostParts) {
            for (const auto& part : partsOf(entity)) {
                for (const auto spots = spotsOf(part); const auto& spot : spots.list) {
                    add(AnchorSpot::Part, spot.point, out.count++);
                }
            }
        }
        add(AnchorSpot::Place, insert->position);
    }
    return out;
}

/// The circle an object, or one arc of a polyline, is part of.
std::optional<geo::Circle> roundOf(const EntityGeometry& geometry, std::size_t index) {
    if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        return *circle;
    }
    if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        return geo::Circle{arc->center, arc->radius};
    }
    if (const auto* poly = std::get_if<geo::Polyline>(&geometry); poly != nullptr && index < poly->segmentCount()) {
        const auto& from = poly->vertices[index];
        const auto to = poly->vertices[(index + 1) % poly->vertices.size()].position;
        if (const auto bent = geo::bulgeToArc(from.position, to, from.bulge)) {
            return geo::Circle{bent->center, bent->radius};
        }
    }
    return std::nullopt;
}

/// The line, or one straight side of a polyline.
std::optional<geo::LineSegment> straightOf(const EntityGeometry& geometry, std::size_t index) {
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        return *line;
    }
    if (const auto* poly = std::get_if<geo::Polyline>(&geometry); poly != nullptr && index < poly->segmentCount()) {
        const auto& from = poly->vertices[index];
        const auto to = poly->vertices[(index + 1) % poly->vertices.size()].position;
        if (geo::isZero(from.bulge) && !geo::areClose(from.position, to)) {
            return geo::LineSegment{from.position, to};
        }
    }
    return std::nullopt;
}

std::size_t sidesOf(const EntityGeometry& geometry) {
    const auto* poly = std::get_if<geo::Polyline>(&geometry);
    return poly != nullptr ? poly->segmentCount() : 1;
}

std::size_t verticesOf(const EntityGeometry& geometry) {
    const auto* poly = std::get_if<geo::Polyline>(&geometry);
    return poly != nullptr ? poly->vertices.size() : 0;
}

// --- Finding what to follow -------------------------------------------------

/// Objects near a point, topmost first.
class Neighbours {
public:
    /// `seenIn`: only what this view shows.
    Neighbours(
        const Document& document, SpaceId space, std::span<const EntityId> among, const SheetView* seenIn = nullptr
    )
        : document_{document}, space_{space}, among_{among}, seenIn_{seenIn} {}

    [[nodiscard]] std::vector<const Entity*> at(const geo::Vec2& p) const {
        auto near = document_.queryEntities(geo::BoundingBox{p, p}.inflated(kReach), space_);
        std::erase_if(near, [&](const Entity* e) {
            const auto* layer = document_.findLayer(e->layerId);
            return (layer != nullptr && (!layer->visible || layer->frozen))
                || (seenIn_ != nullptr && !isLayerSeen(document_, *seenIn_, e->layerId))
                || (!among_.empty() && !std::ranges::binary_search(among_, e->id));
        });
        std::ranges::reverse(near);
        return near;
    }

private:
    const Document& document_;
    SpaceId space_;
    std::span<const EntityId> among_;
    const SheetView* seenIn_;
};

std::optional<Anchor> anchorOn(const Entity& entity, const geo::Vec2& p) {
    const auto spots = spotsOf(entity);
    for (const auto& spot : spots.list) {
        if (meet(spot.point, p)) {
            return Anchor{entity.id, spot.kind, spot.index, spots.count, {}, false};
        }
    }
    return std::nullopt;
}

/// Where two objects cross, nearest to `p`.
std::optional<geo::Vec2> crossingOf(const Entity& a, const Entity& b, const geo::Vec2& p) {
    const auto points = intersectGeometries(a.geometry, b.geometry);
    const auto nearest = std::ranges::min_element(points, {}, [&](const auto& q) { return q.distanceTo(p); });
    return nearest != points.end() ? std::optional{*nearest} : std::nullopt;
}

std::optional<Anchor> crossingAt(const std::vector<const Entity*>& near, const geo::Vec2& p) {
    std::vector<const Entity*> through;
    for (const auto* entity : near) {
        if (through.size() < 8 && isBoundary(entity->geometry) && entity->distanceToPoint(p) <= kReach) {
            through.push_back(entity);
        }
    }
    for (std::size_t i = 0; i < through.size(); ++i) {
        for (std::size_t k = i + 1; k < through.size(); ++k) {
            if (const auto q = crossingOf(*through[i], *through[k], p); q && meet(*q, p)) {
                return Anchor{through[i]->id, AnchorSpot::Crossing, 0, 0, through[k]->id, false};
            }
        }
    }
    return std::nullopt;
}

using Anchors = std::array<std::optional<Anchor>, 3>;

/// Each point on its own, but all on one object when there is such.
Anchors anchorsOf(const Neighbours& neighbours, std::span<const geo::Vec2> points) {
    Anchors out;
    std::vector<std::vector<const Entity*>> near;
    for (const auto& p : points) {
        near.push_back(neighbours.at(p));
    }
    for (const auto* entity : near.front()) {
        Anchors all;
        bool every = true;
        for (std::size_t i = 0; every && i < points.size(); ++i) {
            all[i] = anchorOn(*entity, points[i]);
            every = all[i].has_value();
        }
        if (every) {
            return all;
        }
    }
    for (std::size_t i = 0; i < points.size(); ++i) {
        for (const auto* entity : near[i]) {
            if ((out[i] = anchorOn(*entity, points[i]))) {
                break;
            }
        }
        if (!out[i]) {
            out[i] = crossingAt(near[i], points[i]);
        }
    }
    return out;
}

/// The straight side of the object on the line of an arm of an angle.
std::optional<Anchor> armOn(const Entity& entity, const geo::Vec2& vertex, const geo::Vec2& end) {
    if (geo::areClose(vertex, end)) {
        return std::nullopt;
    }
    const geo::LineSegment arm{vertex, end};
    const auto onArm = [&](const geo::Vec2& p) { return p.distanceTo(arm.pointAt(arm.projectParameter(p))) <= kReach; };
    for (std::size_t i = 0; i < sidesOf(entity.geometry); ++i) {
        const auto side = straightOf(entity.geometry, i);
        if (side && onArm(side->start) && onArm(side->end)) {
            const bool backwards = (side->end - side->start).dot(end - vertex) < 0.0;
            return Anchor{entity.id, AnchorSpot::Segment, i, verticesOf(entity.geometry), {}, backwards};
        }
    }
    return std::nullopt;
}

std::optional<Anchor> armOf(const Neighbours& neighbours, const geo::Vec2& vertex, const geo::Vec2& end) {
    for (const auto* entity : neighbours.at(end)) {
        const auto anchor = armOn(*entity, vertex, end);
        if (anchor && straightOf(entity->geometry, anchor->index)->distanceToPoint(end) <= kReach) {
            return anchor;
        }
    }
    return std::nullopt;
}

geo::Circle roundMeasured(const geo::Dimension& d) {
    return d.kind != geo::DimensionKind::Diameter
        ? geo::Circle{d.first, d.first.distanceTo(d.second)}
        : geo::Circle{geo::midpoint(d.first, d.second), 0.5 * d.first.distanceTo(d.second)};
}

bool sameCircle(const geo::Circle& a, const geo::Circle& b) {
    return meet(a.center, b.center) && geo::isClose(a.radius, b.radius, kReach);
}

std::optional<Anchor> roundAnchor(const Entity& entity, const geo::Circle& wanted) {
    for (std::size_t i = 0; i < sidesOf(entity.geometry); ++i) {
        if (const auto circle = roundOf(entity.geometry, i); circle && sameCircle(*circle, wanted)) {
            return Anchor{entity.id, AnchorSpot::Center, i, verticesOf(entity.geometry), {}, false};
        }
    }
    return std::nullopt;
}

std::optional<Links> linksOfDimension(const Neighbours& neighbours, const geo::Dimension& d) {
    Links links;
    if (d.isRadial()) {
        const auto wanted = roundMeasured(d);
        // The bounds of an arc hold its centre, those of a polyline need not.
        for (const auto& p : {wanted.center, d.second, d.first}) {
            for (const auto* entity : neighbours.at(p)) {
                if ((links.points[0] = roundAnchor(*entity, wanted))) {
                    return links;
                }
            }
        }
        return std::nullopt;
    }
    if (d.kind == geo::DimensionKind::Ordinate) {
        const geo::Vec2 points[]{d.first};
        links.points = anchorsOf(neighbours, points);
    } else if (d.isRound()) {
        const geo::Vec2 points[]{d.first, d.second, d.vertex};
        links.points = anchorsOf(neighbours, points);
        const bool onOne = links.points[0] && links.points[1] && links.points[2]
            && links.points[0]->object == links.points[1]->object && links.points[0]->object == links.points[2]->object;
        if (!onOne && d.kind == geo::DimensionKind::Angular) {
            const auto first = armOf(neighbours, d.vertex, d.first);
            const auto second = armOf(neighbours, d.vertex, d.second);
            if (first && second) {
                links.points = {first, second, std::nullopt};
            }
        }
    } else {
        const geo::Vec2 points[]{d.first, d.second};
        links.points = anchorsOf(neighbours, points);
    }
    const bool any = std::ranges::any_of(links.points, [](const auto& a) { return a.has_value(); });
    return any ? std::optional{links} : std::nullopt;
}

geo::Dimension mapped(geo::Dimension d, const auto& place) {
    for (auto* p : {&d.first, &d.second, &d.vertex, &d.linePoint}) {
        *p = place(*p);
    }
    for (auto& gap : d.breaks) {
        gap = {place(gap.start), place(gap.end)};
    }
    return d;
}

geo::Dimension inModel(const geo::Dimension& d, const SheetView& view) {
    return mapped(d, [&](const geo::Vec2& p) { return view.toModel(p); });
}

geo::Dimension onSheet(const geo::Dimension& d, const SheetView& view) {
    return mapped(d, [&](const geo::Vec2& p) { return view.toSheet(p); });
}

/// Views that show a point measured, topmost first.
std::vector<const Entity*> viewsOf(const Document& document, const geo::Dimension& d, SpaceId space) {
    geo::BoundingBox box;
    const auto points = d.definitionPoints();
    for (const auto& p : points) {
        box.expandToInclude(p);
    }
    auto views = viewsAt(document, box.inflated(kReach), space);
    std::erase_if(views, [&](const Entity* e) {
        const auto frame = e->boundingBox().inflated(kReach);
        return std::ranges::none_of(points, [&](const auto& p) { return frame.contains(p); });
    });
    return views;
}

/// Among the objects of the model that a view shows.
std::optional<Links> linksThrough(
    const Document& document, const geo::Dimension& d, SpaceId space, std::span<const EntityId> views
) {
    for (const auto* entity : viewsOf(document, d, space)) {
        if (!views.empty() && !std::ranges::binary_search(views, entity->id)) {
            continue;
        }
        const auto& view = std::get<SheetView>(entity->geometry);
        if (auto links = linksOfDimension(Neighbours{document, SpaceId::model(), {}, &view}, inModel(d, view))) {
            links->through = Through{entity->id, view};
            return links;
        }
    }
    return std::nullopt;
}

std::ptrdiff_t heldBy(const std::optional<Links>& links) {
    return links ? std::ranges::count_if(links->points, [](const auto& a) { return a.has_value(); }) : 0;
}

// --- Dimensions following ---------------------------------------------------

struct Touched {
    const Document& document;
    const EntityChanges& changes;

    [[nodiscard]] bool isAdded(EntityId id) const { return std::ranges::binary_search(changes.added, id); }
    [[nodiscard]] bool isChanged(EntityId id) const { return std::ranges::binary_search(changes.changed, id); }
    [[nodiscard]] bool isRemoved(EntityId id) const { return std::ranges::binary_search(changes.removed, id); }
    [[nodiscard]] bool has(EntityId id) const { return isAdded(id) || isChanged(id) || isRemoved(id); }
    [[nodiscard]] bool has(const Anchor& a) const { return has(a.object) || (a.other.isValid() && has(a.other)); }
};

/// The anchor with its place now; the anchor itself is renumbered when the
/// object has got more or fewer points.
std::optional<geo::Vec2> placeOf(const Document& document, Anchor& anchor, const geo::Vec2& before) {
    const auto* entity = document.findEntity(anchor.object);
    if (entity == nullptr) {
        return std::nullopt;
    }
    if (anchor.spot == AnchorSpot::Crossing) {
        const auto* other = document.findEntity(anchor.other);
        return other != nullptr ? crossingOf(*entity, *other, before) : std::nullopt;
    }
    const auto spots = spotsOf(*entity);
    const Spot* best = nullptr;
    for (const auto& spot : spots.list) {
        if (spot.kind != anchor.spot) {
            continue;
        }
        const bool renumbered = spots.count != anchor.count;
        if (renumbered ? best == nullptr || spot.point.distanceTo(before) < best->point.distanceTo(before)
                       : spot.index == anchor.index) {
            best = &spot;
        }
    }
    if (best == nullptr) {
        return std::nullopt;
    }
    anchor.index = best->index;
    anchor.count = spots.count;
    return best->point;
}

/// The first anchor `find` makes on one of the listed objects.
template <typename Find>
std::optional<Anchor> anchorAmong(const Document& document, std::span<const EntityId> ids, Find&& find) {
    for (const auto id : ids) {
        if (const auto* entity = document.findEntity(id)) {
            if (auto anchor = find(*entity)) {
                return anchor;
            }
        }
    }
    return std::nullopt;
}

/// Where the arc of an angle goes: at the same share of the angle as before.
geo::Vec2 arcPoint(const geo::Dimension& before, const geo::Dimension& after) {
    const auto ccw = [](const geo::Vec2& from, const geo::Vec2& to) {
        return geo::Angle::fromRadians(to.angle().radians() - from.angle().radians()).normalizedTwoPi().radians();
    };
    const double sweepBefore = ccw(before.first - before.vertex, before.second - before.vertex);
    const double sweep = ccw(after.first - after.vertex, after.second - after.vertex);
    const double at = ccw(before.first - before.vertex, before.linePoint - before.vertex);
    double turn = 0.0;
    if (at <= sweepBefore) {
        turn = sweepBefore > 0.0 ? sweep * at / sweepBefore : 0.0;
    } else {
        turn = sweep + (geo::kTwoPi - sweep) * (at - sweepBefore) / (geo::kTwoPi - sweepBefore);
    }
    const auto direction = (after.first - after.vertex).angle().radians() + turn;
    return after.vertex
        + geo::Vec2::fromPolar(before.linePoint.distanceTo(before.vertex), geo::Angle::fromRadians(direction));
}

/// Puts the dimension line where it was relative to the points measured.
void carryLine(const geo::Dimension& before, geo::Dimension& after) {
    const auto delta = after.first - before.first;
    if (geo::areClose(delta, after.second - before.second, 1e-12)
        && (!after.isRound() || geo::areClose(delta, after.vertex - before.vertex, 1e-12))) {
        after.linePoint = before.linePoint + delta;
    } else if (after.kind == geo::DimensionKind::Ordinate) {
        after.linePoint = before.linePoint + delta;
    } else if (after.isRound()) {
        after.linePoint = arcPoint(before, after);
    } else if (after.kind == geo::DimensionKind::Aligned) {
        const geo::LineSegment was{before.first, before.second};
        const geo::LineSegment is{after.first, after.second};
        const double off = was.direction().perpCcw().dot(before.linePoint - before.first);
        after.linePoint = is.pointAt(was.projectParameter(before.linePoint)) + is.direction().perpCcw() * off;
    }
}

/// The dimension with its anchors looked up again; false when nothing changes.
class DimensionFollower {
public:
    DimensionFollower(const Touched& touched, bool itself) : touched_{touched}, itself_{itself} {}

    bool follow(geo::Dimension& d, Links& links) {
        const auto before = links.points;
        if (d.isRadial()) {
            followRound(d, links.points[0]);
        } else if (links.points[0] && links.points[0]->spot == AnchorSpot::Segment) {
            followArms(d, links.points);
        } else {
            followPoints(d, links.points);
        }
        return moved_ || links.points != before;
    }

private:
    [[nodiscard]] bool sourceTouched(const std::optional<Anchor>& a) const { return a && touched_.has(*a); }

    void followRound(geo::Dimension& d, std::optional<Anchor>& anchor) {
        const bool touched = sourceTouched(anchor);
        if (!anchor || (!touched && !itself_)) {
            return;
        }
        const auto was = roundMeasured(d);
        const auto same = [&](const Entity& e) { return roundAnchor(e, was); };
        std::optional<geo::Circle> now;
        if (const auto* entity = touched_.document.findEntity(anchor->object)) {
            if (verticesOf(entity->geometry) != anchor->count) {
                // Other sides came or went; the one measured has not changed.
                anchor = same(*entity);
                return;
            }
            now = roundOf(entity->geometry, anchor->index);
        }
        if (now && sameCircle(*now, was)) {
            return;
        }
        if (!now || !touched) {
            anchor = touched ? anchorAmong(touched_.document, touched_.changes.added, same) : std::nullopt;
            return;
        }
        const auto rim = (d.second - was.center) * (now->radius / was.radius);
        const auto text = d.linePoint - was.center;
        const double off = text.length();
        // A text inside stays inside, one outside as far from the circle.
        const double reach = off <= was.radius ? off * now->radius / was.radius : off + now->radius - was.radius;
        d.first = d.kind != geo::DimensionKind::Diameter ? now->center : now->center - rim;
        d.vertex += now->center + rim - d.second;
        d.second = now->center + rim;
        d.linePoint = off > 0.0 ? now->center + text * (reach / off) : now->center;
        moved_ = true;
    }

    void followArms(geo::Dimension& d, Anchors& anchors) {
        const bool touched = sourceTouched(anchors[0]) || sourceTouched(anchors[1]);
        if (!touched && !itself_) {
            return;
        }
        const geo::Vec2 ends[]{d.first, d.second};
        geo::Vec2 arms[2];
        std::optional<geo::LineSegment> sides[2];
        for (std::size_t i = 0; i < 2; ++i) {
            const auto onSide = [&](const Entity& e) { return armOn(e, d.vertex, ends[i]); };
            auto& anchor = anchors[i];
            const auto* entity = anchor ? touched_.document.findEntity(anchor->object) : nullptr;
            if (anchor && (entity == nullptr || verticesOf(entity->geometry) != anchor->count)) {
                anchor = entity != nullptr ? onSide(*entity) : anchorAmong(touched_.document, touched_.changes.added, onSide);
                entity = anchor ? touched_.document.findEntity(anchor->object) : nullptr;
            }
            sides[i] = entity != nullptr ? straightOf(entity->geometry, anchor->index) : std::nullopt;
            if (!sides[i]) {
                anchors = {};
                return;
            }
            arms[i] = sides[i]->direction() * (anchor->backwards ? -1.0 : 1.0);
        }
        const auto vertex = geo::intersectInfiniteLines(sides[0]->start, sides[0]->end, sides[1]->start, sides[1]->end);
        if (!vertex) {
            anchors = {};
            return;
        }
        auto now = d;
        now.vertex = *vertex;
        const double radius = std::max(d.linePoint.distanceTo(d.vertex), 1.0);
        for (std::size_t i = 0; i < 2; ++i) {
            const double reach = std::max((sides[i]->start - *vertex).dot(arms[i]), (sides[i]->end - *vertex).dot(arms[i]));
            (i == 0 ? now.first : now.second) = *vertex + arms[i] * std::max(reach, 0.01 * radius);
        }
        const auto turnedAway = [&](const geo::Vec2& end, const geo::Vec2& arm) {
            return !meet(d.vertex, *vertex) || (end - d.vertex).normalized().distanceTo(arm) > 1e-9;
        };
        const bool differs = turnedAway(d.first, arms[0]) || turnedAway(d.second, arms[1]);
        if (!touched) {
            if (differs) {
                anchors = {}; // the dimension was taken elsewhere
            }
            return;
        }
        if (differs || !meet(now.first, d.first) || !meet(now.second, d.second)) {
            carryLine(d, now);
            d = now;
            moved_ = true;
        }
    }

    void followPoints(geo::Dimension& d, Anchors& anchors) {
        auto now = d;
        geo::Vec2* const points[]{&now.first, &now.second, &now.vertex};
        bool differs = false;
        for (std::size_t i = 0; i < 3; ++i) {
            auto& anchor = anchors[i];
            const bool touched = sourceTouched(anchor);
            if (!anchor || (!touched && !itself_)) {
                continue;
            }
            const auto was = *points[i];
            const auto place = placeOf(touched_.document, *anchor, was);
            if (place && meet(*place, was)) {
                continue;
            }
            if (!touched) {
                anchor.reset(); // the dimension was taken elsewhere
                continue;
            }
            // A cut-off or broken-up object: what is left there may be another one.
            const auto there = [&](const Entity& e) { return anchorOn(e, was); };
            auto next = anchorAmong(touched_.document, touched_.changes.added, there);
            if (!next && !place) {
                next = anchorAmong(touched_.document, touched_.changes.changed, there);
            }
            if (next || !place) {
                anchor = next;
                continue;
            }
            *points[i] = *place;
            differs = true;
        }
        const bool collapsed = d.kind == geo::DimensionKind::Ordinate ? false
            : d.isRound()
            ? geo::areClose(now.vertex, now.first) || geo::areClose(now.vertex, now.second)
            : geo::areClose(now.first, now.second);
        if (differs && collapsed) {
            anchors = {};
        } else if (differs) {
            carryLine(d, now);
            d = now;
            moved_ = true;
        }
    }

    const Touched& touched_;
    bool itself_;
    bool moved_{false};
};

/// Whether both put the model in the same place of the sheet. Moving a corner
/// of the frame changes the centres, but not that.
bool sameMap(const SheetView& a, const SheetView& b) {
    return geo::isClose(a.scale / b.scale, 1.0, 1e-12) && geo::areClose(a.toSheet(b.viewCenter), b.center);
}

/// The same for a dimension on a sheet that measures the model: it follows the
/// objects as they are in the model, and then the view.
bool followThrough(const Touched& touched, bool itself, geo::Dimension& d, Links& links) {
    const auto* entity = touched.document.findEntity(links.through->view);
    const auto* view = entity != nullptr ? std::get_if<SheetView>(&entity->geometry) : nullptr;
    if (view == nullptr) {
        links.points = {};
        return true;
    }
    const bool viewMoved = !sameMap(links.through->as, *view);
    // Moved together with the view, the dimension is where it should be.
    const auto map = itself && viewMoved ? *view : links.through->as;
    auto now = inModel(d, map);
    const bool followed = DimensionFollower{touched, itself}.follow(now, links);
    if (!followed && !viewMoved) {
        return false;
    }
    if (followed) {
        d = onSheet(now, map);
    }
    if (!sameMap(map, *view)) {
        // The sizes on paper stay: the line keeps its distance.
        const auto before = d;
        const auto place = [&](const geo::Vec2& p) { return view->toSheet(map.toModel(p)); };
        d.first = place(d.first);
        d.second = place(d.second);
        d.vertex = place(d.vertex);
        if (d.kind == geo::DimensionKind::Linear || d.kind == geo::DimensionKind::Ordinate) {
            d.linePoint += d.first - before.first;
        } else if (d.isRadial()) {
            const auto was = roundMeasured(before);
            const auto is = roundMeasured(d);
            const auto text = before.linePoint - was.center;
            const double off = text.length();
            const double reach = off <= was.radius ? off * is.radius / was.radius : off + is.radius - was.radius;
            d.linePoint = off > 0.0 ? is.center + text * (reach / off) : is.center;
        } else {
            carryLine(before, d);
        }
    }
    d.viewFactor = 1.0 / view->scale;
    links.through->as = *view;
    return true;
}

// --- Hatches following ------------------------------------------------------

geo::BoundingBox reachOf(const Document& document, std::span<const EntityId> ids) {
    geo::BoundingBox box;
    for (const auto id : ids) {
        if (const auto* entity = document.findEntity(id)) {
            box.expandToInclude(entity->boundingBox());
        }
    }
    return box;
}

double areaOf(std::span<const geo::Polyline> loops) {
    geo::Hatch hatch;
    hatch.loops.assign(loops.begin(), loops.end());
    return hatch.area();
}

/// The same area; ellipses and splines may be cut into arcs in another way.
bool sameArea(std::span<const geo::Polyline> a, std::span<const geo::Polyline> b) {
    if (a.empty() || b.empty() || a.size() != b.size()) {
        return false;
    }
    geo::BoundingBox boxA;
    geo::BoundingBox boxB;
    for (const auto& loop : a) boxA.expandToInclude(loop.boundingBox());
    for (const auto& loop : b) boxB.expandToInclude(loop.boundingBox());
    const double eps = std::max(kReach, 1e-4 * std::max(boxA.width(), boxA.height()));
    return geo::areClose(boxA.min, boxB.min, eps) && geo::areClose(boxA.max, boxB.max, eps)
        && std::abs(areaOf(a) - areaOf(b)) <= 1e-4 * boxA.width() * boxA.height();
}

/// Every point of a loop moved the way the box around the boundary was.
struct BoxMap {
    geo::BoundingBox from;
    geo::BoundingBox to;

    [[nodiscard]] geo::Vec2 operator()(const geo::Vec2& p) const {
        const auto along = [](double v, double a, double b, double c, double d) {
            return b - a > kReach ? c + (v - a) * (d - c) / (b - a) : v - a + c;
        };
        return {along(p.x, from.min.x, from.max.x, to.min.x, to.max.x),
                along(p.y, from.min.y, from.max.y, to.min.y, to.max.y)};
    }
    [[nodiscard]] geo::Vec2 back(const geo::Vec2& p) const { return BoxMap{to, from}(p); }
};

/// The share of the old outline that lies on the new one, once moved.
double sharedOutline(const geo::Polyline& before, const geo::Polyline& after, const BoxMap& map) {
    constexpr int kSteps = 8;
    double shared = 0.0;
    double whole = 0.0;
    const std::size_t n = before.vertices.size();
    for (std::size_t i = 0; i < before.segmentCount(); ++i) {
        const auto& from = before.vertices[i];
        const auto to = before.vertices[(i + 1) % n].position;
        const auto arc = geo::bulgeToArc(from.position, to, from.bulge);
        const double length = from.position.distanceTo(to);
        for (int k = 0; k < kSteps; ++k) {
            const double t = (k + 0.5) / kSteps;
            const auto p = arc ? arc->center + geo::Vec2::fromPolar(arc->radius, geo::Angle::fromRadians(
                                                   arc->startAngle.radians() + t * arc->sweepAngle().radians()))
                               : geo::lerp(from.position, to, t);
            whole += length;
            shared += after.distanceToPoint(map(p)) <= 1e-4 * std::max(1.0, length) ? length : 0.0;
        }
    }
    return whole > 0.0 ? shared / whole : 0.0;
}

bool overlap(std::span<const geo::Polyline> before, std::span<const geo::Polyline> after, const BoxMap& map) {
    constexpr int kCells = 16;
    const auto box = after.front().boundingBox();
    for (int i = 0; i < kCells; ++i) {
        for (int k = 0; k < kCells; ++k) {
            const geo::Vec2 p{box.min.x + box.width() * (i + 0.5) / kCells, box.min.y + box.height() * (k + 0.5) / kCells};
            if (geo::isInsideLoops(after, p) && geo::isInsideLoops(before, map.back(p))) {
                return true;
            }
        }
    }
    return false;
}

/// Which of the areas the hatch was in; the areas may have moved and changed.
const std::vector<geo::Polyline>* successorOf(
    std::span<const geo::Polyline> before,
    std::span<const std::vector<geo::Polyline>> areas,
    std::span<const BoxMap> maps
) {
    const std::vector<geo::Polyline>* best = nullptr;
    double most = -1.0;
    for (const auto& map : maps) {
        for (const auto& area : areas) {
            const double shared = sharedOutline(before.front(), area.front(), map);
            if (shared > most + 1e-9 && overlap(before, area, map)) {
                most = shared;
                best = &area;
            }
        }
    }
    return best;
}

std::optional<Links> linksOfHatch(
    const Document& document, const geo::Hatch& hatch, SpaceId space, std::span<const EntityId> among
) {
    Links links;
    if (hatch.loops.empty()) {
        return std::nullopt;
    }
    links.boundary = objectsAlong(document, hatch.loops, space, among);
    if (links.boundary.empty()) {
        return std::nullopt;
    }
    const auto areas = areasOf(document, links.boundary);
    if (std::ranges::none_of(areas, [&](const auto& area) { return sameArea(area, hatch.loops); })) {
        links.outlines = true;
        if (!sameArea(outlinesOf(document, links.boundary, true), hatch.loops)) {
            return std::nullopt;
        }
    }
    links.reach = reachOf(document, links.boundary);
    return links;
}

/// False when nothing changes.
bool followHatch(const Touched& touched, bool itself, const Entity& entity, geo::Hatch& hatch, std::shared_ptr<const Links>& links) {
    const auto& document = touched.document;
    const bool sources = std::ranges::any_of(links->boundary, [&](EntityId id) { return touched.has(id); });
    if (!sources && !itself) {
        return false;
    }
    std::vector<EntityId> ids;
    bool lost = false;
    for (const auto id : links->boundary) {
        if (document.findEntity(id) != nullptr) {
            ids.push_back(id);
        } else {
            lost = true;
        }
    }
    if (sources) {
        // New objects come together with changed ones when these are cut,
        // rounded or broken up.
        for (const auto id : touched.changes.added) {
            const auto* added = document.findEntity(id);
            if (added->space == entity.space && isBoundary(added->geometry)) {
                ids.push_back(id);
            }
        }
        std::ranges::sort(ids);
    }
    std::vector<std::vector<geo::Polyline>> areas;
    if (links->outlines) {
        if (auto outlines = outlinesOf(document, ids, true); !outlines.empty()) {
            areas.push_back(std::move(outlines));
        }
    } else {
        areas = areasOf(document, ids);
    }
    if (!sources) {
        if (std::ranges::any_of(areas, [&](const auto& area) { return sameArea(area, hatch.loops); })) {
            return false;
        }
        links.reset(); // the hatch was taken elsewhere
        return true;
    }

    const auto reach = reachOf(document, ids);
    std::vector<BoxMap> maps;
    if (!itself && !lost && reach.isValid() && links->reach.isValid()) {
        maps.push_back({links->reach, reach});
    }
    maps.push_back({reach, reach});
    const std::vector<geo::Polyline>* area = nullptr;
    if (areas.size() == 1 && !lost) {
        area = &areas.front(); // nothing to choose from
    } else {
        area = successorOf(hatch.loops, areas, maps);
    }
    if (area == nullptr) {
        links.reset(); // nothing closed is left there
        return true;
    }
    const auto delta = reach.min - links->reach.min;
    if (!itself && !lost && geo::areClose(delta, reach.max - links->reach.max, kReach)) {
        // All of it moved, so the pattern goes along.
        auto moved = std::get<geo::Hatch>(translateGeometry(hatch, delta));
        if (sameArea(*area, moved.loops)) {
            hatch = std::move(moved);
        }
    }
    bool changed = !geo::isZero(delta.length());
    if (!sameArea(*area, hatch.loops)) {
        hatch.loops = *area;
        changed = true;
    }
    auto next = std::make_shared<Links>(*links);
    if (ids != links->boundary) {
        next->boundary = objectsAlong(document, *area, entity.space, ids);
    }
    next->reach = reachOf(document, next->boundary);
    changed = changed || next->boundary != links->boundary || !geo::areClose(next->reach.min, links->reach.min)
        || !geo::areClose(next->reach.max, links->reach.max);
    links = std::move(next);
    return changed;
}

// --- Slopes following -------------------------------------------------------

std::vector<geo::LineSegment> strokesOf(const Entity& slope) {
    std::vector<geo::LineSegment> out;
    for (const auto& part : explodeEntity(slope)) {
        if (const auto* stroke = std::get_if<geo::LineSegment>(&part.geometry)) {
            out.push_back(*stroke);
        }
    }
    return out;
}

std::vector<geo::LineSegment> strokesBetween(const Entity& top, const Entity& foot) {
    const auto upper = slopeEdgeOf(top.geometry);
    const auto lower = slopeEdgeOf(foot.geometry);
    return upper && lower ? geo::slopeStrokes(*upper, *lower) : std::vector<geo::LineSegment>{};
}

bool sameStrokes(std::span<const geo::LineSegment> a, std::span<const geo::LineSegment> b) {
    geo::BoundingBox box;
    for (const auto& stroke : a) {
        box.expandToInclude(stroke.start);
        box.expandToInclude(stroke.end);
    }
    const double eps = box.isValid() ? std::max(kReach, 1e-6 * box.min.distanceTo(box.max)) : kReach;
    return std::ranges::equal(a, b, [&](const auto& s, const auto& t) {
        return geo::areClose(s.start, t.start, eps) && geo::areClose(s.end, t.end, eps);
    });
}

/// The two objects between which just these strokes would be drawn.
std::optional<Links> linksOfSlope(const Document& document, const Entity& slope, std::span<const EntityId> among) {
    const auto strokes = strokesOf(slope);
    if (strokes.empty()) {
        return std::nullopt;
    }
    // Strokes end on straight pieces of a curve, so not quite on it.
    const auto edgesAt = [&](const geo::Vec2& p) {
        const double reach = 1e-3 * std::max(slope.boundingBox().width(), slope.boundingBox().height());
        auto near = document.queryEntities(geo::BoundingBox{p, p}.inflated(reach), slope.space);
        std::erase_if(near, [&](const Entity* e) {
            const auto* layer = document.findLayer(e->layerId);
            return (layer != nullptr && (!layer->visible || layer->frozen)) || (!among.empty() && !std::ranges::binary_search(among, e->id))
                || !slopeEdgeOf(e->geometry);
        });
        std::ranges::reverse(near); // the topmost first
        return near;
    };
    const auto feet = edgesAt(strokes.front().end); // the first one is long
    for (const auto* top : edgesAt(strokes.front().start)) {
        for (const auto* foot : feet) {
            if (top != foot && sameStrokes(strokes, strokesBetween(*top, *foot))) {
                Links links;
                links.slope = SlopeEdges{top->id, foot->id};
                return links;
            }
        }
    }
    return std::nullopt;
}

class SlopeFollower {
public:
    explicit SlopeFollower(const Touched& touched) : touched_{touched} {}

    /// False when nothing changes.
    bool follow(bool itself, Entity& slope) {
        const auto& document = touched_.document;
        const auto edges = *slope.links->slope;
        const bool sources = touched_.has(edges.top) || touched_.has(edges.foot);
        if (!sources && !itself) {
            return false;
        }
        const auto* top = document.findEntity(edges.top);
        const auto* foot = document.findEntity(edges.foot);
        if (top == nullptr || foot == nullptr || !isSlopeInsert(slope.geometry)) {
            slope.links.reset();
            return true;
        }
        const auto strokes = strokesBetween(*top, *foot);
        if (sameStrokes(strokes, strokesOf(slope))) {
            return false;
        }
        if (!sources) {
            slope.links.reset(); // taken elsewhere
            return true;
        }
        if (strokes.empty()) {
            return false; // no room now; the next change may make some
        }
        const auto block = std::get<Insert>(slope.geometry).block;
        slope.geometry = slopeInsert(strokes, block->entities.front(), nameFor(*block));
        return true;
    }

private:
    /// The block may be used by copies that follow nothing or something else.
    std::string nameFor(const BlockDefinition& block) {
        const auto& document = touched_.document;
        const auto isIt = [&](const Entity& e) {
            const auto* insert = std::get_if<Insert>(&e.geometry);
            return insert != nullptr && insert->block && insert->block->name == block.name;
        };
        auto uses = std::ranges::count_if(document.entities(), isIt) - std::ranges::count(left_, block.name);
        for (const auto& other : document.blocks()) {
            uses += std::ranges::count_if(other->entities, isIt);
        }
        if (uses <= 1) {
            return block.name;
        }
        left_.push_back(block.name);
        for (;; ++number_) {
            if (auto name = std::format("{}{}", kSlopeBlock, number_); !document.findBlock(name)) {
                ++number_;
                return name;
            }
        }
    }

    const Touched& touched_;
    std::vector<std::string> left_{}; ///< blocks one insert less uses now
    int number_{1};
};

/// Links with gaps where they were, moved with the objects that cross; false
/// when nothing changes. `before` still has the gaps in their old places.
bool followBreaks(const Touched& touched, const Entity& before, Entity& after, Links& links) {
    const auto had = links.crossed;
    if (!touched.changes.added.empty()) { // a crossing object may have been cut to pieces
        std::ranges::copy(crossersOf(touched.document, before, touched.changes.added), std::back_inserter(links.crossed));
        std::ranges::sort(links.crossed);
        const auto repeated = std::ranges::unique(links.crossed);
        links.crossed.erase(repeated.begin(), repeated.end());
    }
    std::erase_if(links.crossed, [&](EntityId id) { return touched.document.findEntity(id) == nullptr; });
    auto& d = std::get<geo::Dimension>(after.geometry);
    auto gaps = links.crossed.empty() ? std::vector<geo::LineSegment>{} : breaksFor(touched.document, after, links.crossed);
    if (links.crossed == had && sameStrokes(gaps, d.breaks)) {
        return false;
    }
    d.breaks = std::move(gaps);
    return true;
}

bool followDimension(const Touched& touched, bool itself, const Entity& before, Entity& after) {
    auto& d = std::get<geo::Dimension>(after.geometry);
    auto links = *before.links;
    bool changed = links.through ? followThrough(touched, itself, d, links) : DimensionFollower{touched, itself}.follow(d, links);
    if (!links.crossed.empty()) {
        changed = followBreaks(touched, before, after, links) || changed;
    }
    if (changed) {
        if (!links.holds()) {
            links.through.reset();
        }
        after.links = links.holds() || !links.crossed.empty() ? std::make_shared<const Links>(std::move(links)) : nullptr;
    }
    return changed;
}

// --- Centre marks following -------------------------------------------------

std::optional<geo::Circle> circleOf(const Entity& entity) {
    if (const auto* circle = std::get_if<geo::Circle>(&entity.geometry)) {
        return *circle;
    }
    if (const auto* arc = std::get_if<geo::Arc>(&entity.geometry)) {
        return geo::Circle{arc->center, arc->radius};
    }
    return std::nullopt;
}

double closeTo(double radius) {
    return kReach * std::max(1.0, radius);
}

/// Nothing when the line does not point at the centre.
std::optional<Centred> centredOn(const geo::LineSegment& line, EntityId id, const geo::Circle& circle) {
    if (line.length() <= geo::kDefaultEps || std::abs(line.direction().cross(circle.center - line.start)) > closeTo(circle.radius)) {
        return std::nullopt;
    }
    return Centred{id, circle.radius, line.start.distanceTo(circle.center), line.end.distanceTo(circle.center)};
}

bool isAcross(const geo::LineSegment& line, const Centred& at) {
    return at.start + at.end <= line.length() + closeTo(at.radius);
}

/// Whether DIMCENTER draws such lines.
bool isOfMark(const geo::LineSegment& line, const Centred& at) {
    const auto [inner, outer] = std::minmax(at.start, at.end);
    return isAcross(line, at) ? geo::isClose(inner, outer, closeTo(at.radius)) && outer <= 0.5 * at.radius + closeTo(at.radius)
                              : geo::isClose(inner / 1.5, outer - at.radius, closeTo(at.radius));
}

std::optional<Links> linksOfCentreLine(const Document& document, const Entity& entity, std::span<const EntityId> among) {
    const auto& line = std::get<geo::LineSegment>(entity.geometry);
    const auto was = entity.links ? entity.links->centred : std::nullopt;
    const auto fits = [&](const Centred& at) {
        if (!was || was->radius <= 0.0) {
            return isOfMark(line, at);
        }
        const double grown = at.radius / was->radius;
        return geo::isClose(at.start, grown * was->start, closeTo(at.radius)) && geo::isClose(at.end, grown * was->end, closeTo(at.radius));
    };
    auto near = document.queryEntities(line.boundingBox().inflated(2.0 * line.length()), entity.space);
    std::ranges::reverse(near); // the topmost first
    for (const auto* other : near) {
        if (!among.empty() && !std::ranges::binary_search(among, other->id)) {
            continue;
        }
        const auto circle = circleOf(*other);
        if (const auto at = circle ? centredOn(line, other->id, *circle) : std::nullopt; at && fits(*at)) {
            Links links;
            links.centred = at;
            return links;
        }
    }
    return std::nullopt;
}

/// The line for a circle that has become `now`: what reached past it still
/// does by as much, and what is inside keeps its size as long as it has room.
geo::LineSegment carriedLine(const geo::LineSegment& line, const Centred& was, const geo::Circle& now) {
    const auto along = line.direction();
    const bool across = isAcross(line, was);
    const auto center = line.start + along * (across || was.start > was.end ? was.start : -was.start);
    const auto reach = [&](double distance) {
        if (distance > was.radius) {
            return now.radius + distance - was.radius;
        }
        const double most = std::max((across ? 0.5 : 0.75) * now.radius, distance * now.radius / was.radius);
        return now.radius < was.radius ? std::min(distance, most) : distance;
    };
    const auto carried = [&](const geo::Vec2& end, double distance) {
        return now.center + along * std::copysign(reach(distance), (end - center).dot(along));
    };
    return {carried(line.start, was.start), carried(line.end, was.end)};
}

/// False when nothing changes. A line lengthened or moved along itself stays with its circle.
bool followCentre(const Touched& touched, bool itself, Entity& entity) {
    const auto was = *entity.links->centred;
    auto* line = std::get_if<geo::LineSegment>(&entity.geometry);
    const auto* source = touched.document.findEntity(was.round);
    const auto circle = source != nullptr && source->space == entity.space ? circleOf(*source) : std::nullopt;
    auto links = *entity.links;
    links.centred.reset();
    bool carried = false;
    if (circle && line != nullptr) {
        if (!itself) {
            const auto before = std::exchange(*line, carriedLine(*line, was, *circle));
            carried = !geo::areClose(before.start, line->start) || !geo::areClose(before.end, line->end);
        }
        links.centred = centredOn(*line, was.round, *circle);
    }
    if (links.centred == was && !carried) {
        return false;
    }
    entity.links = links.centred ? std::make_shared<const Links>(std::move(links)) : nullptr;
    return true;
}

// --- Sheet views following --------------------------------------------------

/// The view with the shape of the object; nothing when that is no outline.
std::optional<SheetView> framedBy(const SheetView& view, const Entity& object) {
    const auto corners = outlineOf(object.geometry);
    return geo::isSimpleOutline(corners) ? std::optional{view.clippedTo(corners)} : std::nullopt;
}

double frameArea(const SheetView& view) {
    const auto corners = view.corners();
    double twice = 0.0;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        twice += (corners[i] - view.center).cross(corners[(i + 1) % corners.size()] - view.center);
    }
    return 0.5 * std::abs(twice);
}

/// Corners of a turned curve are not where outlineOf() puts them on the curve itself.
bool sameFrame(const SheetView& a, const SheetView& b) {
    const double eps = 3e-3 * std::max(a.width, a.height);
    return geo::areClose(a.center, b.center, eps) && geo::isClose(a.width, b.width, eps) && geo::isClose(a.height, b.height, eps)
        && geo::isClose(frameArea(a), frameArea(b), 1e-2 * a.width * a.height);
}

bool sameShape(const SheetView& a, const SheetView& b) {
    return geo::isClose(a.width, b.width, kReach) && geo::isClose(a.height, b.height, kReach)
        && std::ranges::equal(a.clip, b.clip, [](const auto& p, const auto& q) { return meet(p, q); });
}

std::optional<Links> linksOfView(const Document& document, const Entity& entity, std::span<const EntityId> among) {
    const auto& view = std::get<SheetView>(entity.geometry);
    auto near = document.queryEntities(view.boundingBox(), entity.space);
    std::ranges::reverse(near);
    for (const auto* other : near) {
        if (std::holds_alternative<SheetView>(other->geometry) || (!among.empty() && !std::ranges::binary_search(among, other->id))) {
            continue;
        }
        if (const auto framed = framedBy(view, *other); framed && sameFrame(view, *framed)) {
            Links links;
            links.frame = other->id;
            return links;
        }
    }
    return std::nullopt;
}

/// False when nothing changes. The object moved takes along what the view
/// shows; reshaped, it uncovers more or less of it.
bool followFrame(const Touched& touched, bool itself, Entity& entity) {
    auto& view = std::get<SheetView>(entity.geometry);
    const auto* source = touched.document.findEntity(entity.links->frame);
    if (source == nullptr || source->space != entity.space) {
        entity.links.reset();
        return true;
    }
    const auto framed = framedBy(view, *source);
    if (!framed) {
        return false; // no outline now; the next change may make one
    }
    if (itself) {
        if (sameFrame(view, *framed)) {
            return false;
        }
        entity.links.reset(); // taken elsewhere
        return true;
    }
    if (!sameShape(view, *framed)) {
        view = *framed;
        return true;
    }
    if (meet(view.center, framed->center)) {
        return false;
    }
    view.center = framed->center;
    return true;
}

/// `visit` gets every object the links say to follow.
void visitSources(const Links& links, const auto& visit) {
    std::ranges::for_each(links.boundary, visit);
    std::ranges::for_each(links.crossed, visit);
    if (links.slope) {
        visit(links.slope->top);
        visit(links.slope->foot);
    }
    if (links.through) {
        visit(links.through->view);
    }
    if (links.centred) {
        visit(links.centred->round);
    }
    if (links.frame.isValid()) {
        visit(links.frame);
    }
    for (const auto& anchor : links.points) {
        if (anchor) {
            visit(anchor->object);
            if (anchor->other.isValid()) {
                visit(anchor->other);
            }
        }
    }
}

bool followsAny(const Links& links, const auto& isIt) {
    bool any = false;
    visitSources(links, [&](EntityId id) { any = any || isIt(id); });
    return any;
}

} // namespace

bool canBeLinked(const EntityGeometry& geometry) noexcept {
    return isLinkedWhenDrawn(geometry) || std::holds_alternative<geo::LineSegment>(geometry) || std::holds_alternative<SheetView>(geometry);
}

bool isLinkedWhenDrawn(const EntityGeometry& geometry) noexcept {
    return std::holds_alternative<geo::Dimension>(geometry) || std::holds_alternative<geo::Hatch>(geometry)
        || isSlopeInsert(geometry);
}

std::shared_ptr<const Links> linksOf(const Document& document, const Entity& entity, std::span<const EntityId> among) {
    std::optional<Links> links;
    if (const auto* d = std::get_if<geo::Dimension>(&entity.geometry)) {
        links = linksOfDimension(Neighbours{document, entity.space, among}, *d);
        if (auto seen = linksThrough(document, *d, entity.space, among); seen && heldBy(seen) > heldBy(links)) {
            links = std::move(seen);
        }
        if (auto crossed = crossersOf(document, entity, among); !crossed.empty()) {
            links = links.value_or(Links{});
            links->crossed = std::move(crossed);
        }
    } else if (const auto* hatch = std::get_if<geo::Hatch>(&entity.geometry)) {
        links = linksOfHatch(document, *hatch, entity.space, among);
    } else if (isSlopeInsert(entity.geometry)) {
        links = linksOfSlope(document, entity, among);
    } else if (std::holds_alternative<geo::LineSegment>(entity.geometry)) {
        links = linksOfCentreLine(document, entity, among);
    } else if (std::holds_alternative<SheetView>(entity.geometry)) {
        links = linksOfView(document, entity, among);
    }
    return links ? std::make_shared<const Links>(std::move(*links)) : nullptr;
}

double viewFactorOf(const Document& document, const geo::Dimension& d, SpaceId space) {
    if (space.isModel() || d.kind == geo::DimensionKind::Angular) {
        return 1.0;
    }
    const bool onePoint = d.isRadial() || d.kind == geo::DimensionKind::Ordinate;
    const std::ptrdiff_t all = onePoint ? 1 : 2;
    if (heldBy(linksOfDimension(Neighbours{document, space, {}}, d)) >= all) {
        return 1.0;
    }
    for (const auto* entity : viewsOf(document, d, space)) {
        const auto& view = std::get<SheetView>(entity->geometry);
        const Neighbours seen{document, SpaceId::model(), {}, &view};
        const auto real = inModel(d, view);
        // A perpendicular or nearest point is on the object too, though the
        // dimension cannot hold on to it.
        const auto onObject = [&](const geo::Vec2& p) {
            return std::ranges::any_of(seen.at(p), [&](const Entity* e) {
                return e->distanceToPoint(p) <= kReach || anchorOn(*e, p).has_value();
            });
        };
        if (d.isRadial() ? linksOfDimension(seen, real).has_value() : onObject(real.first) && (onePoint || onObject(real.second))) {
            return 1.0 / view.scale;
        }
    }
    return 1.0;
}

void relinkCopies(Document& document, std::span<const EntityId> copies) {
    std::vector<EntityId> all{copies.begin(), copies.end()};
    std::ranges::sort(all);
    for (const auto id : all) {
        if (const auto* entity = document.findEntity(id); entity != nullptr && entity->links) {
            auto links = linksOf(document, *entity, all);
            if (!links && (isSlopeInsert(entity->geometry) || entity->links->centred)) {
                links = linksOf(document, *entity);
            }
            document.setLinks(id, std::move(links));
        }
    }
}

std::vector<Entity> followers(const Document& document, const EntityChanges& changes) {
    std::vector<Entity> out;
    if (changes.empty()) {
        return out;
    }
    const Touched touched{document, changes};
    SlopeFollower slopes{touched};
    for (const auto& entity : document.entities()) {
        // A new one has just been linked.
        if (!entity.links || touched.isAdded(entity.id)) {
            continue;
        }
        const bool itself = touched.isChanged(entity.id);
        if (!itself && !followsAny(*entity.links, [&](EntityId id) { return touched.has(id); })) {
            continue;
        }
        auto updated = entity;
        if (std::holds_alternative<geo::Dimension>(updated.geometry)) {
            if (followDimension(touched, itself, entity, updated)) {
                out.push_back(std::move(updated));
            }
        } else if (entity.links->centred) {
            if (followCentre(touched, itself, updated)) {
                out.push_back(std::move(updated));
            }
        } else if (entity.links->frame.isValid() && std::holds_alternative<SheetView>(updated.geometry)) {
            if (followFrame(touched, itself, updated)) {
                out.push_back(std::move(updated));
            }
        } else if (auto* hatch = std::get_if<geo::Hatch>(&updated.geometry)) {
            if (followHatch(touched, itself, entity, *hatch, updated.links)) {
                out.push_back(std::move(updated));
            }
        } else if (entity.links->slope && slopes.follow(itself, updated)) {
            out.push_back(std::move(updated));
        }
    }
    return out;
}

EntityChanges furtherChanges(std::span<const Entity> followers) {
    EntityChanges out;
    for (const auto& entity : followers) {
        if (std::holds_alternative<geo::LineSegment>(entity.geometry) || std::holds_alternative<SheetView>(entity.geometry)) {
            out.changed.push_back(entity.id);
        }
    }
    std::ranges::sort(out.changed);
    return out;
}

std::vector<Entity> followersOf(
    const Document& document,
    std::span<const EntityId> moving,
    const std::function<EntityGeometry(const Entity&)>& moved
) {
    std::vector<EntityId> moves{moving.begin(), moving.end()};
    std::ranges::sort(moves);
    const auto isMoving = [&](EntityId id) { return id.isValid() && std::ranges::binary_search(moves, id); };

    // A drawing of just the objects concerned, made at every step of the
    // mouse, so it has to stay small.
    constexpr std::size_t kMostFollowers = 200;
    std::size_t count = 0;
    std::vector<EntityId> wanted;
    for (const auto& entity : document.entities()) {
        if (!entity.links) {
            continue;
        }
        const auto& links = *entity.links;
        if (!isMoving(entity.id) && !followsAny(links, isMoving)) {
            continue;
        }
        wanted.push_back(entity.id);
        visitSources(links, [&](EntityId id) { wanted.push_back(id); });
        if (++count == kMostFollowers) {
            break;
        }
    }
    if (wanted.empty()) {
        return {};
    }
    std::ranges::sort(wanted);
    const auto repeated = std::ranges::unique(wanted);
    wanted.erase(repeated.begin(), repeated.end());

    std::vector<Entity> few;
    EntityChanges changes;
    for (const auto id : wanted) {
        if (const auto* entity = document.findEntity(id)) {
            few.push_back(*entity);
            if (isMoving(id)) {
                few.back().geometry = moved(*entity);
                changes.changed.push_back(id);
            }
        }
    }
    Document part;
    part.setLayers(document.layers(), document.activeLayerId());
    part.setTextStyles(document.textStyles());
    part.setDimensionStyles(document.dimensionStyles());
    part.setLeaderStyles(document.leaderStyles());
    part.setMultilineStyles(document.multilineStyles());
    part.restoreEntities(few);
    return followers(part, changes);
}

} // namespace pongocad::core::model
