#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/index/SpatialIndex.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/CoordinateSystem.hpp>
#include <pongocad/core/model/DrawOrder.hpp>
#include <pongocad/core/model/Entity.hpp>
#include <pongocad/core/model/Ids.hpp>
#include <pongocad/core/model/LayerState.hpp>
#include <pongocad/core/model/Layout.hpp>
#include <pongocad/core/model/Annotations.hpp>
#include <pongocad/core/model/ImageSettings.hpp>
#include <pongocad/core/model/MapContents.hpp>
#include <pongocad/core/model/Note.hpp>
#include <pongocad/core/model/ObjectData.hpp>
#include <pongocad/core/model/PointStyle.hpp>
#include <pongocad/core/model/ProjectSettings.hpp>
#include <pongocad/core/model/Ucs.hpp>
#include <pongocad/core/model/View.hpp>
#include <pongocad/core/model/Units.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pongocad::core::model {

/// Old and new names of styles, all changed at once.
using StyleRenames = std::vector<std::pair<std::string, std::string>>;

struct TextStyles {
    std::vector<geometry::TextStyle> styles{geometry::TextStyle{}};
    std::size_t current{0};

    [[nodiscard]] bool operator==(const TextStyles&) const noexcept = default;
};

struct DimensionStyles {
    std::vector<geometry::DimensionStyle> styles{geometry::DimensionStyle{}};
    std::size_t current{0};

    [[nodiscard]] bool operator==(const DimensionStyles&) const noexcept = default;
};

struct LeaderStyles {
    std::vector<geometry::LeaderStyle> styles{geometry::LeaderStyle{}};
    std::size_t current{0};

    [[nodiscard]] bool operator==(const LeaderStyles&) const noexcept = default;
};

struct MultilineStyles {
    std::vector<MultilineStyle> styles{MultilineStyle{}};
    std::size_t current{0};

    [[nodiscard]] bool operator==(const MultilineStyles&) const noexcept = default;
};

struct TableStyles {
    std::vector<geometry::TableStyle> styles{geometry::TableStyle{}};
    std::size_t current{0};

    [[nodiscard]] bool operator==(const TableStyles&) const noexcept = default;
};

/// Which objects a command touched.
struct EntityChanges {
    std::vector<EntityId> added{};   ///< sorted, like the others
    std::vector<EntityId> changed{};
    std::vector<EntityId> removed{};

