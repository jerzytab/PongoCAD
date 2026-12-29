#include <pongocad/core/model/BlockTies.hpp>

#include <pongocad/core/model/BlockFormulas.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <numeric>
#include <set>

namespace pongocad::core::model {

namespace {

using geometry::Vec2;
using Spot = ConstraintSpot;

template <typename Behavior, typename Call>
void eachPlaces(Behavior& behavior, const Call& call) {
    for (auto& constraint : behavior.constraints) {
        call(constraint.places);
    }
    for (auto& p : behavior.parameters) {
        if (p.measure) {
            call(p.measure->places);
        }
    }
}

} // namespace

EntityLookup lookupIn(const Document& document) {
    return [&document](EntityId id) { return document.findEntity(id); };
}

std::vector<Entity> tiedObjects(const Document& contents) {
    std::set<EntityId> ids;
    eachPlaces(contents.ties(), [&](const auto& places) {
        for (const auto& place : places) {
            ids.insert(place.object);
        }
    });
    std::vector<Entity> out;
    for (const auto id : ids) {
        if (const auto* entity = contents.findEntity(id)) {
            out.push_back(*entity);
        }
    }
    return out;
}

std::vector<EntityId> lockedOf(const Document& contents, const BlockBehavior& behavior) {
    std::vector<EntityId> out;
    if (std::ranges::none_of(contents.layers(), &Layer::locked)) {
        return out;
    }
    eachPlaces(behavior, [&](const auto& places) {
        for (const auto& place : places) {
            const auto* entity = contents.findEntity(place.object);
            const auto* layer = entity != nullptr ? contents.findLayer(entity->layerId) : nullptr;
            if (layer != nullptr && layer->locked) {
                out.push_back(place.object);
            }
        }
    });
    return out;
}

namespace {

/// Drops the constraints of polylines with other vertices than they had, and
/// those between spaces, where an object has been moved to another one.
void dropOutdated(BlockBehavior& behavior, const EntityLookup& find, const std::vector<Entity>& before) {
    const auto isOutdated = [&](EntityId id) {
        const auto was = std::ranges::lower_bound(before, id, {}, &Entity::id);
        const auto* own = was != before.end() && was->id == id ? std::get_if<geometry::Polyline>(&was->geometry) : nullptr;
        const auto* entity = find(id);
        const auto* now = entity != nullptr ? std::get_if<geometry::Polyline>(&entity->geometry) : nullptr;
        return own != nullptr && (now == nullptr || now->vertices.size() != own->vertices.size());
    };
    eachPlaces(behavior, [&](auto& places) {
        const auto* first = places.empty() ? nullptr : find(places.front().object);
        for (auto& place : places) {
            const auto* entity = find(place.object);
            if (first != nullptr && entity != nullptr && (entity->space != first->space || isOutdated(place.object))) {
                place.object = {};
            }
        }
    });
    dropBroken(behavior, find);
}

/// Whether the edit has only turned what should be level or upright, so the
/// user wants it that way.
bool isTurned(const BlockConstraint& constraint, const EntityLookup& find, const std::vector<Entity>& before) {
    if (constraint.kind != ConstraintKind::Horizontal && constraint.kind != ConstraintKind::Vertical) {
        return false;
    }
    auto places = constraint.places;
    if (places.size() == 1) {
        places.push_back(places.front());
        places[0].spot = Spot::Start;
        places[1].spot = Spot::End;
    }
    std::array<Vec2, 2> was{};
    std::array<Vec2, 2> now{};
    for (std::size_t i = 0; i < 2; ++i) {
        const auto own = std::ranges::lower_bound(before, places[i].object, {}, &Entity::id);
        if (own == before.end() || own->id != places[i].object) {
            return false;
        }
        was[i] = pointAt(*own, places[i]).value_or(Vec2{});
        now[i] = pointAt(*find(places[i].object), places[i]).value_or(Vec2{});
    }
    const double length = was[0].distanceTo(was[1]);
    return std::abs(now[0].distanceTo(now[1]) - length) <= 1e-9 * std::max(length, 1.0);
}

} // namespace

std::optional<KeptTies> keepTies(
    const Document& contents, const EntityChanges& changes, const std::vector<Entity>& before, const std::vector<Reshaped>& reshaped
) {
    const auto& known = contents.ties();
    if (!known.ties() || changes.empty()) {
        return std::nullopt;
    }
    KeptTies out;
    out.behavior = known;
    const auto find = lookupIn(contents);
    dropOutdated(out.behavior, find, before);
    out.letGo = keepReshaped(out.behavior, reshaped, find);
    const auto isChanged = [&](const ConstraintPlace& place) { return std::ranges::binary_search(changes.changed, place.object); };
    out.letGo += std::erase_if(out.behavior.constraints, [&](const auto& c) {
        return std::ranges::all_of(c.places, isChanged) && isTurned(c, find, before) && !holds(c, find);
    });
    const auto valuesNow = [&] {
        auto counted = withFormulas(out.behavior, {}); // the others are as drawn
        return counted ? std::move(counted->values) : std::vector<BlockValue>{};
    };
    ConstraintRequest request;
    request.values = valuesNow();
    request.steady = changes.changed;
    std::ranges::copy(changes.added, std::back_inserter(request.steady)); // a script copies and changes in one step
    request.before = before;
    request.still = lockedOf(contents, out.behavior);
    request.nearSteady = contents.blockBehavior() == nullptr;
    auto followers = solveConstraints(out.behavior, find, request);
    if (!followers) {
        request.measures = false;
        followers = solveConstraints(out.behavior, find, request);
    }
    if (followers) {
        out.entities = std::move(*followers);
    } else {
        out.letGo += std::erase_if(out.behavior.constraints, [&](const auto& c) { return !holds(c, find); });
    }
    const EntityLookup now = [&](EntityId id) -> const Entity* {
        const auto it = std::ranges::find(out.entities, id, &Entity::id);
        return it != out.entities.end() ? &*it : find(id);
    };
    measureAll(out.behavior, now);
    if (!request.measures && out.behavior.hasFormulas()) { // the edit has given new values: formulas count from them
        request.measures = true;
        request.values = valuesNow();
        if (auto more = solveConstraints(out.behavior, now, request)) {
            for (auto& entity : *more) {
                const auto it = std::ranges::find(out.entities, entity.id, &Entity::id);
                (it != out.entities.end() ? *it : out.entities.emplace_back()) = std::move(entity);
            }
            measureAll(out.behavior, now);
        }
    }
    return out.entities.empty() && out.behavior == known ? std::nullopt : std::optional{std::move(out)};
}

// ---------------------------------------------------------------- AUTOCONSTRAIN

namespace {

/// Things that are told to be the same, one after another.
class Groups {
public:
    explicit Groups(std::size_t count) : parent_(count) { std::iota(parent_.begin(), parent_.end(), std::size_t{0}); }

