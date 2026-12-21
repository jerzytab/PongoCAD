#include <opencad2d/core/geometry/Text.hpp>

#include <algorithm>
#include <array>
#include <cstdint>

namespace opencad2d::core::geometry {

namespace {

constexpr double kCapHeight = 716.0;    // Arial, per 1000 units of font size
constexpr double kDescent = 0.3;        // below the baseline, per text height
constexpr double kLineSpacing = 5.0 / 3.0; // AutoCAD's MTEXT spacing

// Arial advance widths of U+0020..U+007E.
constexpr std::array<std::uint16_t, 95> kAscii{
    278, 278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333, 278, 278, // space .. /
    556, 556, 556, 556, 556, 556, 556, 556, 556, 556, 278, 278, 584, 584, 584, 556, // 0 .. ?
    1015, 667, 667, 722, 722, 667, 611, 778, 722, 278, 500, 667, 556, 833, 722, 778, // @ .. O
    667, 778, 722, 667, 611, 722, 667, 944, 667, 667, 611, 278, 278, 278, 469, 556, // P .. _
    333, 556, 556, 500, 556, 556, 278, 556, 556, 222, 222, 500, 222, 833, 556, 556, // ` .. o
    556, 556, 333, 500, 278, 556, 500, 722, 500, 500, 500, 334, 260, 334, 584,      // p .. ~
};

double advanceOf(char32_t c) noexcept {
    if (c >= 0x20 && c <= 0x7e) {
        return kAscii[static_cast<std::size_t>(c - 0x20)];
    }
    switch (c) {
        case U'ą': case U'ę': case U'ń': case U'ó': return 556.0;
        case U'ć': case U'ś': case U'ź': case U'ż': return 500.0;
        case U'ł': return 222.0;
        case U'Ą': case U'Ę': case U'Ś': return 667.0;
        case U'Ć': case U'Ń': return 722.0;
        case U'Ł': return 556.0;
        case U'Ó': case U'Ø': case U'⌀': return 778.0;
        case U'Ź': case U'Ż': return 611.0;
        case U'°': return 400.0;
        case U'±': return 549.0;
        case U'×': return 584.0;
        case U'²': case U'³': return 333.0;
        case U'\u00a0': return 278.0;
        case U'—': case U'…': return 1000.0;
        default: return c < 0x20 ? 0.0 : 556.0;
    }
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
    return Frame{
        alignedLeft(text.alignH, width), width,
        baseline + text.height, baseline - below - kDescent * text.height, baseline
    };
}

} // namespace

double textAdvance(std::string_view line) noexcept {
    double total = 0.0;
    for (std::size_t i = 0; i < line.size();) {
        total += advanceOf(nextChar(line, i));
    }
    return total / kCapHeight;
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

std::string wrapText(std::string_view content, double height, double width) {
    if (width <= 0.0 || height <= 0.0) {
        return std::string{content};
    }
    const double limit = width / height + 1e-9;
    std::string out;
    std::string line;
    const auto addWord = [&](std::string_view word) {
        std::string candidate = line.empty() ? std::string{word} : line + ' ' + std::string{word};
        if (!line.empty() && textAdvance(candidate) > limit) {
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
        if (textAdvance(paragraph) <= limit) {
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
    return textAdvance(line) * height;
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
