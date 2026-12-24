#pragma once

// Hyperlinks of objects: extended data of the application PE_URL.

#include <microcad/core/model/Hyperlink.hpp>

#include <libdxfrw.h>

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace microcad::io::dxf {

inline constexpr std::string_view kHyperlinkApplication = "PE_URL";

/// nullptr when the object opens nothing.
[[nodiscard]] std::shared_ptr<const core::model::Hyperlink> hyperlinkOf(const DRW_Entity& e);

/// Goes among the groups of an object until withHyperlinks().
[[nodiscard]] std::string hyperlinkMark(std::size_t index);
/// Puts the links where the format has them, in place of the marks.
[[nodiscard]] std::string withHyperlinks(
    std::string dxf, const std::vector<std::shared_ptr<const core::model::Hyperlink>>& links
);

} // namespace microcad::io::dxf
