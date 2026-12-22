#include <microcad/io/dxf/DxfText.hpp>

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/io/dxf/AciColors.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <format>
#include <optional>
#include <utility>
#include <vector>

namespace microcad::io::dxf {

namespace geo = core::geometry;
namespace model = core::model;

namespace {

struct FontFile {
    std::string_view family;
    std::string_view file;
};

/// The first file of a family is the one written.
constexpr std::array kFontFiles = std::to_array<FontFile>({
    {"Arial", "arial.ttf"},
    {"Arial", "arialbd.ttf"},
    {"Arial", "ariali.ttf"},
    {"Arial Narrow", "arialn.ttf"},
    {"Calibri", "calibri.ttf"},
    {"Consolas", "consola.ttf"},
    {"Courier New", "cour.ttf"},
    {"ISOCPEUR", "isocpeur.ttf"},
    // The same letters, with the Polish ones the .shx has not got.
    {"ISOCPEUR", "isocp.shx"},
    {"ISOCPEUR", "isocp2.shx"},
    {"ISOCPEUR", "isocp3.shx"},
    {"ISOCTEUR", "isocteur.ttf"},
    {"ISOCTEUR", "isoct.shx"},
    {"RomanS", "romans.shx"},
    {"Segoe UI", "segoeui.ttf"},
    {"Simplex", "simplex.shx"},
    {"Tahoma", "tahoma.ttf"},
    {"Times New Roman", "times.ttf"},
    {"Txt", "txt.shx"},
    {"Txt", "txt"},
    {"Verdana", "verdana.ttf"},
});

bool sameName(std::string_view a, std::string_view b) {
    const auto upper = [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; };
    return std::ranges::equal(a, b, {}, upper, upper);
}


void appendUtf8(std::string& out, std::uint32_t c) {
    const auto put = [&out](std::uint32_t byte) { out += static_cast<char>(static_cast<unsigned char>(byte)); };
    if (c < 0x80) {
        put(c);
    } else if (c < 0x800) {
        put(0xc0u | (c >> 6u));
        put(0x80u | (c & 0x3fu));
    } else {
        put(0xe0u | (c >> 12u));
        put(0x80u | ((c >> 6u) & 0x3fu));
        put(0x80u | (c & 0x3fu));
    }
}

/// "\U+0105" at `at`: its character, or nullopt.
std::optional<std::uint32_t> unicodeEscape(std::string_view raw, std::size_t at) {
    if (raw.substr(at, 3) != "\\U+" || raw.size() < at + 7) {
        return std::nullopt;
    }
    std::uint32_t code = 0;
    const char* first = raw.data() + at + 3;
    const auto [end, error] = std::from_chars(first, first + 4, code, 16);
    if (error != std::errc{} || end != first + 4) {
        return std::nullopt;
    }
    return code;
}

bool isDigit(char c) {
    return std::isdigit(static_cast<unsigned char>(c)) != 0;
}

/// "%%x" at `at`: appends its meaning and returns its length, 0 if none.
/// The codes of lines go to `format` when there is one.
std::size_t percentCode(std::string_view raw, std::size_t at, std::string& out, geo::TextFormat* format = nullptr) {
    if (raw.substr(at, 2) != "%%" || at + 2 >= raw.size()) {
        return 0;
    }
    switch (raw[at + 2]) {
        case 'c': case 'C': out += "Ø"; return 3;
        case 'd': case 'D': out += "°"; return 3;
        case 'p': case 'P': out += "±"; return 3;
        case '%': out += '%'; return 3;
        case 'u': case 'U': case 'o': case 'O': case 'k': case 'K':
            if (format != nullptr) {
                const char line = raw[at + 2];
                bool& on = line == 'u' || line == 'U' ? format->underline : line == 'o' || line == 'O' ? format->overline
                                                                                              : format->strikethrough;
                on = !on;
            }
            return 3;
        default: break;
    }
    const auto digits = raw.substr(at + 2, 3);
    if (digits.size() == 3 && isDigit(digits[0]) && isDigit(digits[1]) && isDigit(digits[2])) {
        appendUtf8(out, static_cast<std::uint32_t>((digits[0] - '0') * 100 + (digits[1] - '0') * 10 + (digits[2] - '0')));
        return 5;
    }
    return 0;
}

constexpr double kScriptHeight = 0.7; // of raised letters, as AutoCAD writes them

/// Letters with their formats, as they are read.
struct Pieces {
    std::string content{};
    std::vector<geo::TextRun> runs{};

