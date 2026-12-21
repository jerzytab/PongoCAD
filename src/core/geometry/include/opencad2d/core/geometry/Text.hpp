#pragma once

#include <opencad2d/core/geometry/Angle.hpp>
#include <opencad2d/core/geometry/BoundingBox.hpp>
#include <opencad2d/core/geometry/Vec2.hpp>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace opencad2d::core::geometry {

enum class TextAlignH { Left, Center, Right };
enum class TextAlignV { Baseline, Bottom, Middle, Top };

/// Single- or multi-line text (lines separated by '\n', UTF-8). `height` is
/// the height of a capital letter, as in CAD. The width of a line comes from a
/// built-in Arial width table, so picking, extents and export do not depend on
/// the fonts installed; whoever draws the text fits the glyphs to that width.
struct Text {
    Vec2 position{};
    double height{2.5};
    Angle rotation{};
    std::string content{};
    TextAlignH alignH{TextAlignH::Left};
    TextAlignV alignV{TextAlignV::Baseline};

    [[nodiscard]] std::vector<std::string_view> lines() const;
    /// Distance between baselines.
    [[nodiscard]] double lineSpacing() const noexcept;
    [[nodiscard]] double lineWidth(std::string_view line) const noexcept;
    /// Left end of the baseline of line `index` (one of lines()).
    [[nodiscard]] Vec2 lineOrigin(std::size_t index) const;

    /// Text frame, counter-clockwise from the lower left corner.
    [[nodiscard]] std::array<Vec2, 4> corners() const;
    [[nodiscard]] Vec2 frameCenter() const;

    [[nodiscard]] BoundingBox boundingBox() const;
    /// `point` itself when it is inside the frame: text is picked by its area.
    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const;
};

/// Width of a UTF-8 line set in Arial with capital letters 1.0 high.
[[nodiscard]] double textAdvance(std::string_view line) noexcept;

/// The direction of a line of text along `angle` that is read from below or
/// from the left: `angle` or its opposite, in (-90°, 90°].
[[nodiscard]] Angle readableAngle(Angle angle) noexcept;

/// Breaks lines between words so none is wider than `width` (a single longer
/// word stays whole). `width` <= 0 changes nothing.
[[nodiscard]] std::string wrapText(std::string_view content, double height, double width);

} // namespace opencad2d::core::geometry
