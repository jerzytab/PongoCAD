#pragma once

// MULTILEADER, which libdxfrw does not know.

#include <pongocad/core/geometry/Vec2.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pongocad::io::dxf {

/// One arrow of a multileader.
struct MultileaderLine {
    std::vector<core::geometry::Vec2> points; ///< the arrow first, the start of the landing last
    core::geometry::Vec2 landing{};           ///< from the last point to the text; zero: none
};

/// As in the file; sizes are those in the drawing.
struct Multileader {
    std::vector<MultileaderLine> lines;
    std::string style; ///< name of the multileader style; empty when the file has none
    double arrowSize{0.0};
    double textGap{0.0};

    std::optional<std::string> text; ///< with MTEXT formatting
    core::geometry::Vec2 textPosition{};
    double textHeight{0.0};
    double textRotation{0.0}; ///< radians
    double textWidth{0.0};    ///< of the column; 0: no wrapping
    int textColumn{1};        ///< position is at its left (1), middle (2) or right (3), always on top
    std::string textStyle;    ///< handle

    std::string block; ///< its name; empty: none
    core::geometry::Vec2 blockPosition{};
    core::geometry::Vec2 blockScale{1.0, 1.0};
    double blockRotation{0.0};                                   ///< radians
    std::vector<std::pair<std::string, std::string>> attributes; ///< tag, value
};

/// Puts a TEXT in place of every MULTILEADER, in its layer and colour, and
/// tells what it stood for: see multileaderIndex().
[[nodiscard]] std::string multileadersAsTexts(const std::string& dxf, std::vector<Multileader>& found);

/// Which multileader the text stands for.
[[nodiscard]] std::optional<std::size_t> multileaderIndex(std::string_view text);

} // namespace pongocad::io::dxf