    void add(std::string_view letters, const geo::TextFormat& format) {
        const auto from = content.size();
        content += letters;
        if (letters.empty() || format.isPlain()) {
            return;
        }
        if (!runs.empty() && runs.back().to == from && runs.back().format == format) {
            runs.back().to = content.size();
        } else {
            runs.push_back({from, content.size(), format});
        }
    }
};

} // namespace

std::string fontFileOf(std::string_view family) {
    const auto it = std::ranges::find_if(kFontFiles, [&](const FontFile& f) { return sameName(f.family, family); });
    return it != kFontFiles.end() ? std::string{it->file} : std::string{family} + ".ttf";
}

std::string familyOfFontFile(std::string_view path) {
    const auto slash = path.find_last_of("\\/");
    const auto file = slash == std::string_view::npos ? path : path.substr(slash + 1);
    const auto it = std::ranges::find_if(kFontFiles, [&](const FontFile& f) { return sameName(f.file, file); });
    if (it != kFontFiles.end()) {
        return std::string{it->family};
    }
    const auto dot = file.rfind('.');
    if (dot != std::string_view::npos && sameName(file.substr(dot), ".shx")) {
        return "Simplex";
    }
    const auto stem = file.substr(0, dot);
    return stem.empty() ? geo::TextStyle{}.font : std::string{stem};
}

geo::Angle obliqueFrom(double degrees) {
    const double symmetric = geo::Angle::fromDegrees(degrees).normalizedSymmetric().degrees();
    return geo::Angle::fromDegrees(std::clamp(symmetric, -geo::kMaxObliqueDegrees, geo::kMaxObliqueDegrees));
}


std::string plainFromText(std::string_view raw) {
    std::string out;
    for (std::size_t i = 0; i < raw.size();) {
        if (const auto code = unicodeEscape(raw, i)) {
            appendUtf8(out, *code);
            i += 7;
        } else if (const auto length = percentCode(raw, i, out); length > 0) {
            i += length;
        } else {
            out += raw[i++];
        }
    }
    return out;
}

std::string textFromPlain(std::string_view plain) {
    std::string out;
    for (std::size_t i = 0; i < plain.size(); ++i) {
        // Only a doubled percent sign would be read as a code.
        if (plain.substr(i, 2) == "%%") {
            out += "%%%%%%";
            ++i;
        } else {
            out += plain[i];
        }
    }
    return out;
}

void readText(std::string_view raw, geo::Text& text) {
    Pieces out;
    geo::TextFormat format;
    for (std::size_t i = 0; i < raw.size();) {
        std::string letter;
        if (const auto code = unicodeEscape(raw, i)) {
            appendUtf8(letter, *code);
            i += 7;
        } else if (const auto length = percentCode(raw, i, letter, &format); length > 0) {
            i += length;
        } else {
            letter = raw[i++];
        }
        out.add(letter, format);
    }
    text.content = std::move(out.content);
    text.setRuns(std::move(out.runs));
}

std::string writeText(const geo::Text& text) {
    std::string out;
    geo::TextFormat now;
    const auto change = [&](const geo::TextFormat& to) {
        out += now.underline != to.underline ? "%%u" : "";
        out += now.overline != to.overline ? "%%o" : "";
        out += now.strikethrough != to.strikethrough ? "%%k" : "";
        now = to;
    };
    const std::string_view all{text.content};
    std::size_t at = 0;
    for (const auto& run : text.runs) {
        if (run.from > at) {
            change({});
            out += textFromPlain(all.substr(at, run.from - at));
        }
        change(run.format);
        out += textFromPlain(all.substr(run.from, run.to - run.from));
        at = run.to;
    }
    if (at < all.size()) {
        change({});
        out += textFromPlain(all.substr(at));
    }
    return out;
}

bool fitsText(const geo::Text& text) noexcept {
    return text.columnWidth <= 0.0 && !text.content.contains('\n')
        && std::ranges::all_of(text.runs, [](const geo::TextRun& run) {
               auto rest = run.format;
               rest.underline = rest.overline = rest.strikethrough = false;
               return rest.isPlain();
           });
}

namespace {

/// "\S1^ 2;" from after the "S": a raised or lowered text when one side is
/// empty, else "1/2". Returns where the code ends.
std::size_t addStack(std::string_view raw, std::size_t i, const geo::TextFormat& format, Pieces& out) {
    std::string sides[2];
    int side = 0;
    char bar = '/';
    for (; i < raw.size() && raw[i] != ';'; ++i) {
        if (raw[i] == '\\' && i + 1 < raw.size()) {
            if (const auto code = unicodeEscape(raw, i)) {
                appendUtf8(sides[side], *code);
                i += 6;
            } else {
                sides[side] += raw[++i];
            }
        } else if (side == 0 && std::string_view{"^/#"}.contains(raw[i])) {
            bar = raw[i];
            side = 1;
        } else {
            sides[side] += raw[i];
        }
    }
    const auto blank = [](const std::string& s) { return s.find_first_not_of(' ') == std::string::npos; };
    if (bar == '^' && side == 1 && blank(sides[0]) != blank(sides[1])) {
        const bool raised = blank(sides[1]);
        auto small = format;
        small.script = raised ? geo::TextScript::Super : geo::TextScript::Sub;
        small.heightFactor /= kScriptHeight;
        const auto& letters = sides[raised ? 0 : 1];
        // "^ 2": the space only keeps "^2" from being a code of its own.
        out.add(!raised && letters.starts_with(' ') ? letters.substr(1) : letters, small);
    } else {
        out.add(side == 0 ? sides[0] : sides[0] + '/' + (sides[1].starts_with(' ') ? sides[1].substr(1) : sides[1]), format);
    }
    return std::min(i + 1, raw.size());
}

/// "\H2.5;" and the like: `code` with its value.
void applyCode(char code, std::string_view value, double textHeight, geo::TextFormat& format) {
    double number = 0.0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), number);
    const bool valid = error == std::errc{};
    const bool relative = valid && end != value.data() + value.size() && (*end == 'x' || *end == 'X');
    switch (code) {
        case 'C':
            if (valid && number >= 1.0 && number <= 255.0) {
                const auto rgb = aciToRgb(static_cast<int>(number));
                format.color = geo::Rgb{rgb.r, rgb.g, rgb.b};
            } else {
                format.color.reset(); // by layer or by block: like the object
            }
            break;
        case 'c':
            if (valid && number >= 0.0) {
                const auto bgr = static_cast<std::uint32_t>(number);
                const auto part = [&](unsigned shift) { return static_cast<std::uint8_t>(bgr >> shift & 0xffu); };
                format.color = geo::Rgb{part(0), part(8), part(16)};
            }
            break;
        case 'F': case 'f': {
            const auto family = value.substr(0, value.find('|'));
            if (!family.empty()) {
                const bool shape = code == 'F' && !family.contains('.');
                format.font = code == 'F' ? familyOfFontFile(std::string{family} + (shape ? ".shx" : "")) : std::string{family};
            }
            format.bold = value.contains("|b1");
            format.italic = value.contains("|i1");
            break;
        }
        case 'H':
            if (valid && number > 0.0) {
                format.heightFactor = relative ? format.heightFactor * number : number / textHeight;
            }
            break;
        case 'Q':
            if (valid) {
                format.oblique = obliqueFrom(number);
            }
            break;
        case 'T':
            if (valid && number > 0.0) {
                format.tracking = number;
            }
            break;
        case 'W':
            if (valid && number > 0.0) {
                format.widthFactor = number;
            }
            break;
        default: break; // \A and \p: the place of paragraphs
    }
}

