#include "Xml.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <iterator>

namespace pongocad::io::geo {

namespace {

constexpr auto kNone = std::string_view::npos;
constexpr std::string_view kSpaces{" \t\r\n"};
constexpr std::string_view kCData{"<![CDATA["};

enum class Markup { Begin, End, Whole, Other };

struct Tag {
    Markup kind{Markup::Other};
    std::string_view text{}; ///< between the brackets
    std::size_t after{0};
};

std::size_t after(std::string_view text, std::size_t from, std::string_view ending) noexcept {
    const auto at = text.find(ending, from);
    return at == kNone ? kNone : at + ending.size();
}

/// The end of a tag; brackets may stand within quotes.
std::size_t tagEnd(std::string_view text, std::size_t from) noexcept {
    for (auto at = text.find_first_of("\"'>", from); at != kNone; at = text.find_first_of("\"'>", at + 1)) {
        if (text[at] == '>') {
            return at;
        }
        at = text.find(text[at], at + 1);
        if (at == kNone) {
            break;
        }
    }
    return kNone;
}

/// The next thing in brackets; nullopt when there is none, or it has no end.
std::optional<Tag> nextTag(std::string_view text, std::size_t from) noexcept {
    const auto at = text.find('<', from);
    if (at == kNone) {
        return std::nullopt;
    }
    const auto rest = text.substr(at);
    std::size_t end = kNone;
    if (rest.starts_with("<!--")) {
        end = after(text, at + 4, "-->");
    } else if (rest.starts_with(kCData)) {
        end = after(text, at, "]]>");
    } else if (rest.starts_with("<?")) {
        end = after(text, at, "?>");
    } else if (rest.starts_with("<!")) {
        const auto list = text.find_first_of("[>", at);
        end = list != kNone && text[list] == '[' ? after(text, list, "]>") : after(text, at, ">");
    } else {
        const auto close = tagEnd(text, at + 1);
        if (close == kNone) {
            return std::nullopt;
        }
        const auto inner = text.substr(at + 1, close - at - 1);
        if (inner.starts_with('/')) {
            return Tag{Markup::End, inner, close + 1};
        }
        if (inner.ends_with('/')) {
            return Tag{Markup::Whole, inner.substr(0, inner.size() - 1), close + 1};
        }
        return Tag{Markup::Begin, inner, close + 1};
    }
    return end == kNone ? std::nullopt : std::optional{Tag{Markup::Other, {}, end}};
}

std::string_view local(std::string_view name) noexcept {
    const auto prefix = name.rfind(':');
    return prefix == kNone ? name : name.substr(prefix + 1);
}

XmlElement elementOf(const Tag& tag) noexcept {
    const auto end = std::min(tag.text.find_first_of(kSpaces), tag.text.size());
    return {local(tag.text.substr(0, end)), tag.text.substr(end), {}};
}

std::string_view trimmed(std::string_view text) noexcept {
    const auto from = text.find_first_not_of(kSpaces);
    return from == kNone ? std::string_view{} : text.substr(from, text.find_last_not_of(kSpaces) - from + 1);
}

/// What stands between `&` and `;`.
std::optional<char32_t> letterOf(std::string_view name) noexcept {
    struct Known {
        std::string_view name;
        char32_t letter;
    };
    constexpr Known kKnown[]{{"amp", U'&'}, {"lt", U'<'}, {"gt", U'>'}, {"quot", U'"'}, {"apos", U'\''}};
    if (const auto* const known = std::ranges::find(kKnown, name, &Known::name); known != std::end(kKnown)) {
        return known->letter;
    }
    if (!name.starts_with('#')) {
        return std::nullopt;
    }
    name.remove_prefix(1);
    const bool hex = name.starts_with('x');
    if (hex) {
        name.remove_prefix(1);
    }
    std::uint32_t code = 0;
    const auto read = std::from_chars(name.data(), name.data() + name.size(), code, hex ? 16 : 10);
    const bool whole = read.ec == std::errc{} && read.ptr == name.data() + name.size();
    const bool isLetter = code >= 0x20 && code <= 0x10ffff && (code < 0xd800 || code > 0xdfff);
    return whole ? std::optional{isLetter ? static_cast<char32_t>(code) : U' '} : std::nullopt;
}

} // namespace

std::optional<XmlElement> takeTag(std::string_view& rest) noexcept {
    while (const auto tag = nextTag(rest, 0)) {
        rest.remove_prefix(tag->after);
        if (tag->kind == Markup::Begin || tag->kind == Markup::Whole) {
            return elementOf(*tag);
        }
    }
    rest = {};
    return std::nullopt;
}

std::optional<XmlElement> takeElement(std::string_view& rest) noexcept {
    std::size_t at = 0;
    std::size_t begin = 0;
    std::size_t depth = 0;
    XmlElement out;
    while (const auto tag = nextTag(rest, at)) {
        const auto before = at;
        at = tag->after;
        if (tag->kind == Markup::Other) {
            continue;
        }
        if (tag->kind != Markup::End && depth == 0) {
            out = elementOf(*tag);
            begin = at;
        }
        if (tag->kind == Markup::Begin) {
            ++depth;
        } else if (tag->kind == Markup::End) {
            if (depth == 0) {
                break;
            }
            --depth;
        }
        if (depth == 0) {
            if (tag->kind == Markup::End) {
                out.inside = rest.substr(begin, rest.find('<', before) - begin);
            }
            rest.remove_prefix(at);
            return out;
        }
    }
    rest = {};
    return std::nullopt;
}

std::string_view attribute(const XmlElement& element, std::string_view name) noexcept {
    auto rest = element.attributes;
    while (true) {
        const auto equals = rest.find('=');
        const auto open = equals == kNone ? kNone : rest.find_first_of("\"'", equals);
        const auto close = open == kNone ? kNone : rest.find(rest[open], open + 1);
        if (close == kNone) {
            return {};
        }
        if (local(trimmed(rest.substr(0, equals))) == name) {
            return rest.substr(open + 1, close - open - 1);
        }
        rest.remove_prefix(close + 1);
    }
}

std::string xmlText(std::string_view written, Letters letters) {
    const auto utf8 = toUtf8(trimmed(written), letters);
    std::string out;
    std::string_view rest{utf8};
    while (!rest.empty()) {
        if (rest.starts_with(kCData)) {
            const auto end = std::min(rest.find("]]>"), rest.size());
            out += rest.substr(kCData.size(), end - kCData.size());
            rest.remove_prefix(std::min(end + 3, rest.size()));
            continue;
        }
        if (rest.front() == '<') { // a comment
            rest.remove_prefix(nextTag(rest, 0).value_or(Tag{Markup::Other, {}, rest.size()}).after);
            continue;
        }
        if (rest.front() == '&') {
            constexpr std::size_t kLongest = 12;
            const auto end = rest.substr(0, kLongest).find(';');
            if (const auto letter = end == kNone ? std::nullopt : letterOf(rest.substr(1, end - 1))) {
                appendUtf8(out, *letter);
                rest.remove_prefix(end + 1);
                continue;
            }
        }
        const auto next = std::min(rest.find_first_of("<&", 1), rest.size());
        out += rest.substr(0, next);
        rest.remove_prefix(next);
    }
    return out;
}

Letters lettersOfXml(std::string_view file) {
    const auto end = file.substr(0, 1000).find("?>");
    const auto tag = end == kNone ? std::string_view{} : file.substr(0, end);
    const auto name = attribute({{}, tag.substr(std::min(tag.find("<?xml"), tag.size())), {}}, "encoding");
    // The name of the first attribute has "<?xml" before it, and `encoding` is never the first one.
    return name.empty() ? Letters::Utf8 : lettersOf(name, 0);
}

} // namespace pongocad::io::geo
