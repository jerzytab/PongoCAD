#pragma once

#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/BlockConstraints.hpp>
#include <microcad/core/model/Insert.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace microcad::core::model {

/// What each insert of a dynamic block can have of its own.
enum class BlockParameterKind {
    Length, ///< the distance from the start to the end
    Turn,   ///< an angle around the start; the end shows where its grip is
    Flip,   ///< whether things are mirrored; the axis goes from the start to the end
    Place   ///< how far something is from where it was drawn; its grip is at the start
};

enum class BlockActionKind {
    Stretch, ///< the points in the frame move, as if by STRETCH; with a partner that turns, their objects turn too
    Move,    ///< objects wholly in the frame move, turn or are mirrored
    Array,   ///< objects wholly in the frame are repeated along a length
    Scale    ///< objects wholly in the frame grow as much as a length does, which then does not stretch them
};

/// What a parameter does to the contents of the block.
struct BlockAction {
    geometry::BoundingBox frame{};
    double factor{1.0};  ///< share of the change; 0.5 keeps something in the middle
    bool atStart{false}; ///< follows the start of a length, which moves when it grows both ways
    BlockActionKind kind{BlockActionKind::Stretch};
    double spacing{0.0}; ///< of an array
    std::uint32_t offIn{0}; ///< bits of the looks in which it does nothing
    std::optional<geometry::Vec2> base{}; ///< what a scale leaves in place; none: the start of the length
    double angle{0.0}; ///< in radians, between the change and the way things move; the leaf of a door goes across its width
    std::vector<geometry::BoundingBox> spared{}; ///< boxes of objects it leaves alone though they are in the frame

    /// The frame that has all there is, also what is added later.
    [[nodiscard]] static geometry::BoundingBox everything() noexcept;
    [[nodiscard]] bool takesEverything() const noexcept;
    /// Whether an object with that box is left alone.
    [[nodiscard]] bool spares(const geometry::BoundingBox& box) const noexcept;

    [[nodiscard]] bool operator==(const BlockAction& other) const noexcept {
        const auto same = [](const geometry::Vec2& a, const geometry::Vec2& b) { return a.x == b.x && a.y == b.y; };
        const auto sameBox = [&](const geometry::BoundingBox& a, const geometry::BoundingBox& b) { return same(a.min, b.min) && same(a.max, b.max); };
        return sameBox(frame, other.frame) && std::ranges::equal(spared, other.spared, sameBox) && factor == other.factor
            && atStart == other.atStart && kind == other.kind && spacing == other.spacing && offIn == other.offIn
            && angle == other.angle && base.has_value() == other.base.has_value() && (!base || same(*base, *other.base));
    }
};

/// The value of a parameter: a length, an angle in radians counted from the
/// drawing (one with a measure: the angle between its lines), 1 for mirrored,
/// or both coordinates of a displacement.
struct BlockValue {
    double x{0.0};
    double y{0.0};

    [[nodiscard]] bool operator==(const BlockValue&) const noexcept = default;
};

struct BlockParameter {
    std::string name;
    geometry::Vec2 start{}; ///< in the coordinates of the block, as is the end
    geometry::Vec2 end{};
    // Of lengths and turns:
    double least{0.0}; ///< a turn has limits when they differ, a length when they are not 0
    double most{0.0};
    double step{0.0};  ///< 0: any; counted from what is drawn
    std::vector<double> sizes{}; ///< the only ones allowed besides what is drawn; empty: any
    bool bothWays{false}; ///< a length that grows from its middle
    std::vector<BlockAction> actions{};
    BlockParameterKind kind{BlockParameterKind::Length};
    std::uint32_t offIn{0}; ///< bits of the looks in which it cannot be changed and does nothing
    bool joined{false};     ///< shares its grip with the next one; see BlockBehavior::partnerOf()
    /// What the length or the turn measures: the objects fit themselves to the
    /// value. The start and the end are where measureAll() put them.
    std::optional<BlockMeasure> measure{};
    /// Of a measured one: counts its value from the others, which then cannot
    /// be set; see BlockFormulas.hpp. Limits do not matter. Empty: none.
    std::string formula{};

    /// The length as drawn.
    [[nodiscard]] double drawn() const noexcept { return start.distanceTo(end); }
    [[nodiscard]] BlockValue drawnValue() const noexcept;
    /// The allowed length or angle nearest to `wanted`.
    [[nodiscard]] double allowed(double wanted) const noexcept;
    [[nodiscard]] BlockValue allowed(const BlockValue& wanted) const noexcept;
    /// Where the ends of a length are at the length `length`.
    [[nodiscard]] geometry::Vec2 startAt(double length) const noexcept;
    [[nodiscard]] geometry::Vec2 endAt(double length) const noexcept;
    /// Tells by the frames which actions follow the start.
    void settle() noexcept;

