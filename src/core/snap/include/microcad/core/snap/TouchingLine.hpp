#pragma once

// Lines that begin tangent or perpendicular to a curve before it is known where
// ("deferred" snaps of AutoCAD): the place follows from the other end.

#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/snap/Tracking.hpp>

#include <optional>
#include <variant>

namespace microcad::core::snap {

/// One end of a line, somewhere on the curve. `curve.at` is where it was pointed at.
struct Touch {
    enum class Kind { Tangent, Perpendicular };
    Kind kind{Kind::Tangent};
    HeldCurve curve;
};

/// The curve under the cursor to touch; nothing can be tangent to a straight line.
[[nodiscard]] std::optional<Touch> touchAt(
    const model::Document& document, const geometry::Vec2& cursor, double aperture, Touch::Kind kind
);

/// The line from `from` to `to`; of several, the one that ends nearest to where
/// the curves were pointed at. Ends on an arc lie on its drawn part, those on a
/// straight line may lie beyond it. None e.g. for a tangent from inside a circle.
[[nodiscard]] std::optional<geometry::LineSegment> touchingLine(
    const Touch& from, const std::variant<geometry::Vec2, Touch>& to
);

} // namespace microcad::core::snap
