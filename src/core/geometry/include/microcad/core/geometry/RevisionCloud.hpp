#pragma once

#include <microcad/core/geometry/Primitives.hpp>

namespace microcad::core::geometry {

/// REVCLOUD: the outline as a chain of equal arcs, each about `arcLength`
/// from end to end (0: chosen by the size of the outline). An arc ends in
/// every corner of the outline. The arcs of a closed outline bulge outwards,
/// those of an open one to the right of its direction; `inward` turns them.
/// Empty for an outline without length.
[[nodiscard]] Polyline makeRevisionCloud(const Polyline& outline, double arcLength, bool inward = false);

} // namespace microcad::core::geometry