    [[nodiscard]] bool empty() const noexcept { return added.empty() && changed.empty() && removed.empty(); }
};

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
    /// a layer still used by entities or blocks).
    [[nodiscard]] bool canRemoveLayer(LayerId id) const noexcept;
    bool removeLayer(LayerId id);
    /// Counts the contents of block definitions too.
    [[nodiscard]] std::size_t entityCountOnLayer(LayerId id) const noexcept;
    /// Replaces the full layer table (used by undo/redo of layer edits).
    void setLayers(std::vector<Layer> newLayers, LayerId newActive);
    [[nodiscard]] std::string makeUniqueLayerName(std::string_view baseName) const;

    /// Saved settings of the layers, under names that differ in more than case.
    [[nodiscard]] const std::vector<LayerState>& layerStates() const noexcept;
    void setLayerStates(std::vector<LayerState> states);

    /// What can be told about the objects. The data of objects are looked up here by names.
    [[nodiscard]] const std::vector<DataSet>& dataSets() const noexcept { return dataSets_; }
    /// Leaves out sets and fields with a wrong name or one that is there already.
    void setDataSets(std::vector<DataSet> sets);

    [[nodiscard]] ColorRgb activeColor() const noexcept;
    void setActiveColor(ColorRgb color) noexcept;

    /// `looks`: of the layers in the sheet view through which the entity is seen.
    [[nodiscard]] ColorRgb resolveEntityColor(const Entity& entity, std::span<const LayerLook> looks = {}) const noexcept;

    // Linetypes, sorted by ids. Only PURGE takes them away; adding one needs no
    // undo, as an unused entry changes nothing in the drawing.
    [[nodiscard]] const std::vector<Linetype>& linetypes() const noexcept;
    /// nullptr for "ByLayer" and unknown ids.
    [[nodiscard]] const Linetype* findLinetype(LinetypeId id) const noexcept;
    /// Ignores ASCII case, as DXF does ("Hidden" is "HIDDEN").
    [[nodiscard]] const Linetype* findLinetypeByName(std::string_view name) const noexcept;
    /// Adds a linetype, or replaces the pattern of the one with that name.
    /// "Continuous" cannot be changed.
    LinetypeId defineLinetype(std::string name, std::string description, geometry::LinePattern pattern);
    LinetypeId defineLinetype(std::string name, std::string description, std::vector<double> dashes);

    /// Replaces the table by some of its entries, or by what it was before.
    /// "Continuous" has to be the first.
    void setLinetypes(std::vector<Linetype> linetypes);

    [[nodiscard]] const LineSettings& lineSettings() const noexcept;
    void setLineSettings(const LineSettings& settings) noexcept;

    [[nodiscard]] const PointStyle& pointStyle() const noexcept { return pointStyle_; }
    /// Ignores a style that is not valid.
    void setPointStyle(const PointStyle& style) noexcept;
    [[nodiscard]] const ImageSettings& imageSettings() const noexcept { return imageSettings_; }
    void setImageSettings(const ImageSettings& settings) noexcept;

    /// Scales offered in lists, from the largest. Any other one may be typed.
    [[nodiscard]] const std::vector<double>& scales() const noexcept { return scales_; }
    /// Sorts them; leaves out doubles and what is not positive. An empty list is ignored.
    void setScales(std::vector<double> scales);

    /// How numbers are shown and read; the objects do not depend on it.
    [[nodiscard]] const DrawingUnits& units() const noexcept;
    /// Ignores units that are not valid.
    void setUnits(const DrawingUnits& units) noexcept;

    [[nodiscard]] const AnnotationSettings& annotation() const noexcept;
    /// Leaves the objects as they are; see changedByAnnotation().
    void setAnnotation(const AnnotationSettings& settings) noexcept;
    /// In the model, not shown at the current scale because it does not have it.
    [[nodiscard]] bool isHiddenByScale(const Entity& entity) const noexcept;
    /// Of a block being edited: whether the look shown leaves the object out.
    [[nodiscard]] bool isHiddenByLook(const Entity& entity) const noexcept;

    /// What is dynamic in the block whose contents this drawing holds while it is
    /// edited; nullptr in other drawings. Files do not keep them.
    [[nodiscard]] const BlockBehavior* blockBehavior() const noexcept;
    void setBlockBehavior(std::optional<BlockBehavior> behavior);
    /// The constraints between the objects: of the block that is edited, with
    /// all that is dynamic in it, or else of the drawing.
    [[nodiscard]] const BlockBehavior& ties() const noexcept { return blockBehavior_ ? *blockBehavior_ : drawingTies_; }
    void setTies(BlockBehavior ties);
    /// Whether the object cannot be seen nor chosen now, being of another look or put out of sight.
    [[nodiscard]] bool isOutOfReach(const Entity& entity) const noexcept {
        return (!othersShown_ && isHiddenByLook(entity)) || hidden_.contains(entity.id);
    }
    /// Objects put out of sight for a while. A way of looking, not a change: files do not keep it.
    [[nodiscard]] const std::set<EntityId>& hiddenObjects() const noexcept { return hidden_; }
    void hideObjects(std::span<const EntityId> ids);
    void showHiddenObjects() noexcept;
    /// Other after each of the two above, for what is kept of the picture.
    [[nodiscard]] std::uint64_t hidingRevision() const noexcept { return hidingRevision_; }
    /// The bit of the look of that block that is shown, and which new objects
    /// belong to; 0: all objects are shown. A way of looking, not a change.
    [[nodiscard]] std::uint32_t shownLook() const noexcept;
    void setShownLook(std::uint32_t bit) noexcept { shownLook_ = bit; }
    /// Whether the objects of the other looks can be seen and chosen too.
    [[nodiscard]] bool othersShown() const noexcept { return othersShown_; }
    void setOthersShown(bool shown) noexcept { othersShown_ = shown; }

    /// Of the model; sheets have none.
    [[nodiscard]] const CoordinateSystem& coordinateSystem() const noexcept { return coordinateSystem_; }
    void setCoordinateSystem(CoordinateSystem system) noexcept;

    /// Files of maps under the model. They lie in its coordinate system.
    [[nodiscard]] const MapContents& mapContents() const noexcept { return mapContents_; }
    void setMapContents(MapContents contents) noexcept;

    /// In the order they were written.
    [[nodiscard]] const std::vector<Note>& notes() const noexcept { return notes_; }
    void setNotes(std::vector<Note> notes) noexcept;

    [[nodiscard]] const ProjectSettings& project() const noexcept;
    void setProject(ProjectSettings project) noexcept;
    /// Of the current space: sheets have only the world system.
    [[nodiscard]] Ucs ucs() const noexcept;
    /// Of the model.
    [[nodiscard]] const UcsState& ucsState() const noexcept;
    void setUcsState(UcsState state) noexcept;
    /// The direction that is level on the screen in the model, 0 to a full turn.
    /// How one looks at the drawing is not undone, so no command sets it.
    [[nodiscard]] geometry::Angle viewRotation() const noexcept;
    void setViewRotation(geometry::Angle level) noexcept;
    [[nodiscard]] const std::vector<NamedView>& namedViews() const noexcept { return namedViews_; }
    void setNamedViews(std::vector<NamedView> views) noexcept;
    /// The parts of the screen the model was left in; empty: one.
    [[nodiscard]] const std::vector<ScreenPart>& screenParts() const noexcept { return screenParts_; }
    /// Looking around is no change of the drawing, other frames are.
    void setScreenParts(std::vector<ScreenPart> parts) noexcept;
    [[nodiscard]] const std::vector<NamedScreenParts>& namedScreenParts() const noexcept { return namedScreenParts_; }
    void setNamedScreenParts(std::vector<NamedScreenParts> named) noexcept;

    // Text styles, kept like the dimension styles below. A dimension style
    // has a copy of the text style it uses.
    [[nodiscard]] const TableStyles& tableStyles() const noexcept;
    [[nodiscard]] const geometry::TableStyle& currentTableStyle() const noexcept;
    [[nodiscard]] const geometry::TableStyle* findTableStyle(std::string_view name) const noexcept;
    /// Tables of a style take its new values.
    /// Those listed in `renames` stay with their style under its new name.
    void setTableStyles(TableStyles styles, const StyleRenames& renames = {});
    /// By a table, in blocks too. An unused style may go.
    [[nodiscard]] bool isTableStyleUsed(std::string_view name) const noexcept;

    [[nodiscard]] const TextStyles& textStyles() const noexcept;
    [[nodiscard]] const geometry::TextStyle& currentTextStyle() const noexcept;
    /// Ignores ASCII case, as DXF does.
    [[nodiscard]] const geometry::TextStyle* findTextStyle(std::string_view name) const noexcept;
    /// Replaces the table and restyles texts, dimension styles and dimensions.
    /// An empty table or a current index outside it is ignored.
    void setTextStyles(TextStyles styles, const StyleRenames& renames = {});
    /// By an object, in blocks too, or by a style of dimensions, leaders or tables.
    [[nodiscard]] bool isTextStyleUsed(std::string_view name) const noexcept;

    // Dimension styles. Each dimension carries a copy of its style; the
    // document keeps those copies equal to the table, and adds a style that
    // arrives with a dimension.
    [[nodiscard]] const DimensionStyles& dimensionStyles() const noexcept;
    [[nodiscard]] const geometry::DimensionStyle& currentDimensionStyle() const noexcept;
    /// Ignores ASCII case, as DXF does.
    [[nodiscard]] const geometry::DimensionStyle* findDimensionStyle(std::string_view name) const noexcept;
    /// Replaces the table and restyles the dimensions. An empty table or a
    /// current index outside it is ignored.
    void setDimensionStyles(DimensionStyles styles, const StyleRenames& renames = {});
    /// By a dimension, in blocks too.
    [[nodiscard]] bool isDimensionStyleUsed(std::string_view name) const noexcept;

    // Leader styles, kept in the same way.
    [[nodiscard]] const LeaderStyles& leaderStyles() const noexcept;
    [[nodiscard]] const geometry::LeaderStyle& currentLeaderStyle() const noexcept;
    [[nodiscard]] const geometry::LeaderStyle* findLeaderStyle(std::string_view name) const noexcept;
    void setLeaderStyles(LeaderStyles styles, const StyleRenames& renames = {});
    /// By a leader, in blocks too.
    [[nodiscard]] bool isLeaderStyleUsed(std::string_view name) const noexcept;

    // Multiline styles, kept in the same way.
    [[nodiscard]] const MultilineStyles& multilineStyles() const noexcept;
    [[nodiscard]] const MultilineStyle& currentMultilineStyle() const noexcept;
    [[nodiscard]] const MultilineStyle* findMultilineStyle(std::string_view name) const noexcept;
    void setMultilineStyles(MultilineStyles styles, const StyleRenames& renames = {});
    /// By a multiline, in blocks too.
    [[nodiscard]] bool isMultilineStyleUsed(std::string_view name) const noexcept;

    // Blocks. Inserts share the definitions of this table; it is ordered so
    // that a block comes after those it contains. A definition that arrives
    // with an insert is added.
    [[nodiscard]] const std::vector<BlockPtr>& blocks() const noexcept;
    /// Ignores ASCII case, as DXF does; null for an unknown name.
    [[nodiscard]] BlockPtr findBlock(std::string_view name) const noexcept;
    /// Whether the block has a name, does not contain itself and is not too large.
    [[nodiscard]] bool canDefineBlock(const BlockPtr& block) const noexcept;
    /// Adds a block, or replaces the one with that name in every insert.
    /// False, with nothing changed, unless canDefineBlock().
    bool defineBlock(const BlockPtr& block);
    /// Also renames the inserts, in blocks too. False, with nothing changed, for
    /// an unknown block, a wrong name and a name of another block.
    bool renameBlock(std::string_view name, std::string newName);
    /// Replaces the whole table (undo).
    void setBlocks(std::vector<BlockPtr> blocks);

    // Layouts, in the order of their tabs. All spaces share the layers,
    // styles and blocks; entities() lists the objects of every space.
    [[nodiscard]] const std::vector<Layout>& layouts() const noexcept;
    [[nodiscard]] const Layout* findLayout(SpaceId id) const noexcept;
    /// Replaces the table. When the current layout is gone, the model is current.
    void setLayouts(std::vector<Layout> layouts);
    /// A new layout with a free id and name; not added yet.
    [[nodiscard]] Layout makeLayout() const;
    [[nodiscard]] const Layout* findLayoutByName(std::string_view name) const noexcept;
    /// The space where objects are added, picked and searched. Not a change of the drawing.
    [[nodiscard]] SpaceId currentSpace() const noexcept;
    /// Ignores a layout that does not exist.
    void setCurrentSpace(SpaceId space) noexcept;

    /// The entity's own linetype or its layer's; never null.
    [[nodiscard]] const Linetype& resolveEntityLinetype(const Entity& entity, std::span<const LayerLook> looks = {}) const noexcept;
    /// In hundredths of a millimetre, with "ByLayer" and "Default" resolved.
    [[nodiscard]] int resolveEntityLineweight(const Entity& entity, std::span<const LayerLook> looks = {}) const noexcept;

    // Entity management
    //
    // Entities are kept sorted by id, that is in the order of creation. For the
    // order of drawing see DrawOrder.hpp.

    [[nodiscard]] std::size_t entityCount() const noexcept;
    [[nodiscard]] const std::vector<Entity>& entities() const noexcept;
    /// O(log n). The pointer is invalidated by any entity mutation.
    [[nodiscard]] const Entity* findEntity(EntityId id) const noexcept;

    /// Entities of the current space, or of `space`, whose search bounds (see searchBounds) intersect `area`, in
    /// order of ids. Those hidden by the scale are left out; layer visibility is not filtered. Pointers are invalidated
    /// by any entity mutation.
    [[nodiscard]] std::vector<const Entity*> queryEntities(
        const geometry::BoundingBox& area, std::optional<SpaceId> space = std::nullopt
    ) const;

    /// Into the current space; an annotative object takes the size for its scale.
    EntityId addEntity(
        EntityGeometry geometry,
        std::optional<LayerId> layerId = std::nullopt,
        std::optional<ColorRgb> color = std::nullopt,
        std::optional<LinetypeId> linetype = std::nullopt,
        std::optional<Lineweight> lineweight = std::nullopt,
        double linetypeScale = 1.0
    );

    /// Re-inserts an entity (undo/redo) at its id position. Ignored when the
    /// id is already present.
    void restoreEntity(const Entity& entity);
    /// Batch version of restoreEntity: one O(n + k log k) merge.
    void restoreEntities(std::span<const Entity> restored);
    bool updateEntity(const Entity& updated);
    std::optional<Entity> removeEntity(EntityId id);
    /// Removes all listed entities in one pass; unknown ids are skipped.
    /// Returns the removed entities in order of ids.
    std::vector<Entity> removeEntities(std::span<const EntityId> ids);
    /// With their constraints.
    void clearEntities() noexcept;
    /// Objects that are gone are passed over. See placesAfterMove().
    void setDrawPlaces(std::span<const DrawPlace> places);
    /// What the object follows; not a change of its geometry.
    void setLinks(EntityId id, std::shared_ptr<const Links> links);

    /// Between the two, notes which objects are added, changed and removed.
    void watchChanges();
    [[nodiscard]] EntityChanges takeChanges();

    /// Of what is shown in the current space, or in `space`.
    [[nodiscard]] geometry::BoundingBox computeExtents(std::optional<SpaceId> space = std::nullopt) const noexcept;

    /// Changes whenever entities or layers change (cache key for rendering).
    [[nodiscard]] std::uint64_t revision() const noexcept {
        return revision_;
    }
    /// What the objects added, changed and removed since that revision covered before and cover now.
    /// Null when something else changed too, objects of another space included, or when it was too long ago to tell.
    [[nodiscard]] std::optional<geometry::BoundingBox> changedArea(std::uint64_t since, SpaceId space) const noexcept;

