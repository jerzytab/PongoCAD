#pragma once

#include <pongocad/core/model/Document.hpp>

#include <string_view>
#include <vector>

namespace pongocad::io::dxf {

/// Our leaders are LEADER objects, which have dimension styles in DXF. Leader
/// styles are written as such, with this before the name.
constexpr std::string_view kLeaderStyle = "MLEADER ";

/// The dimension styles, then the leader styles with the current one first. An
/// unused style that every drawing begins with is left out.
[[nodiscard]] inline std::vector<core::geometry::DimensionStyle> dimensionStylesInDxf(const core::model::Document& document) {
    auto out = document.dimensionStyles().styles;
    const auto add = [&](const core::geometry::LeaderStyle& style) {
        if (style == core::geometry::LeaderStyle{} && !document.isLeaderStyleUsed(style.name)) {
            return;
        }
        core::geometry::DimensionStyle written;
        written.name = std::string{kLeaderStyle} + style.name;
        written.arrowSize = style.arrowSize;
        written.textHeight = style.textHeight;
        written.textGap = style.textGap;
        written.scale = style.scale;
        written.textStyle = style.textStyle;
        written.annotative = style.annotative;
        out.push_back(written);
    };
    const auto& leaders = document.leaderStyles();
    add(leaders.styles[leaders.current]);
    for (std::size_t i = 0; i < leaders.styles.size(); ++i) {
        if (i != leaders.current) {
            add(leaders.styles[i]);
        }
    }
    return out;
}

} // namespace pongocad::io::dxf
