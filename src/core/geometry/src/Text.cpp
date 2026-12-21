#include <opencad2d/core/geometry/Text.hpp>

#include "FontWidths.hpp"

#include <opencad2d/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace opencad2d::core::geometry {

namespace {

constexpr double kDescent = 0.3;        // below the baseline, per text height
constexpr double kLineSpacing = 5.0 / 3.0; // AutoCAD's MTEXT spacing

const FontWidths& widthsOf(std::string_view font) noexcept {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
    const auto it = std::ranges::find_if(kFontWidths, [&](const FontWidths& f) {
        return std::ranges::equal(f.family, font, {}, lower, lower);
    });
    return it != kFontWidths.end() ? *it : kFontWidths.front();
}

double advanceOf(const FontWidths& font, char32_t c) noexcept {
    if (c < 0x20) {
        return 0.0;
    }
    if (c == U'\u00a0') {
        c = U' ';
    } else if (c == U'⌀') {
        c = U'Ø';
    }
    std::size_t index = U'0' - 0x20; // a character not in the table is as wide as a digit
    if (c <= 0x7e) {
        index = static_cast<std::size_t>(c) - 0x20;
    } else if (const auto extra = kExtraCharacters.find(c); extra != std::u32string_view::npos) {
        index = kAsciiCount + extra;
    }
    return font.advances[index];
}

/// Decodes one character and moves `i` past it; bad bytes count as one character.
char32_t nextChar(std::string_view s, std::size_t& i) noexcept {
    const auto lead = static_cast<unsigned char>(s[i++]);
    int extra = 0;
    char32_t c = lead;
    if (lead >= 0xf0) {
        extra = 3;
        c = lead & 0x07u;
    } else if (lead >= 0xe0) {
        extra = 2;
        c = lead & 0x0fu;
    } else if (lead >= 0xc0) {
        extra = 1;
        c = lead & 0x1fu;
    }
    for (; extra > 0 && i < s.size(); --extra) {
        const auto next = static_cast<unsigned char>(s[i]);
        if ((next & 0xc0u) != 0x80u) {
            break;
        }
        c = (c << 6u) | (next & 0x3fu);
        ++i;
    }
    return c;
}

/// The text frame before rotation, relative to the position.
struct Frame {
    double left;
    double width;
    double top;
    double bottom;
    double firstBaseline;
};

double alignedLeft(TextAlignH align, double width) noexcept {
    switch (align) {
        case TextAlignH::Left: return 0.0;
        case TextAlignH::Center: return -0.5 * width;
        case TextAlignH::Right: return -width;
    }
    return 0.0;
}

Frame frameOf(const Text& text) {
    double width = 0.0;
    const auto lines = text.lines();
    for (const auto line : lines) {
        width = std::max(width, text.lineWidth(line));
    }
    const double below = static_cast<double>(lines.size() - 1) * text.lineSpacing();
    double baseline = 0.0;
    switch (text.alignV) {
        case TextAlignV::Baseline: break;
        case TextAlignV::Bottom: baseline = below + kDescent * text.height; break;
        case TextAlignV::Middle: baseline = 0.5 * (below - text.height); break;
        case TextAlignV::Top: baseline = -text.height; break;
    }
    // Slanted letters reach past the ends of their lines.
    const double lean = text.height * std::tan(text.shownOblique().radians());
    return Frame{
        alignedLeft(text.alignH, width) + std::min(lean, 0.0), width + std::abs(lean),
        baseline + text.height, baseline - below - kDescent * text.height, baseline
    };
}

} // namespace

bool TextStyle::operator==(const TextStyle& other) const noexcept {
    return name == other.name && font == other.font && isClose(fixedHeight, other.fixedHeight)
        && isClose(widthFactor, other.widthFactor) && isClose(oblique.radians(), other.oblique.radians());
}

std::span<const std::string_view> measuredFonts() noexcept {
    static constexpr auto names = [] {
        std::array<std::string_view, kFontWidths.size()> out{};
        std::ranges::transform(kFontWidths, out.begin(), &FontWidths::family);
        return out;
    }();
    return names;
}

double textAdvance(std::string_view line, std::string_view font) noexcept {
    const auto& widths = widthsOf(font);
    double total = 0.0;
    for (std::size_t i = 0; i < line.size();) {
        total += advanceOf(widths, nextChar(line, i));
    }
    return total / widths.capHeight;
}

