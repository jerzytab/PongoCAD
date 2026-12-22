#pragma once

// Slopes, dikes and causeways on a map: strokes between a top and a foot.

#include <microcad/core/geometry/Slope.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Document.hpp>

#include <expected>
#include <optional>
#include <string>

namespace microcad::core::commands {

/// A line, a polyline or another curve as an edge; nullopt for the rest.
[[nodiscard]] std::optional<geometry::SlopeEdge> slopeEdgeOf(const model::EntityGeometry& geometry);

/// One of the two edges of a slope.
struct SlopeSide {
    model::EntityGeometry line;
    bool isDrawn{false}; ///< not in the drawing yet, so it is added with the strokes
};

/// Objects for PasteCommand that show a slope. The strokes are one insert of a
/// new block. `sign` tells how the lines look (model::SignKind::Slope); without
/// it they have the current properties of `drawing`. An edge that is already
/// drawn stays as it is. The error is a message for the user.
[[nodiscard]] std::expected<model::Document, std::string> slopeBetween(
    const SlopeSide& top, const SlopeSide& foot, const model::Document* sign, double scale, const model::Document& drawing
);

} // namespace microcad::core::commands
