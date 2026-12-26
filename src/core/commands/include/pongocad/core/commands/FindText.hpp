#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/model/Document.hpp>

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::core::commands {

struct TextQuery {
    std::string text{};
    bool matchCase{false};
    bool wholeWords{false};
    /// In the text, ? is any character, # a digit and * any characters. At
    /// either end of it * goes up to the edge of the word, elsewhere as far as
    /// it must; none of them crosses a line.
    bool wildcards{false};
    /// Only in these objects; nullopt: in all.
    std::optional<std::vector<model::EntityId>> within{};
};

enum class TextPlace {
    Text,
    TableCell,
    Dimension,
    Leader,
    Attribute,
    Block ///< a text in the contents of a block or of an attached drawing
};

/// Whether the whole text is as the pattern says, where * is any characters and
/// ? is one. Capitals do not matter.
[[nodiscard]] bool matchesPattern(std::string_view text, std::string_view pattern);

/// One place where the text was found.
struct TextMatch {
    model::EntityId entity{};
    model::SpaceId space{};
    TextPlace place{TextPlace::Text};
    std::size_t part{0};        ///< which cell or attribute; otherwise 0
    std::string content{};      ///< the whole text it is in
    std::size_t from{0};        ///< bytes [from, to) of the content
    std::size_t to{0};
    geometry::BoundingBox area{}; ///< of the text, or of the object that has it
    /// False for what is not typed there: fields, results of formulas and
    /// measured values. Also for locked layers and contents of blocks.
    bool replaceable{true};

    /// Whether both are in one text.
    [[nodiscard]] bool isSamePart(const TextMatch& other) const noexcept {
        return entity == other.entity && place == other.place && part == other.part;
    }
};

/// FIND: in all spaces, but for layers that are off or frozen. In order of the
/// objects; nothing for an empty text.
[[nodiscard]] std::vector<TextMatch> findTexts(const model::Document& document, const TextQuery& query);

/// Puts `with` in place of those of `matches` that can be replaced, which come
/// from findTexts() for the drawing as it is. nullptr when there are none.
[[nodiscard]] std::unique_ptr<Command> replaceTexts(
    const model::Document& document, std::span<const TextMatch> matches, std::string_view with
);

} // namespace pongocad::core::commands
