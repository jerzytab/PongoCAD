#pragma once

#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Document.hpp>

#include <expected>
#include <string>

namespace microcad::core::commands {

/// The block of the single insert in `sign` if it shows how to draw a line or
/// an outline (see model::SignKind); nullptr otherwise.
[[nodiscard]] model::BlockPtr signBlock(const model::Document& sign);

/// Objects for PasteCommand that look like the sign, along `path`.
///
/// The polylines of a line sign follow the path, each as far to its left as it
/// is above the base point in the block. The first polyline of an area sign
/// becomes the outline itself and the other ones run inside it. In an outline hatches fill the whole of it, and
/// everything else is placed in the middle. What the block has on layer "0"
/// goes to the layer of the insert, or the current one of `drawing`. The
/// error is a message for the user.
[[nodiscard]] std::expected<model::Document, std::string> signAlong(
    const model::Document& sign, const geometry::Polyline& path, double scale, const model::Document& drawing
);

} // namespace microcad::core::commands
