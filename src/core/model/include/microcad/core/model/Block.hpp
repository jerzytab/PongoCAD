#pragma once

#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Entity.hpp>
#include <microcad/core/model/Insert.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace microcad::core::model {

/// A named group of objects, drawn wherever an Insert places it. Objects on
/// layer "0" take the layer of the insert, objects coloured "JakBlok" its
/// colour. Made by makeBlock() only.
struct BlockDefinition {
    std::string name;
    geometry::Vec2 base{};
    std::vector<Entity> entities; ///< ids 1, 2... in draw order
    std::size_t partCount{0};     ///< objects drawn, with those of nested blocks
    std::size_t depth{1};         ///< 1 without nested blocks

    /// Files may nest blocks so that a few lines draw billions of objects.
    [[nodiscard]] bool isTooLarge() const noexcept { return partCount > 1'000'000 || depth > 64; }
};

using BlockPtr = std::shared_ptr<const BlockDefinition>;

/// Names DXF can hold. "*" starts those programs make up.
[[nodiscard]] bool isValidBlockName(std::string_view name) noexcept;

[[nodiscard]] BlockPtr makeBlock(std::string name, const geometry::Vec2& base, std::vector<Entity> entities);

/// Whether `block` has the named one inside, at any depth.
[[nodiscard]] bool usesBlock(const BlockDefinition& block, std::string_view name) noexcept;

/// Everything an insert draws, in drawing coordinates and with the layer and
/// colour taken from the insert where the contents ask for it. No inserts are
/// left; each part has the id of the insert. Empty for other objects.
[[nodiscard]] std::vector<Entity> partsOf(const Entity& insert);

/// ROZBIJ: what an object falls into, or nothing. An insert gives the objects
/// of its block with their own layers and colours, nested blocks whole.
[[nodiscard]] std::vector<Entity> explodeEntity(const Entity& entity);

} // namespace microcad::core::model
