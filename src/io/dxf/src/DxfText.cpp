#include <opencad2d/io/dxf/DxfText.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <format>
#include <optional>

namespace opencad2d::io::dxf {

namespace {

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
std::size_t percentCode(std::string_view raw, std::size_t at, std::string& out) {
    if (raw.substr(at, 2) != "%%" || at + 2 >= raw.size()) {
        return 0;
    }
    switch (raw[at + 2]) {
        case 'c': case 'C': out += "Ø"; return 3;
        case 'd': case 'D': out += "°"; return 3;
        case 'p': case 'P': out += "±"; return 3;
        case '%': out += '%'; return 3;
        case 'u': case 'U': case 'o': case 'O': case 'k': case 'K': return 3;
        default: break;
    }
    const auto digits = raw.substr(at + 2, 3);
    if (digits.size() == 3 && isDigit(digits[0]) && isDigit(digits[1]) && isDigit(digits[2])) {
        appendUtf8(out, static_cast<std::uint32_t>((digits[0] - '0') * 100 + (digits[1] - '0') * 10 + (digits[2] - '0')));
        return 5;
    }
    return 0;
}

} // namespace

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

std::string plainFromMText(std::string_view raw) {
    std::string out;
    std::size_t i = 0;
    while (i < raw.size()) {
        const char c = raw[i];
        if (c == '{' || c == '}') {
            ++i;
            continue;
        }
        if (raw.substr(i, 2) == "^I") {
            out += ' ';
            i += 2;
            continue;
        }
        if (raw.substr(i, 2) == "^J" || raw.substr(i, 2) == "^M") {
            out += raw[i + 1] == 'J' ? "\n" : "";
            i += 2;
            continue;
        }
        if (const auto length = percentCode(raw, i, out); length > 0) {
            i += length;
            continue;
        }
        if (c != '\\' || i + 1 >= raw.size()) {
            out += c;
            ++i;
            continue;
        }
        if (const auto code = unicodeEscape(raw, i)) {
            appendUtf8(out, *code);
            i += 7;
            continue;
        }
        const char code = raw[i + 1];
        i += 2;
        switch (code) {
            case 'P': case 'X': case 'N':
                out += '\n';
                break;
            case '~':
                out += "\u00a0";
                break;
            case '\\': case '{': case '}':
                out += code;
                break;
            case 'L': case 'l': case 'O': case 'o': case 'K': case 'k':
                break;
            case 'S': {
                const auto end = std::min(raw.find(';', i), raw.size());
                for (const char s : raw.substr(i, end - i)) {
                    if (s == '^' || s == '#') {
                        out += '/';
                    } else if (s != '\\') {
                        out += s;
                    }
                }
                i = end + 1;
                break;
            }
            case 'A': case 'C': case 'c': case 'F': case 'f': case 'H': case 'p': case 'Q': case 'T': case 'W': {
                const auto end = raw.find(';', i);
                i = end == std::string_view::npos ? raw.size() : end + 1;
                break;
            }
            default:
                out += '\\';
                out += code;
                break;
        }
    }
    return out;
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

MTextShape shapeFromMText(std::string_view raw) {
    MTextShape shape;
    std::size_t i = 0;
    while (i < raw.size()) {
        if (raw[i] == '{' && raw.ends_with('}')) {
            ++i;
            continue;
        }
        if (raw[i] != '\\' || i + 1 >= raw.size()) {
            break;
        }
        const char code = raw[i + 1];
        if (std::string_view{"LlOoKk"}.contains(code)) {
            i += 2;
            continue;
        }
        const auto end = raw.find(';', i);
        if (!std::string_view{"ACcFfHpQTW"}.contains(code) || end == std::string_view::npos) {
            break;
        }
        double value = 0.0;
        const auto read = std::from_chars(raw.data() + i + 2, raw.data() + end, value);
        if (read.ec == std::errc{}) {
            if (code == 'W') {
                shape.widthFactor = value;
            } else if (code == 'Q') {
                shape.obliqueDegrees = value;
            }
        }
        i = end + 1;
    }
    return shape;
}

std::string mtextFromShape(const MTextShape& shape) {
    std::string out;
    if (shape.widthFactor) {
        out += std::format("\\W{};", *shape.widthFactor);
    }
    if (shape.obliqueDegrees) {
        out += std::format("\\Q{};", *shape.obliqueDegrees);
    }
    return out;
}

} // namespace opencad2d::io::dxf
