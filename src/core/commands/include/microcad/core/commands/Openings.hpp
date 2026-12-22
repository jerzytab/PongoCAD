#pragma once

// Gates and wickets on a map: a sign between two posts, in a gap of a fence.

#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Document.hpp>

#include <expected>
#include <string>
#include <vector>

namespace microcad::core::commands {

struct Opening {
    geometry::Vec2 first; ///< the post on which a wicket hangs
    geometry::Vec2 second;
    geometry::Vec2 side; ///< any point on the side to which it opens
};

/// The opening as an insert of a new block called `name`. The first polyline of
/// `sign` (model::SignKind::Opening) is stretched between the posts. Everything
/// else is `scale` times as big as in the sign and stays at the post or in the
/// middle, whichever it is nearest to. The error is a message for the user.
[[nodiscard]] std::expected<model::Insert, std::string> openingInsert(
    const model::BlockDefinition& sign, const Opening& opening, double scale, std::string name
);

/// The insert as an object for PasteCommand, on the layer of the sign, named so
/// that `drawing` has no such block yet.
[[nodiscard]] std::expected<model::Document, std::string> openingAt(
    const model::Document& sign, const Opening& opening, double scale, const model::Document& drawing
);

/// What is left of a fence without the way from one post to the other; round a
/// closed one the shorter way goes. Empty when it cannot be cut there.
[[nodiscard]] std::vector<model::EntityGeometry> withGap(
    const model::EntityGeometry& fence, const geometry::Vec2& first, const geometry::Vec2& second
);

} // namespace microcad::core::commands
