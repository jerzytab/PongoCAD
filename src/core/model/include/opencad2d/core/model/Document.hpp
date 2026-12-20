#pragma once

#include <opencad2d/core/geometry/BoundingBox.hpp>
#include <opencad2d/core/index/SpatialIndex.hpp>
#include <opencad2d/core/model/Entity.hpp>
#include <opencad2d/core/model/Ids.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace opencad2d::core::model {

class Document {
public:
    Document();

    [[nodiscard]] const std::string& name() const noexcept;
    void setName(std::string newName);

    // Layer management
    [[nodiscard]] const std::vector<Layer>& layers() const noexcept;
    [[nodiscard]] const Layer* findLayer(LayerId id) const noexcept;
    [[nodiscard]] const Layer* findLayerByName(std::string_view name) const noexcept;
    [[nodiscard]] LayerId activeLayerId() const noexcept;
    void setActiveLayerId(LayerId id) noexcept;

    /// Creates a new layer with a unique name (suffix added if the name is taken).
    LayerId addLayer(std::string name, ColorRgb color);
    /// Updates name/colour/visibility flags. Returns false when the layer does not
    /// exist or the new name collides with another layer.
    bool updateLayer(const Layer& updated);
    /// Returns false when the layer cannot be deleted (layer "0", active layer, or
    /// a layer that still contains entities).
    [[nodiscard]] bool canRemoveLayer(LayerId id) const noexcept;
    bool removeLayer(LayerId id);
    [[nodiscard]] std::size_t entityCountOnLayer(LayerId id) const noexcept;
    /// Replaces the full layer table (used by undo/redo of layer edits).
    void setLayers(std::vector<Layer> newLayers, LayerId newActive);
    [[nodiscard]] std::string makeUniqueLayerName(std::string_view baseName) const;

    [[nodiscard]] ColorRgb activeColor() const noexcept;
    void setActiveColor(ColorRgb color) noexcept;

    [[nodiscard]] ColorRgb resolveEntityColor(const Entity& entity) const noexcept;

    // Entity management
    //
    // Entities are kept sorted by id. Ids only grow, so this is also creation
    // order, which is the draw order; undo restores an entity to its old place.

    [[nodiscard]] std::size_t entityCount() const noexcept;
    [[nodiscard]] const std::vector<Entity>& entities() const noexcept;
    /// O(log n). The pointer is invalidated by any entity mutation.
    [[nodiscard]] const Entity* findEntity(EntityId id) const noexcept;

    /// Entities whose search bounds (see searchBounds) intersect `area`, in
    /// draw order. Layer visibility is not filtered. Pointers are invalidated
    /// by any entity mutation.
    [[nodiscard]] std::vector<const Entity*> queryEntities(const geometry::BoundingBox& area) const;

    EntityId addEntity(
        EntityGeometry geometry,
        std::optional<LayerId> layerId = std::nullopt,
        std::optional<ColorRgb> color = std::nullopt
    );

    /// Re-inserts an entity (undo/redo) at its id position. Ignored when the
    /// id is already present.
    void restoreEntity(const Entity& entity);
    /// Batch version of restoreEntity: one O(n + k log k) merge.
    void restoreEntities(std::span<const Entity> restored);
    bool updateEntity(const Entity& updated);
    std::optional<Entity> removeEntity(EntityId id);
    /// Removes all listed entities in one pass; unknown ids are skipped.
    /// Returns the removed entities in draw order.
    std::vector<Entity> removeEntities(std::span<const EntityId> ids);
    void clearEntities() noexcept;

    [[nodiscard]] geometry::BoundingBox computeExtents() const noexcept;

    /// Changes whenever entities or layers change (cache key for rendering).
    [[nodiscard]] std::uint64_t revision() const noexcept {
        return revision_;
    }

private:
    [[nodiscard]] std::vector<Entity>::iterator lowerBound(EntityId id) noexcept;
    [[nodiscard]] std::vector<Entity>::const_iterator lowerBound(EntityId id) const noexcept;
    void indexEntity(const Entity& entity);

    std::string name_{"Rysunek1"};
    std::vector<Layer> layers_{};
    LayerId activeLayerId_{1};
    ColorRgb activeColor_{ColorRgb::fromByLayer()};
    std::vector<Entity> entities_{};
    index::SpatialIndex spatialIndex_{};
    std::uint64_t nextEntityId_{1};
    std::uint64_t revision_{0};
    std::uint64_t nextLayerId_{6};
};

} // namespace opencad2d::core::model
