#include <microcad/core/geometry/Text.hpp>

#include "FontWidths.hpp"

#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace microcad::core::geometry {

namespace {

constexpr double kDescent = 0.3;        // below the baseline, per text height
constexpr double kScriptSize = 0.7; // superscripts and subscripts
constexpr double kSuperRise = 0.6; // measured in AutoCAD
constexpr double kSubRise = -0.3;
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

/// How much wider the letters of a bold face are, measured like FontWidths.
double boldFactor(const FontWidths& font) noexcept {
    struct Bold {
        std::string_view family;
        double factor;
    };
    static constexpr std::array kBold = std::to_array<Bold>({
        {"Arial", 1.046}, {"Arial Narrow", 1.046}, {"Calibri", 1.021}, {"Consolas", 1.0}, {"Courier New", 1.0},
        {"Segoe UI", 1.07}, {"Tahoma", 1.143}, {"Times New Roman", 1.052}, {"Verdana", 1.112},
    });
    const auto it = std::ranges::find(kBold, font.family, &Bold::family);
    return it != kBold.end() ? it->factor : 1.03; // letters made bold by the program
}

/// A stretch of one line before the text is aligned.
struct LineRange {
    std::size_t from;
    std::size_t to;
};

/// Splits [from, to) of the content where the format changes.
template <typename F>
void eachPiece(const Text& text, std::size_t from, std::size_t to, const F& use) {
    static const TextFormat plain{};
    for (const auto& run : text.runs) {
        if (run.to <= from) {
            continue;
        }
        if (run.from >= to) {
            break;
        }
        if (run.from > from) {
            use(from, run.from, plain);
            from = run.from;
        }
        const auto end = std::min(run.to, to);
        use(from, end, run.format);
        from = end;
    }
    if (from < to) {
        use(from, to, plain);
    }
}

double pieceHeight(const Text& text, const TextFormat& format) noexcept {
    return text.height * format.heightFactor * (format.script == TextScript::None ? 1.0 : kScriptSize);
}

double pieceWidth(const Text& text, std::string_view piece, const TextFormat& format) noexcept {
    return textAdvance(piece, format.font ? std::string_view{*format.font} : text.style.font, format.bold)
        * pieceHeight(text, format) * format.widthFactor.value_or(text.shownWidthFactor()) * format.tracking;
}

std::vector<LineRange> brokenLines(const Text& text) {
    std::vector<LineRange> out;
    const std::string_view all{text.content};
    for (std::size_t from = 0;;) {
        const auto end = std::min(all.find('\n', from), all.size());
        if (text.columnWidth > 0.0) {
            const double limit = text.columnWidth * (1.0 + 1e-9);
            double x = 0.0;           // end of the letters so far
            std::size_t gap = from;   // spaces before the word being measured
            std::size_t word = from;  // its first letter
            double wordStart = 0.0;
            bool inSpaces = false;
            eachPiece(text, from, end, [&](std::size_t a, std::size_t b, const TextFormat& format) {
                for (std::size_t i = a; i < b;) {
                    const auto at = i;
                    const bool space = nextChar(all, i) == U' ';
                    if (space && !inSpaces) {
                        gap = at;
                    } else if (!space && inSpaces) {
                        word = at;
                        wordStart = x;
                    }
                    inSpaces = space;
                    x += pieceWidth(text, all.substr(at, i - at), format);
                    if (!space && x > limit && word > from && gap > from) {
                        out.push_back({from, gap});
                        from = word;
                        gap = word;
                        x -= wordStart;
                        wordStart = 0.0;
                    }
                }
            });
        }
        out.push_back({from, end});
        if (end == all.size()) {
            return out;
        }
        from = end + 1;
    }
}

/// The lines, each with its left end and baseline relative to the position.
std::vector<TextLine> linesOf(const Text& text) {
    const std::string_view all{text.content};
    std::vector<TextLine> out;
    double below = 0.0;
    for (const auto& [from, to] : brokenLines(text)) {
        TextLine line;
        line.text = all.substr(from, to - from);
        eachPiece(text, from, to, [&](std::size_t a, std::size_t b, const TextFormat& format) {
            const auto letters = all.substr(a, b - a);
            const double rise = format.script == TextScript::Super ? kSuperRise
                : format.script == TextScript::Sub                 ? kSubRise
                                                                   : 0.0;
            line.pieces.push_back(TextPiece{
                letters, format, format.font.value_or(text.style.font),
                {line.width, rise * text.height * format.heightFactor}, pieceHeight(text, format),
                pieceWidth(text, letters, format), format.widthFactor.value_or(text.shownWidthFactor()),
                format.oblique.value_or(text.shownOblique())
            });
            line.width += line.pieces.back().width;
            line.height = std::max(line.height, text.height * format.heightFactor);
        });
        if (line.pieces.empty()) {
            line.height = text.height;
        }
        if (!out.empty()) {
            below += line.height * kLineSpacing * text.spacingFactor;
        }
        line.origin = {alignedLeft(text.alignH, line.width), -below};
        out.push_back(std::move(line));
    }
    return out;
}

Frame frameOf(const Text& text, std::span<const TextLine> lines) noexcept {
    double width = 0.0;
    for (const auto& line : lines) {
        width = std::max(width, line.width);
    }
    const double first = lines.front().height;
    const double below = -lines.back().origin.y;
    double baseline = 0.0;
    switch (text.alignV) {
        case TextAlignV::Baseline: break;
        case TextAlignV::Bottom: baseline = below + kDescent * text.height; break;
        case TextAlignV::Middle: baseline = 0.5 * (below - first); break;
        case TextAlignV::Top: baseline = -first; break;
    }
    // Slanted letters reach past the ends of their lines.
    const double lean = text.height * std::tan(text.shownOblique().radians());
    return Frame{
        alignedLeft(text.alignH, width) + std::min(lean, 0.0), width + std::abs(lean),
        baseline + first, baseline - below - kDescent * text.height, baseline
    };
}

Frame frameOf(const Text& text) {
    return frameOf(text, linesOf(text));
}

/// The value most letters have, when every letter has one of its own.
template <typename Value>
std::optional<double> mostCommon(const Text& text, const Value& value) {
    std::vector<std::pair<double, std::size_t>> counts;
    std::size_t letters = 0;
    for (const auto& run : text.runs) {
        if (const std::optional<double> own = value(run.format)) {
            const auto it = std::ranges::find_if(counts, [&](const auto& count) { return isClose(count.first, *own); });
            (it != counts.end() ? it->second : counts.emplace_back(*own, 0).second) += run.to - run.from;
            letters += run.to - run.from;
        }
    }
    if (counts.empty() || letters != text.content.size()) {
        return std::nullopt;
    }
    return std::ranges::max_element(counts, {}, [](const auto& count) { return count.second; })->first;
}

} // namespace

