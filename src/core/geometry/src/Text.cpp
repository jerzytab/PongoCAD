#include <pongocad/core/geometry/Text.hpp>

#include "FontWidths.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace pongocad::core::geometry {

namespace {

constexpr double kDescent = 0.3;        // below the baseline, per text height
constexpr double kScriptSize = 0.7; // superscripts and subscripts
constexpr double kSuperRise = 0.617; // measured in AutoCAD
constexpr double kSubRise = -0.32;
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
    } else if (c == U'•') {
        c = U'-'; // nearly the same in every font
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
    std::size_t paragraph;
    bool first; ///< of its paragraph
    bool last;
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

/// Where "1/2" is divided; npos when it is not a fraction.
std::size_t dividerOf(std::string_view letters) noexcept {
    return letters.find_first_of("^/#");
}

double plainWidth(const Text& text, std::string_view piece, const TextFormat& format) noexcept {
    return textAdvance(piece, format.font ? std::string_view{*format.font} : text.style.font, format.bold)
        * pieceHeight(text, format) * format.widthFactor.value_or(text.shownWidthFactor()) * format.tracking;
}

/// The two parts of a fraction and what is between them, by the line.
struct Fraction {
    std::string_view upper;
    std::string_view lower;
    char divider;
    double upperWidth;
    double lowerWidth;
    double slashWidth; ///< 0: one part stands over the other
    double width;
};

Fraction fractionOf(const Text& text, std::string_view letters, const TextFormat& format) noexcept {
    const auto at = dividerOf(letters);
    Fraction out{letters.substr(0, at), letters.substr(at + 1), letters[at], 0.0, 0.0, 0.0, 0.0};
    out.upperWidth = plainWidth(text, out.upper, format);
    out.lowerWidth = plainWidth(text, out.lower, format);
    const double gap = 0.1 * pieceHeight(text, format);
    if (out.divider == '#') {
        out.slashWidth = 0.35 * text.height * format.heightFactor;
        out.width = out.upperWidth + out.slashWidth + out.lowerWidth + 2.0 * gap;
    } else {
        out.width = std::max(out.upperWidth, out.lowerWidth) + 2.0 * gap;
    }
    return out;
}

bool isFraction(std::string_view letters, const TextFormat& format) noexcept {
    return format.script == TextScript::Stack && dividerOf(letters) != std::string_view::npos;
}

double pieceWidth(const Text& text, std::string_view piece, const TextFormat& format) noexcept {
    return isFraction(piece, format) ? fractionOf(text, piece, format).width : plainWidth(text, piece, format);
}

std::vector<LineRange> brokenLines(const Text& text) {
    std::vector<LineRange> out;
    const std::string_view all{text.content};
    std::size_t paragraph = 0;
    for (std::size_t from = 0;; ++paragraph) {
        const auto end = std::min(all.find('\n', from), all.size());
        bool first = true;
        if (text.columnWidth > 0.0) {
            const double limit = (text.columnWidth - text.paragraph(paragraph).indent * text.height) * (1.0 + 1e-9);
            double x = 0.0;           // end of the letters so far
            std::size_t gap = from;   // spaces before the word being measured
            std::size_t word = from;  // its first letter
            double wordStart = 0.0;
            bool inSpaces = false;
            eachPiece(text, from, end, [&](std::size_t a, std::size_t b, const TextFormat& format) {
                const bool whole = isFraction(all.substr(a, b - a), format);
                for (std::size_t i = a; i < b;) {
                    const auto at = i;
                    const bool space = nextChar(all, i) == U' ' && !whole;
                    if (whole) {
                        i = b;
                    }
                    if (space && !inSpaces) {
                        gap = at;
                    } else if (!space && inSpaces) {
                        word = at;
                        wordStart = x;
                    }
                    inSpaces = space;
                    x += pieceWidth(text, all.substr(at, i - at), format);
                    if (!space && x > limit && word > from && gap > from) {
                        out.push_back({from, gap, paragraph, first, false});
                        first = false;
                        from = word;
                        gap = word;
                        x -= wordStart;
                        wordStart = 0.0;
                    }
                }
            });
        }
        out.push_back({from, end, paragraph, first, true});
        if (end == all.size()) {
            return out;
        }
        from = end + 1;
    }
}

/// Adds the letters to the end of the line, which is not placed yet.
void addPieces(const Text& text, std::string_view letters, const TextFormat& format, TextLine& line) {
    const double full = text.height * format.heightFactor;
    const auto add = [&](std::string_view part, double x, double y, double width) -> TextPiece& {
        return line.pieces.emplace_back(TextPiece{
            std::string{part}, format, format.font.value_or(text.style.font), {line.width + x, y * full},
            pieceHeight(text, format), width, format.widthFactor.value_or(text.shownWidthFactor()),
            format.oblique.value_or(text.shownOblique()), false
        });
    };
    line.height = std::max(line.height, full);
    const bool raised = format.script == TextScript::Super || format.script == TextScript::Stack;
    line.ascent = std::max(line.ascent, raised ? full * (kSuperRise + kScriptSize) : full);
    if (!isFraction(letters, format)) {
        const double rise = format.script == TextScript::Super ? kSuperRise : format.script == TextScript::Sub ? kSubRise : 0.0;
        const double width = plainWidth(text, letters, format);
        add(letters, 0.0, rise, width);
        line.width += width;
        return;
    }
    const auto f = fractionOf(text, letters, format);
    const double gap = 0.1 * pieceHeight(text, format);
    if (f.divider == '#') {
        add(f.upper, gap, 0.5, f.upperWidth);
        add("/", gap + f.upperWidth, 0.0, f.slashWidth).height = full;
        add(f.lower, gap + f.upperWidth + f.slashWidth, 0.5 - kScriptSize, f.lowerWidth);
    } else {
        const double middle = f.divider == '/' ? 0.5 : 0.0; // tolerances begin together
        const double inner = f.width - 2.0 * gap;
        add(f.upper, gap + middle * (inner - f.upperWidth), kSuperRise, f.upperWidth);
        add(f.lower, gap + middle * (inner - f.lowerWidth), kSubRise, f.lowerWidth);
        if (f.divider == '/') {
            add({}, 0.0, 0.5, f.width).rule = true;
        }
    }
    line.width += f.width;
}

/// Moves the words of a line apart until it is `width` wide.
void justify(TextLine& line, double width) {
    const auto gaps = std::ranges::count(line.text, ' ');
    if (gaps == 0 || line.width >= width) {
        return;
    }
    const double extra = (width - line.width) / static_cast<double>(gaps);
    std::vector<TextPiece> out;
    double added = 0.0;
    for (const auto& piece : line.pieces) {
        const double letters = textAdvance(piece.text, piece.font, piece.format.bold);
        double x = piece.origin.x;
        for (std::size_t from = 0; from < piece.text.size() || piece.text.empty();) {
            const bool space = !piece.text.empty() && piece.text[from] == ' ';
            const auto end = space ? from + 1 : std::min(piece.text.find(' ', from), piece.text.size());
            auto part = piece;
            part.text = piece.text.substr(from, end - from);
            if (letters > 0.0) {
                part.width = piece.width * textAdvance(part.text, piece.font, piece.format.bold) / letters;
            }
            part.origin.x = x + added;
            x += part.width;
            if (space) {
                part.width += extra;
                added += extra;
            }
            out.push_back(std::move(part));
            if (piece.text.empty()) {
                break;
            }
            from = end;
        }
    }
    line.pieces = std::move(out);
    line.width = width;
}

/// The lines, each with its left end and baseline relative to the position.
std::vector<TextLine> linesOf(const Text& text) {
    const std::string_view all{text.content};
    std::vector<TextLine> out;
    std::vector<std::optional<TextSide>> sides;
    double below = 0.0;
    double widest = 0.0;
    int number = 0;
    auto counted = TextList::None;
    for (const auto& [from, to, index, first, last] : brokenLines(text)) {
        const auto paragraph = text.paragraph(index);
        if (first) {
            number = paragraph.list == counted ? number + 1 : 1;
            counted = paragraph.list;
        }
        TextLine line;
        line.text = all.substr(from, to - from);
        if (paragraph.list != TextList::None && first) {
            TextFormat look; // of the first letters
            eachPiece(text, from, std::min(from + 1, to), [&](std::size_t, std::size_t, const TextFormat& f) { look = f; });
            look.script = TextScript::None;
            look.underline = look.overline = look.strikethrough = false;
            addPieces(text, listMarker(paragraph.list, number), look, line);
            line.width += 0.3 * text.height;
        }
        line.width = std::max(line.width, paragraph.indent * text.height);
        const auto marker = std::move(line.pieces);
        line.pieces.clear();
        eachPiece(text, from, to, [&](std::size_t a, std::size_t b, const TextFormat& format) {
            addPieces(text, all.substr(a, b - a), format, line);
        });
        if (line.height <= 0.0) {
            line.height = line.ascent = text.height;
        }
        if (paragraph.side == TextSide::Justify && !last) {
            justify(line, text.columnWidth);
        }
        line.pieces.insert(line.pieces.begin(), marker.begin(), marker.end());
        if (!out.empty()) {
            below += line.height * kLineSpacing * text.spacingFactor;
        }
        line.origin.y = -below;
        widest = std::max(widest, line.width);
        sides.push_back(paragraph.side);
        out.push_back(std::move(line));
    }
    // Sides chosen for paragraphs are those of the column.
    const double column = text.columnWidth > 0.0 ? text.columnWidth : widest;
    for (std::size_t i = 0; i < out.size(); ++i) {
        auto& line = out[i];
        const double rest = column - line.width;
        line.origin.x = !sides[i] ? alignedLeft(text.alignH, line.width)
                                  : alignedLeft(text.alignH, column)
                + (*sides[i] == TextSide::Center ? 0.5 * rest : *sides[i] == TextSide::Right ? rest : 0.0);
    }
    return out;
}

Frame frameOf(const Text& text, std::span<const TextLine> lines) noexcept {
    double left = lines.front().origin.x;
    double right = left;
    for (const auto& line : lines) {
        left = std::min(left, line.origin.x);
        right = std::max(right, line.origin.x + line.width);
    }
    const double first = lines.front().ascent;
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
        left + std::min(lean, 0.0), right - left + std::abs(lean),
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
        && strikethrough == other.strikethrough && script == other.script && field == other.field && font == other.font && color == other.color
        && isClose(heightFactor, other.heightFactor) && isClose(tracking, other.tracking)
        && same(widthFactor, other.widthFactor, [](double v) { return v; })
        && same(oblique, other.oblique, [](Angle v) { return v.radians(); });
}

bool TextStyle::operator==(const TextStyle& other) const noexcept {
    return name == other.name && font == other.font && isClose(fixedHeight, other.fixedHeight)
        && isClose(widthFactor, other.widthFactor) && isClose(oblique.radians(), other.oblique.radians())
        && annotative == other.annotative;
}

bool ParagraphFormat::operator==(const ParagraphFormat& other) const noexcept {
    return side == other.side && list == other.list && isClose(indent, other.indent);
}

std::string listMarker(TextList list, int number) {
    switch (list) {
        case TextList::None: break;
        case TextList::Bullet: return "•";
        case TextList::Number: return std::to_string(number) + '.';
        case TextList::Lower:
        case TextList::Upper: {
            std::string letters; // a..z, aa, ab...
            for (int rest = number; rest > 0; rest = (rest - 1) / 26) {
                letters.insert(letters.begin(), static_cast<char>((list == TextList::Lower ? 'a' : 'A') + (rest - 1) % 26));
            }
            return letters + '.';
        }
    }
    return {};
}

ParagraphFormat Text::paragraph(std::size_t index) const {
    return index < paragraphs.size() ? paragraphs[index] : ParagraphFormat{};
}

void Text::setParagraphs(std::vector<ParagraphFormat> formats) {
    const auto count = static_cast<std::size_t>(std::ranges::count(content, '\n')) + 1;
    if (formats.size() > count) {
        formats.resize(count);
    }
    for (auto& format : formats) {
        format.indent = format.list == TextList::None ? 0.0 : format.indent > 0.0 ? format.indent : kListIndent;
    }
    while (!formats.empty() && formats.back() == ParagraphFormat{}) {
        formats.pop_back();
    }
    paragraphs = std::move(formats);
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
            if (run.from == runs.back().to && run.format == runs.back().format && !run.format.field) {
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
    // Paragraphs before and after the change keep theirs; new ones are like
    // the one that was changed.
    const auto breaks = [](std::string_view s) { return static_cast<std::size_t>(std::ranges::count(s, '\n')); };
    const auto oldCount = breaks(content) + 1;
    const auto newCount = breaks(newContent) + 1;
    const auto firstChanged = breaks(std::string_view{content}.substr(0, same));
    const auto after = breaks(std::string_view{content}.substr(oldEnd));
    std::vector<ParagraphFormat> kept;
    for (std::size_t i = 0; !paragraphs.empty() && i < newCount; ++i) {
        kept.push_back(paragraph(
            i <= firstChanged ? i : i + after >= newCount ? i + oldCount - newCount : firstChanged
        ));
    }
    auto moved = runs;
    for (auto& run : moved) {
        if (run.format.field) {
            if (run.to <= same) {
                continue; // letters typed after a field are not a part of it
            }
            if (run.from < oldEnd) {
                run.format.field.reset();
            }
        }
        run.from = run.from <= same ? run.from : std::max(run.from, oldEnd) - oldEnd + newEnd;
        run.to = run.to >= oldEnd ? run.to - oldEnd + newEnd : std::min(run.to, same);
    }
    content = std::move(newContent);
    setRuns(std::move(moved));
    setParagraphs(std::move(kept));
}

bool Text::writeFields(const std::function<std::optional<std::string>(const TextField&)>& lettersOf) {
    std::string written;
    std::size_t at = 0;
    bool changed = false;
    auto moved = runs;
    for (auto& run : moved) {
        written.append(content, at, run.from - at);
        at = run.to;
        const auto old = std::string_view{content}.substr(run.from, run.to - run.from);
        const auto fresh = run.format.field ? lettersOf(*run.format.field) : std::nullopt;
        const bool other = fresh && !fresh->empty() && *fresh != old;
        changed = changed || other;
        run.from = written.size();
        written += other ? std::string_view{*fresh} : old;
        run.to = written.size();
    }
    if (changed) {
        written.append(content, at);
        content = std::move(written);
        setRuns(std::move(moved));
    }
    return changed;
}

std::vector<std::string_view> Text::lines() const {
    std::vector<std::string_view> out;
    for (const auto& line : brokenLines(*this)) {
        out.push_back(std::string_view{content}.substr(line.from, line.to - line.from));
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

} // namespace pongocad::core::geometry
