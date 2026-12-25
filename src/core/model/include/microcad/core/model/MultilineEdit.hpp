#pragma once

#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/EditGeometry.hpp>
#include <microcad/core/model/Multiline.hpp>

#include <expected>
#include <optional>
#include <span>
#include <vector>

namespace microcad::core::model {

/// How two multilines meet (MLEDIT).
enum class MultilineJoint { ClosedCross, OpenCross, MergedCross, ClosedTee, OpenTee, MergedTee, Corner };

[[nodiscard]] constexpr bool isCross(MultilineJoint joint) noexcept {
    return joint == MultilineJoint::ClosedCross || joint == MultilineJoint::OpenCross || joint == MultilineJoint::MergedCross;
}

struct JoinedMultilines {
    Multiline first;
    Multiline second;
};

/// Both are pointed at. In a tee the first one ends at the second and the part
/// pointed at stays; in a corner that goes for both of them. Nothing when they
/// do not meet there, or when a closed one would have to end.
[[nodiscard]] std::optional<JoinedMultilines> joined(
    const Multiline& first, const geometry::Vec2& firstAt, const Multiline& second, const geometry::Vec2& secondAt, MultilineJoint joint
);

/// CHAMFER: the parts pointed at meet in a slanted segment, which belongs to
/// the first one. The distances are measured from the corner along the middles
/// of the elements; without one of them it is the plain corner.
[[nodiscard]] std::expected<JoinedMultilines, EditError> chamfered(
    const Multiline& first, const geometry::Vec2& firstAt, const Multiline& second, const geometry::Vec2& secondAt,
    double firstDistance, double secondDistance
);

/// Without the part between the points: of the element nearest to `a`, or of
/// all of them.
[[nodiscard]] Multiline cutBetween(const Multiline& line, const geometry::Vec2& a, const geometry::Vec2& b, bool everyElement);
/// The cuts between the points drawn again.
[[nodiscard]] Multiline weldedBetween(const Multiline& line, const geometry::Vec2& a, const geometry::Vec2& b);

/// Nothing when there is a vertex already.
[[nodiscard]] std::optional<Multiline> withVertexAt(const Multiline& line, const geometry::Vec2& point);
/// Without the vertex nearest to the point; nothing when too few would stay.
[[nodiscard]] std::optional<Multiline> withoutVertexAt(const Multiline& line, const geometry::Vec2& point);

/// TRIM: see trimGeometry(). Every element ends at the edge, also at a slanted
/// one. What stays ends at the near side of another multiline, not inside it.
[[nodiscard]] std::expected<std::vector<Multiline>, EditError> trimmed(
    const Multiline& line, std::span<const EntityGeometry> cutters, const geometry::Vec2& pick
);
/// EXTEND: see extendGeometry().
[[nodiscard]] std::expected<Multiline, EditError> extended(
    const Multiline& line, std::span<const EntityGeometry> boundaries, const geometry::Vec2& pick
);
/// Along the middle of its elements, from end to end.
[[nodiscard]] double middleLength(const Multiline& line);
/// LENGTHEN: see withLength() and withEndAt(). The end keeps its shape and cap.
[[nodiscard]] std::expected<Multiline, EditError> withMiddleLength(const Multiline& line, double length, const geometry::Vec2& pick);
[[nodiscard]] std::expected<Multiline, EditError> withMiddleEndAt(
    const Multiline& line, const geometry::Vec2& point, const geometry::Vec2& pick
);
/// BREAK: see breakGeometry(). The new ends go straight across, without caps.
[[nodiscard]] std::expected<std::vector<Multiline>, EditError> broken(
    const Multiline& line, const geometry::Vec2& first, const geometry::Vec2& second
);
/// OFFSET: all of it moved to the side of the point. Its gaps stay beside the
/// old ones, unless segments vanish.
[[nodiscard]] std::vector<Multiline> offsetMultiline(const Multiline& line, double distance, const geometry::Vec2& sidePoint);

} // namespace microcad::core::model