    [[nodiscard]] bool operator==(const BlockParameter& other) const noexcept {
        return name == other.name && start.x == other.start.x && start.y == other.start.y && end.x == other.end.x
            && end.y == other.end.y && least == other.least && most == other.most && step == other.step && sizes == other.sizes
            && bothWays == other.bothWays && actions == other.actions && kind == other.kind && offIn == other.offIn
            && joined == other.joined && measure == other.measure && formula == other.formula;
    }
};

/// A table to choose a row from: each sets several values at once ("lookup"),
/// and can tell more about itself, e.g. the number of a part.
struct BlockChoice {
    struct Row {
        std::string name;
        std::vector<double> values; ///< as many as there are parameters; like BlockValue::x
        std::vector<std::string> texts{}; ///< as many as the choice has
        std::uint32_t look{0}; ///< the bit of the look it shows; 0: leaves the look as it is

        [[nodiscard]] bool operator==(const Row&) const noexcept = default;
    };
    std::string name;
    geometry::Vec2 position{};           ///< of its grip
    std::vector<std::string> parameters{}; ///< names of lengths, turns and flips
    std::vector<Row> rows{};
    std::uint32_t offIn{0}; ///< bits of the looks without this list
    std::vector<std::string> texts{}; ///< names of the descriptions; they change nothing in the block

    /// Whether some row sets the look.
    [[nodiscard]] bool setsLook() const noexcept;

    [[nodiscard]] bool operator==(const BlockChoice& other) const noexcept {
        return name == other.name && position.x == other.position.x && position.y == other.position.y
            && parameters == other.parameters && rows == other.rows && offIn == other.offIn && texts == other.texts;
    }
};

/// Several looks in one block, of which an insert shows one ("visibility
/// states"). The objects say themselves which looks leave them out.
struct BlockLooks {
    struct Look {
        std::string name;
        std::uint32_t bit{1}; ///< one of Entity::hiddenIn, kept when the order changes

        [[nodiscard]] bool operator==(const Look&) const noexcept = default;
    };
    static constexpr std::size_t kMost = 32;

    std::string name;          ///< of the list
    geometry::Vec2 position{}; ///< of its grip
    std::vector<Look> all{};   ///< the first one is that of new inserts; empty: the block has just one look

    [[nodiscard]] bool empty() const noexcept { return all.empty(); }
    /// Those of all the looks.
    [[nodiscard]] std::uint32_t bits() const noexcept;
    /// One that no look has; 0 when there are as many as there can be.
    [[nodiscard]] std::uint32_t freeBit() const noexcept;

    [[nodiscard]] bool operator==(const BlockLooks& other) const noexcept {
        return name == other.name && position.x == other.position.x && position.y == other.position.y && all == other.all;
    }
};

/// The line of the block that is laid along the object the insert is put on.
struct BlockAlignment {
    geometry::Vec2 point{};             ///< of its grip, which gets onto the object
    geometry::Vec2 direction{1.0, 0.0}; ///< of length 1
    std::uint32_t offIn{0};             ///< bits of the looks that do not turn

    [[nodiscard]] bool operator==(const BlockAlignment& other) const noexcept {
        return point.x == other.point.x && point.y == other.point.y && direction.x == other.direction.x
            && direction.y == other.direction.y && offIn == other.offIn;
    }
};

/// A number that formulas of the block use by its name.
struct BlockVariable {
    std::string name;
    std::string formula; ///< may be just a number

    [[nodiscard]] bool operator==(const BlockVariable&) const noexcept = default;
};

/// What makes a block dynamic.
struct BlockBehavior {
    std::vector<BlockParameter> parameters{};
    std::vector<BlockChoice> choices{};
    BlockLooks looks{};
    std::optional<BlockAlignment> alignment{};
    std::vector<BlockConstraint> constraints{};
    std::vector<BlockVariable> variables{};

