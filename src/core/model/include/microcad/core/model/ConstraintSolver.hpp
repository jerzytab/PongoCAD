#pragma once

#include <microcad/core/model/BlockParameters.hpp>
#include <microcad/core/model/Entity.hpp>

#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace microcad::core::model {

/// Gives an object by its id; null when there is none.
using EntityLookup = std::function<const Entity*(EntityId)>;

/// Where the place is; nullopt for a curve and for what the object does not have.
[[nodiscard]] std::optional<geometry::Vec2> pointAt(const Entity& entity, const ConstraintPlace& place) noexcept;
/// The points of the object a constraint can hold, and its lines and curves.
[[nodiscard]] std::vector<ConstraintPlace> placesOf(const Entity& entity);
/// The point of the object nearest to `near`; nullopt when it has none.
[[nodiscard]] std::optional<ConstraintPlace> pointNear(const Entity& entity, const geometry::Vec2& near);
/// The line, circle or arc of the object nearest to `near`.
[[nodiscard]] std::optional<ConstraintPlace> curveNear(const Entity& entity, const geometry::Vec2& near);
/// Whether the place is a line, not a circle or an arc.
[[nodiscard]] bool isLine(const Entity& entity, const ConstraintPlace& place) noexcept;

/// Whether the constraint makes sense for the objects it names.
[[nodiscard]] bool canHold(const BlockConstraint& constraint, const EntityLookup& find);
/// Whether it is met now; false when it cannot hold at all.
[[nodiscard]] bool holds(const BlockConstraint& constraint, const EntityLookup& find);
[[nodiscard]] bool canMeasure(const BlockMeasure& measure, const EntityLookup& find);

/// Puts the start, the end and the angle of each parameter with a measure where
/// the objects have them now, and fixed points where they are.
void measureAll(BlockBehavior& behavior, const EntityLookup& find);
/// Drops the constraints and the measured parameters that `find` has no objects for.
void dropBroken(BlockBehavior& behavior, const EntityLookup& find);

struct ConstraintRequest {
    std::vector<BlockValue> values{};  ///< of the parameters, by their places; missing ones as measured last
    std::vector<EntityId> steady{};    ///< objects that others should follow
    bool measures{true};               ///< whether the values must hold, not only the constraints
    std::vector<Entity> before{};      ///< steady ones as they were: what was not moved in them gives way first
    std::vector<EntityId> still{};     ///< objects that must not change
    bool nearSteady{false};            ///< whether only what is tied to the steady objects, or gets another value, is looked at
};
/// The objects that have to change so that everything in `behavior` holds. The
/// others stay, and what need not move does not. nullopt when it cannot be.
[[nodiscard]] std::optional<std::vector<Entity>> solveConstraints(
    const BlockBehavior& behavior, const EntityLookup& find, const ConstraintRequest& request
);

} // namespace microcad::core::model