Pieces parseMText(std::string_view raw, double textHeight) {
    Pieces out;
    geo::TextFormat format;
    std::vector<geo::TextFormat> outer; // of the open braces
    std::size_t i = 0;
    while (i < raw.size()) {
        const char c = raw[i];
        if (c == '{') {
            outer.push_back(format);
            ++i;
            continue;
        }
        if (c == '}') {
            if (!outer.empty()) {
                format = std::move(outer.back());
                outer.pop_back();
            }
            ++i;
            continue;
        }
        std::string letter;
        if (raw.substr(i, 2) == "^I") {
            out.add(" ", format);
            i += 2;
            continue;
        }
        if (raw.substr(i, 2) == "^J" || raw.substr(i, 2) == "^M") {
            out.add(raw[i + 1] == 'J' ? "\n" : "", format);
            i += 2;
            continue;
        }
        if (const auto length = percentCode(raw, i, letter); length > 0) {
            out.add(letter, format);
            i += length;
            continue;
        }
        if (c != '\\' || i + 1 >= raw.size()) {
            out.add(raw.substr(i, 1), format);
            ++i;
            continue;
        }
        if (const auto code = unicodeEscape(raw, i)) {
            appendUtf8(letter, *code);
            out.add(letter, format);
            i += 7;
            continue;
        }
        const char code = raw[i + 1];
        i += 2;
        switch (code) {
            case 'P': case 'X': case 'N': out.add("\n", format); break;
            case '~': out.add("\u00a0", format); break;
            case '\\': case '{': case '}': out.add(std::string_view{&code, 1}, format); break;
            case 'L': case 'l': format.underline = code == 'L'; break;
            case 'O': case 'o': format.overline = code == 'O'; break;
            case 'K': case 'k': format.strikethrough = code == 'K'; break;
            case 'S': i = addStack(raw, i, format, out); break;
            case 'A': case 'C': case 'c': case 'F': case 'f': case 'H': case 'p': case 'Q': case 'T': case 'W': {
                const auto end = std::min(raw.find(';', i), raw.size());
                applyCode(code, raw.substr(i, end - i), textHeight, format);
                i = std::min(end + 1, raw.size());
                break;
            }
            default:
                out.add("\\", format);
                out.add(std::string_view{&code, 1}, format);
                break;
        }
    }
    return out;
}

