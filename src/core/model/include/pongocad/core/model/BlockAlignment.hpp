#pragma once

// Inserts that turn to the object they are put on (BlockAlignment).

#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Insert.hpp>
#include <pongocad/core/model/Measure.hpp>

#include <optional>

namespace pongocad::core::model {

/// `insert` with its alignment on `line`: on the side where `cursor` is, or
/// turned as little as possible when that tells nothing. nullopt when its
/// block has none or it is off in the look it shows.
[[nodiscard]] std::optional<Insert> alignedTo(const Insert& insert, const CurvePoint& line, const geometry::Vec2& cursor);

/// The same with the nearest curve of the current space that is seen within
/// `reach` of the cursor; nullopt when there is none. Leaves `itself` out.
[[nodiscard]] std::optional<Insert> alignedInDrawing(
    const Document& document, const Insert& insert, const geometry::Vec2& cursor, double reach, std::optional<EntityId> itself = std::nullopt
);

} // namespace pongocad::core::model
