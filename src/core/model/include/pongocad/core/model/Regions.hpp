#pragma once

#include <pongocad/core/geometry/Region.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Entity.hpp>
#include <pongocad/core/model/Ids.hpp>

#include <optional>
#include <span>
#include <vector>

namespace pongocad::core::model {

/// The object as a region: a region itself, or what one closed curve bounds.
/// nullopt when it bounds nothing on its own.
[[nodiscard]] std::optional<geometry::Region> asRegion(const EntityGeometry& geometry);

struct NewRegion {
    geometry::Region region;
    EntityId like{};          ///< the object it looks like
    bool replacesOne{false};  ///< made of `like` alone
};

struct NewRegions {
    std::vector<NewRegion> made;
    std::vector<EntityId> used; ///< objects the regions are made of
};

/// Regions made of the listed objects: one of every closed curve, and one of
/// every area that open ones close together. One within another makes no hole.
[[nodiscard]] NewRegions makeRegions(const Document& document, std::span<const EntityId> ids);

} // namespace pongocad::core::model
