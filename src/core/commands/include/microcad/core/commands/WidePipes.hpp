#pragma once

// Pipes on a map. A thin one is a line with its text in a gap, as signAlong()
// draws it. One at least as wide as its text is high is drawn by both edges,
// with the text between them.

#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/model/Document.hpp>

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace microcad::core::commands {

/// "1000" or, for a channel, "800/1200": its height and width.
struct PipeSize {
    double width{0.0}; ///< millimetres
    std::string text;  ///< empty for 0
};
/// nullopt for anything but whole numbers of at most five digits. 0 means no size.
[[nodiscard]] std::optional<PipeSize> parsePipeSize(std::string_view line);

/// The text of a pipe with the size after its first word: "w proj." gives
/// "w1000 proj.". A size already there is replaced.
[[nodiscard]] std::string withPipeSize(const std::string& text, const PipeSize& size);

/// How wide a pipe must be to be drawn by its edges, in units of the sign;
/// nullopt when the sign is not a single line with a text in it.
[[nodiscard]] std::optional<double> widePipeFrom(const model::Document& sign);

/// Empty when the pipe is too wide for the bends of `path`.
[[nodiscard]] std::vector<geometry::Polyline> pipeEdges(const geometry::Polyline& path, double width);

/// Objects for PasteCommand: the edges at both sides of `path` and the text of
/// the sign between them. `width` is in units of the drawing. The error is a
/// message for the user.
[[nodiscard]] std::expected<model::Document, std::string> widePipeAlong(
    const model::Document& sign, const geometry::Polyline& path, double width, double scale, const model::Document& drawing
);

} // namespace microcad::core::commands
