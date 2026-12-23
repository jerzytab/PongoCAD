#pragma once

#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Insert.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace microcad::core::model {

/// What moves when a length of a block changes: the points of its contents that
/// lie in the frame, as if by STRETCH.
struct BlockStretch {
    geometry::BoundingBox frame{};
    double factor{1.0};  ///< share of the change; 0.5 keeps something in the middle
    bool atStart{false}; ///< follows the start of the length, which moves when it grows both ways

    [[nodiscard]] bool operator==(const BlockStretch& other) const noexcept {
        const auto same = [](const geometry::Vec2& a, const geometry::Vec2& b) { return a.x == b.x && a.y == b.y; };
        return same(frame.min, other.frame.min) && same(frame.max, other.frame.max) && factor == other.factor && atStart == other.atStart;
    }
};

/// A length that each insert of a block can have of its own ("linear parameter"
/// of a dynamic block).
struct BlockLength {
    std::string name;
    geometry::Vec2 start{}; ///< in the coordinates of the block
    geometry::Vec2 end{};   ///< the length drawn in the block goes from here to there
    double least{0.0};      ///< 0: any
    double most{0.0};       ///< 0: any
    double step{0.0};       ///< 0: any; counted from the length drawn
    std::vector<double> sizes{}; ///< the only ones allowed besides the length drawn; empty: any
    bool bothWays{false};   ///< grows from its middle
    std::vector<BlockStretch> stretches{};

    [[nodiscard]] double drawn() const noexcept { return start.distanceTo(end); }
    /// The allowed length nearest to `wanted`.
    [[nodiscard]] double allowed(double wanted) const noexcept;
    /// Where the ends are at the length `length`.
    [[nodiscard]] geometry::Vec2 startAt(double length) const noexcept;
    [[nodiscard]] geometry::Vec2 endAt(double length) const noexcept;
    /// Tells by the frames which stretches follow the start.
    void settle() noexcept;

    [[nodiscard]] bool operator==(const BlockLength& other) const noexcept {
        return name == other.name && start.x == other.start.x && start.y == other.start.y && end.x == other.end.x
            && end.y == other.end.y && least == other.least && most == other.most && step == other.step && sizes == other.sizes
            && bothWays == other.bothWays && stretches == other.stretches;
    }
};

using BlockLengths = std::vector<BlockLength>;

/// The block as it is in the table: an insert with lengths of its own shows
/// another one, of the same name, made by withLengths().
[[nodiscard]] std::shared_ptr<const BlockDefinition> definitionOf(const std::shared_ptr<const BlockDefinition>& block);

/// The length number `at` that `block` is drawn with.
[[nodiscard]] double lengthOf(const BlockDefinition& block, std::size_t at) noexcept;

/// `block` drawn with other lengths, by their places in its traits; missing
/// ones stay as drawn. The definition itself when nothing differs.
[[nodiscard]] std::shared_ptr<const BlockDefinition> withLengths(
    const std::shared_ptr<const BlockDefinition>& block, std::vector<double> lengths
);

/// `block`, new in the table, with the lengths of the same names that `before` had.
[[nodiscard]] std::shared_ptr<const BlockDefinition> withLengthsOf(
    const std::shared_ptr<const BlockDefinition>& block, const BlockDefinition& before
);

/// The points an insert can be pulled by to change its lengths, in the drawing.
struct LengthGrip {
    std::size_t length{0};
    bool atStart{false};
    geometry::Vec2 position{};
    geometry::Vec2 direction{}; ///< in which the length grows; of length 1
};
[[nodiscard]] std::vector<LengthGrip> lengthGrips(const Insert& insert);
/// With the grip of that number pulled to `to`; as near as the length allows.
[[nodiscard]] Insert withLengthPulled(const Insert& insert, std::size_t grip, const geometry::Vec2& to);

} // namespace microcad::core::model
