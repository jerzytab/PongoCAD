#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/index/SpatialIndex.hpp>
#include <pongocad/core/model/BlockParameters.hpp>
#include <pongocad/core/model/Entity.hpp>
#include <pongocad/core/model/Insert.hpp>
#include <pongocad/core/model/Units.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pongocad::core::model {

/// How the Library puts the block into a drawing.
enum class SignKind {
    Symbol,   ///< as an insert
    Line,     ///< its polylines, drawn along X, follow a drawn line
    Area,     ///< its first polyline, closed, shows how to draw an outline; the hatches fill it
    AreaAlong, ///< the same, with the hatches turned like the first side
    Slope,    ///< its first two polylines show a top and a foot, its first line the strokes between
    Opening,  ///< its first polyline is stretched between two posts, the rest keeps its size
    AreaCorners ///< an outline like Area; what is at its first corner stands in every corner
};

/// What is said about a block besides its contents.
struct BlockTraits {
    std::string description;
    int insertUnit{0};        ///< index into insertUnits(); 0: placed without converting
    bool uniformScale{false}; ///< inserts keep X and Y scales of one size
    bool explodable{true};    ///< EXPLODE may take inserts apart
    SignKind sign{SignKind::Symbol};
    std::string file{};       ///< of a reference: the drawing its contents come from; see References.hpp
    bool fileMissing{false};  ///< the contents say so instead
    bool annotative{false};   ///< new inserts keep their size on paper
    BlockBehavior behavior{}; ///< of a dynamic block

    [[nodiscard]] bool operator==(const BlockTraits&) const noexcept = default;
};

/// A named group of objects, drawn wherever an Insert places it. Objects on
/// layer "0" take the layer of the insert, objects coloured "ByBlock" its
/// colour. Made by makeBlock() and withValues() only.
struct BlockDefinition {
    std::string name;
    geometry::Vec2 base{};
    std::vector<Entity> entities; ///< ids 1, 2... in draw order
    std::size_t partCount{0};     ///< objects drawn, with those of nested blocks
    std::size_t depth{1};         ///< 1 without nested blocks
    bool endless{false};          ///< has construction lines, nested ones too
    BlockTraits traits{};
    /// Of many contents only: their search bounds by place in `entities`, and
    /// the box of what they draw.
    std::shared_ptr<const index::SpatialIndex> index{};
    geometry::BoundingBox box{};
    /// Of a block made by withValues() only: the one in the table, and the
    /// values of the parameters by their places.
    std::shared_ptr<const BlockDefinition> original{};
    std::vector<BlockValue> values{};
    /// Where the start and the end of each parameter with a measure are in it.
    std::vector<std::pair<geometry::Vec2, geometry::Vec2>> measured{};
    std::size_t look{0}; ///< the number of the look it shows; other objects are left out

    /// Whether inserts of this very block leave the object out. Only the one in
    /// the table still has the objects of the other looks.
    [[nodiscard]] bool hides(const Entity& entity) const noexcept {
        return !traits.behavior.looks.empty() && (entity.hiddenIn & traits.behavior.looks.all.front().bit) != 0;
    }

    /// Files may nest blocks so that a few lines draw billions of objects.
    [[nodiscard]] bool isTooLarge() const noexcept { return partCount > 1'000'000 || depth > 64; }
};

using BlockPtr = std::shared_ptr<const BlockDefinition>;

/// Names DXF can hold. "*" starts those programs make up.
[[nodiscard]] bool isValidBlockName(std::string_view name) noexcept;

[[nodiscard]] BlockPtr makeBlock(
    std::string name, const geometry::Vec2& base, std::vector<Entity> entities, BlockTraits traits = {}
);

/// By what INSERT multiplies the scale of a block with a unit of its own.
[[nodiscard]] double insertScale(const BlockDefinition& block, const DrawingUnits& drawing) noexcept;

/// Whether `block` has the named one inside, at any depth.
[[nodiscard]] bool usesBlock(const BlockDefinition& block, std::string_view name) noexcept;

/// Tags are single words. Case does not tell them apart.
[[nodiscard]] bool isValidAttributeTag(std::string_view tag) noexcept;

/// The attributes defined in the block itself, in draw order; those its look shows.
[[nodiscard]] std::vector<const geometry::Text*> attributesOf(const BlockDefinition& block);

/// What `insert` shows in place of `definition`, one of attributesOf().
[[nodiscard]] const std::string& attributeValue(const Insert& insert, const geometry::Text& definition) noexcept;
void setAttributeValue(Insert& insert, std::string_view tag, std::string value);

/// Everything an insert draws, in drawing coordinates and with the layer and
/// colour taken from the insert where the contents ask for it. No inserts are
/// left; each part has the id of the insert. Empty for other objects.
[[nodiscard]] std::vector<Entity> partsOf(const Entity& insert);

/// Those of partsOf() that may touch `area`. Fast for large blocks; for small
/// ones it is partsOf(). Parts wholly outside a clip are left out of both, those
/// it cuts are given whole.
[[nodiscard]] std::vector<Entity> partsNear(const Entity& insert, const geometry::BoundingBox& area);

/// The same parts with the clips that cut them.
struct ClippedParts {
    struct Clip {
        std::vector<geometry::Vec2> outline;
        std::size_t outer{0}; ///< the clip around this one, like in `clipOf`
    };
    std::vector<Entity> entities;
    std::vector<std::size_t> clipOf; ///< by entity: 1 for the first of `clips`; 0: not clipped
    std::vector<Clip> clips;

    /// Whether clip number `clip` leaves the point to be seen.
    [[nodiscard]] bool shows(std::size_t clip, const geometry::Vec2& point) const noexcept;
};
[[nodiscard]] ClippedParts clippedPartsNear(const Entity& insert, const geometry::BoundingBox& area);

/// What of blocks could not be told apart when seen from afar. Found once for all inserts of a block, as there may be thousands of them.
class CoarseBlocks {
public:
    enum class Detail : std::uint8_t {
        Whole,
        LeftOut,
        Speck ///< stands for others too, and alone could be too small to be seen
    };
    struct Look {
        std::vector<Detail> parts; ///< by place in `entities`
        double speck{0.0};         ///< how large to show one, in units of the block
    };
    /// Of the parts smaller than `pixel`, in units of the block, one is enough in each square of this size, for each
    /// layer and colour. nullptr: all are needed.
    [[nodiscard]] const Look* lookOf(const BlockPtr& block, double pixel);

private:
    std::map<std::pair<BlockPtr, int>, Look> known_{};
};
/// Without what is left out when `pixel` units of the drawing are one on the screen; 0: with everything.
[[nodiscard]] ClippedParts clippedPartsNear(const Entity& insert, const geometry::BoundingBox& area, double pixel, CoarseBlocks& coarse);

/// The texts of attributesOf() where `insert` puts them, with their values as
/// contents; hidden and empty ones too. For files.
[[nodiscard]] std::vector<Entity> attributeTextsOf(const Entity& insert);

/// EXPLODE: what an object falls into, or nothing. An insert gives the objects
/// of its block with their own layers and colours, nested blocks whole.
[[nodiscard]] std::vector<Entity> explodeEntity(const Entity& entity);

/// The lines and arcs of a multiline, each with the looks of its element; with
/// `withFill` solid hatches come before them.
[[nodiscard]] std::vector<Entity> multilinePieces(const Entity& entity, bool withFill);

} // namespace pongocad::core::model