bool TextFormat::operator==(const TextFormat& other) const noexcept {
    const auto same = [](const auto& a, const auto& b, const auto& number) {
        return a.has_value() == b.has_value() && (!a || isClose(number(*a), number(*b)));
    };
    return bold == other.bold && italic == other.italic && underline == other.underline && overline == other.overline
        && strikethrough == other.strikethrough && script == other.script && font == other.font && color == other.color
        && isClose(heightFactor, other.heightFactor) && isClose(tracking, other.tracking)
        && same(widthFactor, other.widthFactor, [](double v) { return v; })
        && same(oblique, other.oblique, [](Angle v) { return v.radians(); });
}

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

double textAdvance(std::string_view line, std::string_view font, bool bold) noexcept {
    const auto& widths = widthsOf(font);
    double total = 0.0;
    for (std::size_t i = 0; i < line.size();) {
        total += advanceOf(widths, nextChar(line, i));
    }
    return total / widths.capHeight * (bold ? boldFactor(widths) : 1.0);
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

void Text::setRuns(std::vector<TextRun> newRuns) {
    std::erase_if(newRuns, [&](TextRun& run) {
        run.to = std::min(run.to, content.size());
        return run.from >= run.to || run.format.isPlain();
    });
    std::ranges::stable_sort(newRuns, {}, &TextRun::from);
    runs.clear();
    for (auto& run : newRuns) {
        if (!runs.empty()) {
            run.from = std::max(run.from, runs.back().to);
            if (run.from >= run.to) {
                continue;
            }
            if (run.from == runs.back().to && run.format == runs.back().format) {
                runs.back().to = run.to;
                continue;
            }
        }
        runs.push_back(std::move(run));
    }
}

void Text::adoptCommonFormat() {
    if (runs.empty()) {
        return;
    }
    const auto factor = mostCommon(*this, [](const TextFormat& format) { return format.widthFactor; });
    const auto slant = mostCommon(*this, [](const TextFormat& format) {
        return format.oblique.transform([](Angle angle) { return angle.radians(); });
    });
    if (factor) {
        setWidthFactor(*factor);
    }
    if (slant) {
        setOblique(Angle::fromRadians(*slant));
    }
    const double size = runs.front().format.heightFactor;
    const bool resized = !isClose(size, 1.0) && runs.front().from == 0 && runs.back().to == content.size()
        && std::ranges::adjacent_find(runs, [](const TextRun& a, const TextRun& b) {
               return a.to != b.from || !isClose(a.format.heightFactor, b.format.heightFactor);
           }) == runs.end();
    if (resized) {
        height *= size;
    }
    auto changed = runs;
    for (auto& run : changed) {
        auto& f = run.format;
        if (f.widthFactor && isClose(*f.widthFactor, shownWidthFactor())) {
            f.widthFactor.reset();
        }
        if (f.oblique && isClose(f.oblique->radians(), shownOblique().radians())) {
            f.oblique.reset();
        }
        if (resized) {
            f.heightFactor = 1.0;
        }
    }
    setRuns(std::move(changed));
}

void Text::setContent(std::string newContent) {
    const auto shorter = std::min(content.size(), newContent.size());
    std::size_t same = 0; // at the beginning
    while (same < shorter && content[same] == newContent[same]) {
        ++same;
    }
    std::size_t tail = 0;
    while (tail < shorter - same && content[content.size() - 1 - tail] == newContent[newContent.size() - 1 - tail]) {
        ++tail;
    }
    // Whole characters only.
    const auto inside = [&](std::size_t i) {
        return i < content.size() && (static_cast<unsigned char>(content[i]) & 0xc0u) == 0x80u;
    };
    while (same > 0 && inside(same)) {
        --same;
    }
    while (tail > 0 && inside(content.size() - tail)) {
        --tail;
    }
    const auto oldEnd = content.size() - tail;
    const auto newEnd = newContent.size() - tail;
    // New letters take the format of the one before them, or of the first they replace.
    auto moved = runs;
    for (auto& run : moved) {
        run.from = run.from <= same ? run.from : std::max(run.from, oldEnd) - oldEnd + newEnd;
        run.to = run.to >= oldEnd ? run.to - oldEnd + newEnd : std::min(run.to, same);
    }
    content = std::move(newContent);
    setRuns(std::move(moved));
}

std::vector<std::string_view> Text::lines() const {
    std::vector<std::string_view> out;
    for (const auto& [from, to] : brokenLines(*this)) {
        out.push_back(std::string_view{content}.substr(from, to - from));
    }
    return out;
}

std::vector<TextLine> Text::layout() const {
    auto out = linesOf(*this);
    const double baseline = frameOf(*this, out).firstBaseline;
    for (auto& line : out) {
        line.origin.y += baseline;
        for (auto& piece : line.pieces) {
            piece.origin = position + (line.origin + piece.origin).rotated(rotation);
        }
        line.origin = position + line.origin.rotated(rotation);
    }
    return out;
}

double Text::lineSpacing() const noexcept {
    return height * kLineSpacing * spacingFactor;
}

double Text::lineWidth(std::string_view line) const noexcept {
    return textAdvance(line, style.font) * height * shownWidthFactor();
}

Vec2 Text::lineOrigin(std::size_t index) const {
    return layout().at(index).origin;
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

} // namespace microcad::core::geometry
