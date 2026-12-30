#pragma once

// PDFUNDERLAY entities and PDFDEFINITION objects, which libdxfrw neither reads nor writes.

#include <pongocad/core/model/RasterImage.hpp>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::io::dxf {

/// Extended data with what a PDFUNDERLAY has no place for.
inline constexpr std::string_view kPdfApplication = "PONGOCAD_PDF";

/// Until givePageSize() the sides and the clip of the picture are for a page of one inch by one inch.
struct RawPdfUnderlay {
    core::model::RasterImage image{};
    std::optional<core::geometry::Vec2> size{}; ///< of the page in inches, when PongoCAD wrote it
};

/// The file with a TEXT in place of every underlay it understands, whose
/// number in `found` pdfUnderlayIndex() tells. `decoded` turns names into UTF-8.
[[nodiscard]] std::string pdfUnderlaysAsTexts(
    const std::string& dxf, std::vector<RawPdfUnderlay>& found, const std::function<std::string(std::string_view)>& decoded
);

/// `size` is that of the page in its file, in inches.
void givePageSize(RawPdfUnderlay& underlay, std::optional<core::geometry::Vec2> size);

[[nodiscard]] std::optional<std::size_t> pdfUnderlayIndex(std::string_view text);

/// The TEXT that stands for an underlay until withPdfUnderlays().
[[nodiscard]] std::string pdfUnderlayMark(std::size_t index);

/// Puts a PDFUNDERLAY in place of every mark and adds the definitions of the pages.
[[nodiscard]] std::string withPdfUnderlays(
    std::string dxf, const std::vector<const core::model::RasterImage*>& underlays,
    const std::function<std::string(const std::string&)>& encoded
);

} // namespace pongocad::io::dxf