Angle readableAngle(Angle angle) noexcept {
    const auto symmetric = angle.normalizedSymmetric();
    if (symmetric.radians() > kHalfPi + kDefaultEps) {
        return symmetric - Angle::fromRadians(kPi);
    }
    if (symmetric.radians() <= -kHalfPi + kDefaultEps) {
        return symmetric + Angle::fromRadians(kPi);
    }
    return symmetric;
}

std::string wrapText(std::string_view content, double height, double width, std::string_view font) {
    if (width <= 0.0 || height <= 0.0) {
        return std::string{content};
    }
    const double limit = width / height + 1e-9;
    std::string out;
    std::string line;
    const auto addWord = [&](std::string_view word) {
        std::string candidate = line.empty() ? std::string{word} : line + ' ' + std::string{word};
        if (!line.empty() && textAdvance(candidate, font) > limit) {
            out += line + '\n';
            line = word;
        } else {
            line = std::move(candidate);
        }
    };
    std::size_t from = 0;
    while (from <= content.size()) {
        const auto paragraphEnd = std::min(content.find('\n', from), content.size());
        const auto paragraph = content.substr(from, paragraphEnd - from);
        if (textAdvance(paragraph, font) <= limit) {
            line = paragraph; // fits: keep its spacing as it is
        } else {
            std::size_t start = 0;
            while (start <= paragraph.size()) {
                const auto end = std::min(paragraph.find(' ', start), paragraph.size());
                if (end > start) {
                    addWord(paragraph.substr(start, end - start));
                }
                start = end + 1;
            }
        }
        out += line;
        line.clear();
        if (paragraphEnd == content.size()) {
            break;
        }
        out += '\n';
        from = paragraphEnd + 1;
    }
    return out;
}

double Text::shownWidthFactor() const noexcept {
    return widthFactor.value_or(style.widthFactor);
}

Angle Text::shownOblique() const noexcept {
    return oblique.value_or(style.oblique);
}

void Text::setWidthFactor(double factor) noexcept {
    widthFactor = isClose(factor, style.widthFactor) ? std::nullopt : std::optional{factor};
}

void Text::setOblique(Angle angle) noexcept {
    oblique = isClose(angle.radians(), style.oblique.radians()) ? std::nullopt : std::optional{angle};
}

std::vector<std::string_view> Text::lines() const {
    std::vector<std::string_view> out;
    const std::string_view all{content};
    std::size_t from = 0;
    while (true) {
        const auto end = all.find('\n', from);
        if (end == std::string_view::npos) {
            out.push_back(all.substr(from));
            return out;
        }
        out.push_back(all.substr(from, end - from));
        from = end + 1;
    }
}

double Text::lineSpacing() const noexcept {
    return height * kLineSpacing;
}

double Text::lineWidth(std::string_view line) const noexcept {
    return textAdvance(line, style.font) * height * shownWidthFactor();
}

Vec2 Text::lineOrigin(std::size_t index) const {
    const auto all = lines();
    const double width = index < all.size() ? lineWidth(all[index]) : 0.0;
    const Vec2 local{
        alignedLeft(alignH, width),
        frameOf(*this).firstBaseline - static_cast<double>(index) * lineSpacing()
    };
    return position + local.rotated(rotation);
}

std::array<Vec2, 4> Text::corners() const {
    const Frame f = frameOf(*this);
    const auto place = [&](double x, double y) { return position + Vec2{x, y}.rotated(rotation); };
    return {
        place(f.left, f.bottom),
        place(f.left + f.width, f.bottom),
        place(f.left + f.width, f.top),
        place(f.left, f.top),
    };
}

Vec2 Text::frameCenter() const {
    const auto c = corners();
    return midpoint(c[0], c[2]);
}

BoundingBox Text::boundingBox() const {
    return BoundingBox::fromPoints(corners());
}

Vec2 Text::closestPoint(const Vec2& point) const {
    const Frame f = frameOf(*this);
    const Vec2 local = (point - position).rotated(Angle::fromRadians(-rotation.radians()));
    const Vec2 clamped{
        std::clamp(local.x, f.left, f.left + f.width),
        std::clamp(local.y, f.bottom, f.top)
    };
    return position + clamped.rotated(rotation);
}

double Text::distanceToPoint(const Vec2& point) const {
    return closestPoint(point).distanceTo(point);
}

} // namespace opencad2d::core::geometry