    [[nodiscard]] bool empty() const noexcept {
        return parameters.empty() && choices.empty() && looks.empty() && !alignment && constraints.empty() && variables.empty();
    }
    /// Whether objects are tied together by constraints or measures.
    [[nodiscard]] bool ties() const noexcept;
    /// Whether some value is counted from others.
    [[nodiscard]] bool hasFormulas() const noexcept;
    /// Whether the name is taken by a parameter, a variable, a list, one of its descriptions or the looks.
    [[nodiscard]] bool has(std::string_view name) const noexcept;
    /// The parameter that is changed by the same grip as the length number `at`:
    /// a length across it, for a width and a height, or a turn around its
    /// start, for a distance and an angle. nullopt when it has a grip of its own.
    [[nodiscard]] std::optional<std::size_t> partnerOf(std::size_t at) const noexcept;
    /// The same when it is a turn, which takes the length along.
    [[nodiscard]] std::optional<std::size_t> turnOf(std::size_t at) const noexcept;
    /// Where the end that is pulled was drawn: of a pair the grip of both.
    [[nodiscard]] geometry::Vec2 gripOf(std::size_t at) const noexcept;
    /// Drops from the lists what names nothing they can set, and lists left empty.
    void tidy();
    /// The same with only the actions that work in the look with that bit; 0: all of them.
    [[nodiscard]] BlockBehavior workingIn(std::uint32_t look) const;
    /// Takes over the looks of the objects and of what is turned off: keeps
    /// the bits `kept` and gives the `added` ones to what has the bit `like`.
    void changeLooks(std::uint32_t kept, std::uint32_t added, std::uint32_t like) noexcept;

    [[nodiscard]] bool operator==(const BlockBehavior&) const noexcept = default;
};

/// The block as it is in the table: an insert with values of its own shows
/// another one, of the same name, made by withValues().
[[nodiscard]] std::shared_ptr<const BlockDefinition> definitionOf(const std::shared_ptr<const BlockDefinition>& block);

/// The value that `block` is drawn with, of the parameter number `at`.
[[nodiscard]] BlockValue parameterValue(const BlockDefinition& block, std::size_t at) noexcept;
/// The same of a length.
[[nodiscard]] double lengthOf(const BlockDefinition& block, std::size_t at) noexcept;
/// All of them.
[[nodiscard]] std::vector<BlockValue> parameterValues(const BlockDefinition& block);

/// The bit of the look `block` is drawn in; 0 when it has just one.
[[nodiscard]] std::uint32_t lookBit(const BlockDefinition& block) noexcept;

/// `block` in the look number `look`, with the same values.
[[nodiscard]] std::shared_ptr<const BlockDefinition> withLook(const std::shared_ptr<const BlockDefinition>& block, std::size_t look);

/// `block` drawn with other values, by the places of the parameters; missing
/// ones stay as drawn, and formulas count theirs. The definition itself when nothing differs.
[[nodiscard]] std::shared_ptr<const BlockDefinition> withValues(
    const std::shared_ptr<const BlockDefinition>& block, std::vector<BlockValue> values
);
/// For blocks that have lengths only; 0 leaves one as drawn.
[[nodiscard]] std::shared_ptr<const BlockDefinition> withLengths(
    const std::shared_ptr<const BlockDefinition>& block, const std::vector<double>& lengths
);

/// `block`, new in the table, with the values and the look of the same names that `before` had.
[[nodiscard]] std::shared_ptr<const BlockDefinition> withValuesOf(
    const std::shared_ptr<const BlockDefinition>& block, const BlockDefinition& before
);

/// The row of a list that `block` is drawn with; nullopt for values that are not in it.
[[nodiscard]] std::optional<std::size_t> chosenRow(const BlockDefinition& block, const BlockChoice& choice) noexcept;
[[nodiscard]] std::shared_ptr<const BlockDefinition> withRow(
    const std::shared_ptr<const BlockDefinition>& block, const BlockChoice& choice, std::size_t row
);

/// Where the points of a parameter are in a block drawn with its values, taken
/// along by the other parameters that work. For files.
struct ShownParameter {
    geometry::Vec2 start{};
    geometry::Vec2 end{}; ///< of a displacement: where it is now, like the start; of a pair: its grip, for both
    bool flipped{false};
};
[[nodiscard]] std::vector<ShownParameter> shownParameters(const BlockBehavior& behavior, const std::vector<BlockValue>& values);
/// The values that put the points there; nullopt when none do.
[[nodiscard]] std::optional<std::vector<BlockValue>> valuesShownAs(
    const BlockBehavior& behavior, const std::vector<ShownParameter>& shown
);

/// The points an insert can be changed by, in the drawing.
struct BlockGrip {
    enum class Kind { Length, Turn, Flip, Place, Choice, Look, Align, Pair }; ///< a pair pulls a length and its partner
    Kind kind{Kind::Length};
    std::size_t at{0};    ///< the number of the parameter or the list
    bool atStart{false};
    geometry::Vec2 position{};
    geometry::Vec2 direction{1.0, 0.0}; ///< in which it pulls; of length 1
};
[[nodiscard]] std::vector<BlockGrip> blockGrips(const Insert& insert);
/// With the grip of that number pulled to `to`, as near as the parameter
/// allows. A flip changes to the other side; lists and looks stay as they are.
/// The grip of the alignment takes the whole insert along; see alignedInDrawing().
[[nodiscard]] Insert withGripPulled(const Insert& insert, std::size_t grip, const geometry::Vec2& to);

} // namespace microcad::core::model