private:
    struct AreaChange {
        std::uint64_t revision{0};
        geometry::BoundingBox area{};
        std::optional<SpaceId> space{}; ///< null: nothing looks otherwise
        bool severalSpaces{false};
    };

    [[nodiscard]] std::vector<Entity>::iterator lowerBound(EntityId id) noexcept;
    [[nodiscard]] std::vector<Entity>::const_iterator lowerBound(EntityId id) const noexcept;
    void indexEntity(const Entity& entity);
    void note(EntityId id, bool existed);
    /// Every change of objects alone says where it was.
    void noteArea(const geometry::BoundingBox& area, std::optional<SpaceId> space);
    void noteAreaOf(const Entity& entity) { noteArea(spatialIndex_.boundsOf(entity.id.value), entity.space); }
    /// Give texts, dimensions and inserts what the tables have under their names;
    /// what is missing there is added.
    void matchStyles(EntityGeometry& geometry);
    [[nodiscard]] BlockPtr matched(const BlockDefinition& block);
    void restyleInserts();
    void matchTableStyle(geometry::TableStyle& style);
    /// Calls visit(geometry) for every object, those in blocks included.
    template <typename Visit>
    void changeEveryGeometry(Visit visit);
    template <typename Test>
    [[nodiscard]] bool anyGeometry(Test test) const;
    void matchTextStyle(geometry::TextStyle& style);
    void matchDimensionStyle(geometry::DimensionStyle& style);
    void matchLeaderStyle(geometry::LeaderStyle& style);
    void matchMultilineStyle(MultilineStyle& style);

    std::string name_{"Rysunek1"};
    std::vector<Layer> layers_{};
    LayerId activeLayerId_{1};
    std::vector<LayerState> layerStates_{};
    std::vector<DataSet> dataSets_{};
    ColorRgb activeColor_{ColorRgb::fromByLayer()};
    std::vector<Linetype> linetypes_{};
    LineSettings lineSettings_{};
    DrawingUnits units_{};
    PointStyle pointStyle_{};
    ImageSettings imageSettings_{};
    std::vector<double> scales_{standardScales().begin(), standardScales().end()};
    AnnotationSettings annotation_{};
    std::optional<BlockBehavior> blockBehavior_{};
    BlockBehavior drawingTies_{};
    std::uint32_t shownLook_{0};
    bool othersShown_{false};
    std::set<EntityId> hidden_{};
    std::uint64_t hidingRevision_{0};
    ProjectSettings project_{};
    CoordinateSystem coordinateSystem_{};
    MapContents mapContents_{};
    std::vector<Note> notes_{};
    UcsState ucs_{};
    geometry::Angle viewRotation_{};
    std::vector<NamedView> namedViews_{};
    std::vector<ScreenPart> screenParts_{};
    std::vector<NamedScreenParts> namedScreenParts_{};
    TextStyles textStyles_{};
    TableStyles tableStyles_{};
    DimensionStyles dimensionStyles_{};
    LeaderStyles leaderStyles_{};
    MultilineStyles multilineStyles_{};
    std::vector<BlockPtr> blocks_{};
    std::vector<Layout> layouts_{};
    SpaceId currentSpace_{};
    std::vector<Entity> entities_{};
    index::SpatialIndex spatialIndex_{};
    std::uint64_t nextEntityId_{1};
    std::uint64_t revision_{0};
    std::vector<AreaChange> changedAreas_{}; ///< the latest ones, by revision
    std::uint64_t nextLayerId_{6};
    std::optional<std::map<EntityId, bool>> watched_{}; ///< and whether each was there before
};

} // namespace pongocad::core::model