std::string codesOf(const geo::TextFormat& format, const geo::Text& text) {
    std::string out;
    if (format.font || format.bold || format.italic) {
        const auto& family = format.font ? *format.font : text.style.font;
        const auto file = fontFileOf(family);
        out += file.ends_with(".shx") && !format.bold && !format.italic
            ? std::format("\\F{};", file)
            : std::format("\\f{}|b{}|i{};", family, format.bold ? 1 : 0, format.italic ? 1 : 0);
    }
    const double height = format.heightFactor * (format.script == geo::TextScript::None ? 1.0 : kScriptHeight);
    if (!geo::isClose(height, 1.0)) {
        out += std::format("\\H{:.6g}x;", height);
    }
    if (format.color) {
        const model::ColorRgb color{format.color->r, format.color->g, format.color->b};
        out += isAciColor(color) ? std::format("\\C{};", nearestAci(color))
                                 : std::format("\\c{};", color.b << 16 | color.g << 8 | color.r);
    }
    if (format.widthFactor) {
        out += std::format("\\W{};", *format.widthFactor);
    }
    if (format.oblique) {
        out += std::format("\\Q{:.10g};", format.oblique->degrees());
    }
    if (!geo::isClose(format.tracking, 1.0)) {
        out += std::format("\\T{};", format.tracking);
    }
    out += format.underline ? "\\L" : "";
    out += format.overline ? "\\O" : "";
    out += format.strikethrough ? "\\K" : "";
    return out;
}

/// The letters of a raised or lowered part, line by line.
std::string stacked(std::string_view letters, geo::TextScript script) {
    std::string out;
    for (std::size_t from = 0; from <= letters.size();) {
        const auto end = std::min(letters.find('\n', from), letters.size());
        std::string side;
        for (const char c : letters.substr(from, end - from)) {
            side += std::string_view{"\\;^/#{}"}.contains(c) ? "\\" : "";
            side += c;
        }
        if (!side.empty()) {
            out += script == geo::TextScript::Super ? "\\S" + side + "^ ;" : "\\S^ " + side + ";";
        }
        out += end < letters.size() ? "\\P" : "";
        from = end + 1;
    }
    return out;
}

} // namespace

std::string plainFromMText(std::string_view raw) {
    return parseMText(raw, 1.0).content;
}

void readMText(std::string_view raw, geo::Text& text) {
    auto parsed = parseMText(raw, text.height > 0.0 ? text.height : 1.0);
    text.content = std::move(parsed.content);
    for (auto& run : parsed.runs) {
        if (run.format.font == text.style.font) {
            run.format.font.reset();
        }
    }
    text.setRuns(parsed.runs);
    text.adoptCommonFormat();
}

std::string mtextFromPlain(std::string_view plain) {
    std::string out;
    for (std::size_t i = 0; i < plain.size(); ++i) {
        const char c = plain[i];
        if (c == '\n') {
            out += "\\P";
        } else if (c == '\\' || c == '{' || c == '}') {
            out += '\\';
            out += c;
        } else if (plain.substr(i, 2) == "%%") {
            out += "%%%%%%";
            ++i;
        } else {
            out += c;
        }
    }
    return out;
}

std::string writeMText(const geo::Text& text) {
    std::string out;
    // Raised and lowered letters stand around the middle of the line.
    const bool scripts = std::ranges::any_of(text.runs, [](const auto& run) { return run.format.script != geo::TextScript::None; });
    out += scripts ? "\\A1;" : "";
    if (text.widthFactor) {
        out += std::format("\\W{};", *text.widthFactor);
    }
    if (text.oblique) {
        out += std::format("\\Q{};", text.oblique->degrees());
    }
    const std::string_view all{text.content};
    std::size_t at = 0;
    for (const auto& run : text.runs) {
        out += mtextFromPlain(all.substr(at, run.from - at));
        const auto letters = all.substr(run.from, run.to - run.from);
        out += '{' + codesOf(run.format, text);
        out += run.format.script == geo::TextScript::None ? mtextFromPlain(letters) : stacked(letters, run.format.script);
        out += '}';
        at = run.to;
    }
    return out + mtextFromPlain(all.substr(at));
}

} // namespace microcad::io::dxf
