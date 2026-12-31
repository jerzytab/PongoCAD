#include "Machine.hpp"
#include "TextPattern.hpp"
#include "Utf8.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace pongocad::lisp {

namespace {

Value strcat(Machine& m, Arguments a) {
    std::string out;
    for (const auto& one : a) {
        out += m.string(one);
        if (out.size() > kLongestText) {
            Machine::fail("string too long");
        }
    }
    return m.text(std::move(out));
}

Value strlen(Machine& m, Arguments a) {
    std::size_t out = 0;
    for (const auto& one : a) {
        out += fromUtf8(m.string(one)).size();
    }
    return static_cast<std::int32_t>(out);
}

/// Characters are counted from one.
Value substr(Machine& m, Arguments a) {
    const auto text = fromUtf8(m.string(a[0]));
    const auto start = m.whole(a[1]);
    const auto length = a.size() == 3 ? m.whole(a[2]) : std::int32_t{0};
    if (start < 1 || length < 0) {
        m.badType("fixnump:", start < 1 ? a[1] : a[2]);
    }
    const auto from = std::min(static_cast<std::size_t>(start - 1), text.size());
    return m.text(toUtf8(std::u32string_view{text}.substr(from, a.size() == 3 ? static_cast<std::size_t>(length) : text.size())));
}

Value strcase(Machine& m, Arguments a) {
    auto text = fromUtf8(m.string(a[0]));
    const bool small = a.size() == 2 && !isNil(a[1]);
    for (auto& c : text) {
        c = small ? toLower(c) : toUpper(c);
    }
    return m.text(toUtf8(text));
}

Value wcmatch(Machine& m, Arguments a) { return m.truth(matches(fromUtf8(m.string(a[0])), fromUtf8(m.string(a[1])))); }

Value ascii(Machine& m, Arguments a) {
    const auto text = fromUtf8(m.string(a[0]));
    return text.empty() ? std::int32_t{0} : static_cast<std::int32_t>(text[0]);
}
Value chr(Machine& m, Arguments a) {
    std::string out;
    appendUtf8(out, static_cast<char32_t>(m.whole(a[0])));
    return m.text(std::move(out));
}
Value toList(Machine& m, Arguments a) {
    std::vector<Value> out;
    for (const char32_t c : fromUtf8(m.string(a[0]))) {
        out.emplace_back(static_cast<std::int32_t>(c));
    }
    return m.list(out);
}
Value fromList(Machine& m, Arguments a) {
    std::string out;
    for (const auto& one : m.items(a[0])) {
        appendUtf8(out, static_cast<char32_t>(m.whole(one)));
    }
    return m.text(std::move(out));
}

/// These count characters from nought.
Value search(Machine& m, Arguments a) {
    const auto text = fromUtf8(m.string(a[1]));
    const auto from = a.size() == 3 ? std::max(m.whole(a[2]), 0) : 0;
    const auto at = text.find(fromUtf8(m.string(a[0])), static_cast<std::size_t>(from));
    return at == std::u32string::npos ? Value{} : Value{static_cast<std::int32_t>(at)};
}
Value position(Machine& m, Arguments a) {
    const auto text = fromUtf8(m.string(a[1]));
    const auto c = static_cast<char32_t>(m.whole(a[0]));
    const auto from = static_cast<std::size_t>(a.size() > 2 && !isNil(a[2]) ? std::max(m.whole(a[2]), 0) : 0);
    const bool fromEnd = a.size() == 4 && !isNil(a[3]);
    const auto at = fromEnd ? text.rfind(c) : text.find(c, from);
    return at == std::u32string::npos || at < from ? Value{} : Value{static_cast<std::int32_t>(at)};
}
/// Only the first one.
Value replaced(Machine& m, Arguments a) {
    auto text = fromUtf8(m.string(a[2]));
    const auto old = fromUtf8(m.string(a[1]));
    const auto from = a.size() == 4 ? std::max(m.whole(a[3]), 0) : 0;
    const auto at = text.find(old, static_cast<std::size_t>(from));
    return at == std::u32string::npos ? a[2] : m.text(toUtf8(text.replace(at, old.size(), fromUtf8(m.string(a[0])))));
}
Value translated(Machine& m, Arguments a) {
    const auto from = fromUtf8(m.string(a[0]));
    const auto to = fromUtf8(m.string(a[1]));
    auto text = fromUtf8(m.string(a[2]));
    for (auto& c : text) {
        if (const auto at = from.find(c); at < to.size()) {
            c = to[at];
        }
    }
    return m.text(toUtf8(text));
}

Value trimmed(Machine& m, Arguments a, bool left, bool right) {
    const auto away = fromUtf8(m.string(a[0]));
    const auto text = fromUtf8(m.string(a[1]));
    const auto first = left ? text.find_first_not_of(away) : 0;
    const auto last = right ? text.find_last_not_of(away) : text.size() - 1;
    if (text.empty() || first == std::u32string::npos || last == std::u32string::npos) {
        return m.text({});
    }
    return m.text(toUtf8(std::u32string_view{text}.substr(first, last + 1 - first)));
}
Value trim(Machine& m, Arguments a) { return trimmed(m, a, true, true); }
Value trimLeft(Machine& m, Arguments a) { return trimmed(m, a, true, false); }
Value trimRight(Machine& m, Arguments a) { return trimmed(m, a, false, true); }

constexpr std::array kFunctions{
    Builtin{"STRCAT", 0, kAny, strcat},
    Builtin{"STRLEN", 0, kAny, strlen},
    Builtin{"SUBSTR", 2, 3, substr},
    Builtin{"STRCASE", 1, 2, strcase},
    Builtin{"WCMATCH", 2, 2, wcmatch},
    Builtin{"ASCII", 1, 1, ascii},
    Builtin{"CHR", 1, 1, chr},
    Builtin{"VL-STRING->LIST", 1, 1, toList},
    Builtin{"VL-LIST->STRING", 1, 1, fromList},
    Builtin{"VL-STRING-SEARCH", 2, 3, search},
    Builtin{"VL-STRING-POSITION", 2, 4, position},
    Builtin{"VL-STRING-SUBST", 3, 4, replaced},
    Builtin{"VL-STRING-TRANSLATE", 3, 3, translated},
    Builtin{"VL-STRING-TRIM", 2, 2, trim},
    Builtin{"VL-STRING-LEFT-TRIM", 2, 2, trimLeft},
    Builtin{"VL-STRING-RIGHT-TRIM", 2, 2, trimRight},
};

} // namespace

std::span<const Builtin> textFunctions() { return kFunctions; }

} // namespace pongocad::lisp