    /// False when they are together already.
    bool join(std::size_t a, std::size_t b) {
        const auto from = rootOf(a);
        const auto to = rootOf(b);
        parent_[from] = to;
        return from != to;
    }

private:
    std::size_t rootOf(std::size_t i) const {
        while (parent_[i] != i) {
            i = parent_[i];
        }
        return i;
    }
    std::vector<std::size_t> parent_;
};

struct Side {
    ConstraintPlace place{};
    Vec2 from{};
    Vec2 to{};
    [[nodiscard]] Vec2 way() const noexcept { return (to - from).normalized(); }
};

struct Curve {
    ConstraintPlace place{};
    Vec2 centre{};
    double radius{0.0};
};

} // namespace

std::vector<BlockConstraint> constraintsFound(std::span<const Entity> entities, const std::vector<BlockConstraint>& known) {
    std::vector<ConstraintPlace> points;
    std::vector<Vec2> where;
    std::vector<Side> sides;
    std::vector<Curve> curves;
    geometry::BoundingBox box;
    for (const auto& entity : entities) {
        box.expandToInclude(entity.boundingBox());
        for (const auto& place : placesOf(entity)) {
            if (place.spot == Spot::Start || place.spot == Spot::End) {
                points.push_back(place);
                where.push_back(*pointAt(entity, place));
            } else if (isLine(entity, place)) {
                const Side side{place, *pointAt(entity, {entity.id, place.part, Spot::Start}), *pointAt(entity, {entity.id, place.part, Spot::End})};
                if (!geometry::areClose(side.from, side.to)) {
                    sides.push_back(side);
                }
            } else if (place.spot == Spot::Curve) {
                const auto* circle = std::get_if<geometry::Circle>(&entity.geometry);
                const auto* arc = std::get_if<geometry::Arc>(&entity.geometry);
                curves.push_back({place, circle != nullptr ? circle->center : arc->center, circle != nullptr ? circle->radius : arc->radius});
            }
        }
    }
    const double same = 1e-7 * std::max({1e-3, box.max.x - box.min.x, box.max.y - box.min.y});
    constexpr double kSameWay = 1e-7;
    std::vector<BlockConstraint> out;
    const auto isKnown = [&](ConstraintKind kind, const std::vector<ConstraintPlace>& places) {
        return std::ranges::any_of(known, [&](const auto& c) { return c.kind == kind && std::ranges::is_permutation(c.places, places); });
    };
    const auto add = [&](ConstraintKind kind, std::vector<ConstraintPlace> places) {
        if (!isKnown(kind, places)) {
            out.push_back({kind, std::move(places)});
        }
    };

    // Ends in one place, each said once; the sides of a polyline are joined by themselves.
    Groups joints{points.size()};
    std::vector<std::size_t> order(points.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, {}, [&](std::size_t i) { return where[i].x; });
    std::vector<std::pair<std::size_t, std::size_t>> together;
    for (std::size_t i = 0; i < order.size(); ++i) {
        for (std::size_t j = i + 1; j < order.size() && where[order[j]].x - where[order[i]].x <= same; ++j) {
            if (where[order[i]].distanceTo(where[order[j]]) <= same) {
                together.emplace_back(std::min(order[i], order[j]), std::max(order[i], order[j]));
            }
        }
    }
    for (const auto& [a, b] : together) {
        if (points[a].object == points[b].object || isKnown(ConstraintKind::Coincident, {points[a], points[b]})) {
            joints.join(a, b);
        }
    }
    for (const auto& [a, b] : together) {
        if (points[a].object != points[b].object && joints.join(a, b)) {
            add(ConstraintKind::Coincident, {points[a], points[b]});
        }
    }

    // Each direction is told once: from the axes, or from the first line that goes there.
    std::vector<const Side*> leaders;
    for (const auto& side : sides) {
        const auto way = side.way();
        if (std::abs(way.y) < kSameWay) {
            add(ConstraintKind::Horizontal, {side.place});
        } else if (std::abs(way.x) < kSameWay) {
            add(ConstraintKind::Vertical, {side.place});
        } else if (const auto it = std::ranges::find_if(leaders, [&](const auto* l) { return std::abs(l->way().cross(way)) < kSameWay; });
                   it != leaders.end()) {
            add(ConstraintKind::Parallel, {(*it)->place, side.place});
        } else {
            if (const auto across = std::ranges::find_if(leaders, [&](const auto* l) { return std::abs(l->way().dot(way)) < kSameWay; });
                across != leaders.end()) {
                add(ConstraintKind::Perpendicular, {(*across)->place, side.place});
            }
            leaders.push_back(&side);
        }
    }

    Groups centres{curves.size()};
    for (std::size_t i = 0; i < curves.size(); ++i) {
        for (std::size_t j = i + 1; j < curves.size(); ++j) {
            if (curves[i].centre.distanceTo(curves[j].centre) <= same && centres.join(i, j)) {
                add(ConstraintKind::Concentric, {curves[i].place, curves[j].place});
            }
        }
    }
    // Curves that touch a line or another curve where an end of one of them is.
    const auto endsAt = [&](EntityId id, const Vec2& at) {
        for (std::size_t i = 0; i < points.size(); ++i) {
            if (points[i].object == id && where[i].distanceTo(at) <= same) {
                return true;
            }
        }
        return false;
    };
    for (std::size_t i = 0; i < curves.size(); ++i) {
        const auto& curve = curves[i];
        for (const auto& side : sides) {
            const auto foot = side.from + side.way() * (curve.centre - side.from).dot(side.way());
            if (std::abs(foot.distanceTo(curve.centre) - curve.radius) <= same
                && geometry::LineSegment{side.from, side.to}.distanceToPoint(foot) <= same
                && (endsAt(curve.place.object, foot) || std::holds_alternative<geometry::Circle>(std::ranges::find(entities, curve.place.object, &Entity::id)->geometry))) {
                add(ConstraintKind::Tangent, {side.place, curve.place});
            }
        }
        for (std::size_t j = i + 1; j < curves.size(); ++j) {
            const auto& other = curves[j];
            const double apart = curve.centre.distanceTo(other.centre);
            const bool outside = std::abs(apart - curve.radius - other.radius) <= same;
            if (apart <= same || (!outside && std::abs(apart - std::abs(curve.radius - other.radius)) > same)) {
                continue;
            }
            const auto towards = (other.centre - curve.centre) * ((outside || curve.radius > other.radius ? curve.radius : -curve.radius) / apart);
            const auto touch = curve.centre + towards;
            if (endsAt(curve.place.object, touch) && endsAt(other.place.object, touch)) {
                add(ConstraintKind::Tangent, {curve.place, other.place});
            }
        }
    }
    return out;
}

} // namespace pongocad::core::model
