#pragma once

#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Multiline.hpp>

#include <optional>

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

/// Without the part between the points: of the element nearest to `a`, or of
/// all of them.
[[nodiscard]] Multiline cutBetween(const Multiline& line, const geometry::Vec2& a, const geometry::Vec2& b, bool everyElement);
/// The cuts between the points drawn again.
[[nodiscard]] Multiline weldedBetween(const Multiline& line, const geometry::Vec2& a, const geometry::Vec2& b);

/// Nothing when there is a vertex already.
[[nodiscard]] std::optional<Multiline> withVertexAt(const Multiline& line, const geometry::Vec2& point);
/// Without the vertex nearest to the point; nothing when too few would stay.
[[nodiscard]] std::optional<Multiline> withoutVertexAt(const Multiline& line, const geometry::Vec2& point);

} // namespace microcad::core::model
