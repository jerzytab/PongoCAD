#pragma once

// MLINE entities and MLINESTYLE objects, which libdxfrw neither reads nor writes.

#include <microcad/core/model/Document.hpp>
#include <microcad/core/model/Multiline.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace microcad::io::dxf {

struct RawMultilineStyle {
    core::model::MultilineStyle style{}; ///< without the linetypes
    std::vector<std::string> linetypes{}; ///< names, one for every element
};

struct RawMultilines {
    std::vector<RawMultilineStyle> styles{};
    std::vector<core::model::Multiline> lines{};
    std::string current{}; ///< name of the style for new ones
};

/// The file with a TEXT in place of every multiline it understands, whose
/// number in `found` multilineIndex() tells. `decoded` turns names into UTF-8.
[[nodiscard]] std::string multilinesAsTexts(
    const std::string& dxf, RawMultilines& found, const std::function<std::string(std::string_view)>& decoded
);

[[nodiscard]] std::optional<std::size_t> multilineIndex(std::string_view text);

/// The TEXT that stands for a multiline until withMultilines().
[[nodiscard]] std::string multilineMark(std::size_t index);

/// How many handles withMultilines() needs: none without multilines.
[[nodiscard]] std::size_t multilineHandles(const core::model::Document& document, std::size_t lines);

/// Puts an MLINE in place of every mark and adds the styles.
[[nodiscard]] std::string withMultilines(
    std::string dxf, const core::model::Document& document, const std::vector<const core::model::Multiline*>& lines,
    std::uint64_t firstHandle
);

} // namespace microcad::io::dxf
