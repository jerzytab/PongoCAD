#include "DxfAttributes.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <format>
#include <utility>
#include <vector>

namespace microcad::io::dxf {

namespace {

// Control characters, which DXF texts cannot hold.
constexpr char kMark = '\x1e';
constexpr char kSeparator = '\x1f';
constexpr std::string_view kKinds = "DVE";

constexpr int kHidden = 1;   // bits of group 70
constexpr int kConstant = 2;

/// Views into the file.
struct Group {
    std::string_view code;
    std::string_view value;
    std::string_view source; ///< both lines as they are
};

std::string_view trimmed(std::string_view s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    return first == std::string_view::npos ? std::string_view{} : s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}

/// Without the end of the line: spaces belong to texts.
std::string_view withoutEnd(std::string_view s) {
    while (s.ends_with('\n') || s.ends_with('\r')) {
        s.remove_suffix(1);
    }
    return s;
}

std::string group(int code, std::string_view value) {
    return std::format("{:3}\n{}\n", code, value);
}

/// Calls visit(groups) for every record: a group 0 and what follows it.
template <typename Visit>
void eachRecord(const std::string& dxf, Visit visit) {
    const std::string_view all{dxf};
    std::size_t at = 0;
    const auto nextLine = [&] {
        const auto end = std::min(all.find('\n', at), all.size() - 1);
        const auto line = all.substr(at, end - at + 1);
        at = end + 1;
        return line;
    };
    std::vector<Group> record;
    while (at < all.size()) {
        const std::size_t start = at;
        const auto code = trimmed(nextLine());
        const auto value = at < all.size() ? nextLine() : std::string_view{};
        if (code == "0" && !record.empty()) {
            visit(record);
            record.clear();
        }
        record.push_back({code, code == "1" || code == "2" || code == "3" ? withoutEnd(value) : trimmed(value),
                          all.substr(start, at - start)});
    }
    if (!record.empty()) {
        visit(record);
    }
}

bool isRecord(const std::vector<Group>& record, std::string_view type) {
    return record.front().code == "0" && record.front().value == type;
}

/// The value of the first group `code`; empty if there is none.
std::string_view first(const std::vector<Group>& record, std::string_view code) {
    const auto it = std::ranges::find(record, code, &Group::code);
    return it != record.end() ? it->value : std::string_view{};
}

} // namespace

std::string packAttribute(const PackedAttribute& attribute) {
    const int flags = (attribute.hidden ? kHidden : 0) | (attribute.constant ? kConstant : 0);
    std::string out{kMark};
    out += kKinds[static_cast<std::size_t>(attribute.kind)];
    out += static_cast<char>('0' + flags);
    for (const auto* part : {&attribute.tag, &attribute.prompt, &attribute.value}) {
        out += kSeparator;
        out += *part;
    }
    return out;
}

std::optional<PackedAttribute> unpackAttribute(std::string_view text) {
    if (text.size() < 4 || text[0] != kMark || text[3] != kSeparator) {
        return std::nullopt;
    }
    const auto kind = kKinds.find(text[1]);
    const auto prompt = text.find(kSeparator, 4);
    const auto value = prompt != std::string_view::npos ? text.find(kSeparator, prompt + 1) : prompt;
    if (kind == std::string_view::npos || value == std::string_view::npos) {
        return std::nullopt;
    }
    const int flags = text[2] - '0';
    return PackedAttribute{
        static_cast<PackedAttribute::Kind>(kind), std::string{text.substr(4, prompt - 4)},
        std::string{text.substr(prompt + 1, value - prompt - 1)}, std::string{text.substr(value + 1)},
        (flags & kHidden) != 0, (flags & kConstant) != 0
    };
}

std::string attributesAsTexts(const std::string& dxf) {
    if (dxf.find("ATTDEF") == std::string::npos && dxf.find("ATTRIB") == std::string::npos) {
        return dxf;
    }
    std::string out;
    out.reserve(dxf.size());
    eachRecord(dxf, [&](std::vector<Group>& record) {
        const bool definition = isRecord(record, "ATTDEF");
        if (!definition && !isRecord(record, "ATTRIB")) {
            for (const auto& g : record) {
                out += g.source;
            }
            return;
        }
        // Data for values of many lines; repeats the codes used here.
        const auto extra = std::ranges::find_if(record, [](const Group& g) { return g.code == "100" && g.value == "AcDbXrecord"; });
        record.erase(extra, record.end());

        const int flags = std::atoi(std::string{first(record, "70")}.c_str());
        PackedAttribute attribute;
        attribute.kind = definition ? PackedAttribute::Kind::Definition : PackedAttribute::Kind::Value;
        attribute.tag = trimmed(first(record, "2"));
        attribute.prompt = first(record, "3");
        attribute.value = first(record, "1");
        attribute.hidden = (flags & kHidden) != 0;
        attribute.constant = (flags & kConstant) != 0;
        out += group(0, "TEXT");
        constexpr std::array<std::string_view, 8> kDropped{"0", "1", "2", "3", "70", "73", "100", "280"};
        for (const auto& g : record) {
            if (g.code == "74") {
                out += group(73, g.value); // the vertical alignment; 73 was the length of the field
            } else if (!std::ranges::contains(kDropped, g.code)) {
                out += g.source;
            }
        }
        // Last: libdxfrw loses the first group of the first object in a block.
        out += group(1, packAttribute(attribute));
    });
    return out;
}

std::string textsAsAttributes(const std::string& dxf) {
    if (dxf.find(kMark) == std::string::npos) {
        return dxf;
    }
    std::string out;
    out.reserve(dxf.size() + dxf.size() / 8);
    // An INSERT says whether values follow, so it waits for the next record.
    std::vector<Group> insert;
    const auto writeInsert = [&](bool withValues) {
        for (const auto& g : insert) {
            out += g.source;
            if (withValues && g.code == "100" && g.value == "AcDbBlockReference") {
                out += group(66, "1");
            }
        }
        insert.clear();
    };
    std::string owner; // handle of the last INSERT
    eachRecord(dxf, [&](std::vector<Group>& record) {
        const auto attribute = isRecord(record, "TEXT") ? unpackAttribute(first(record, "1")) : std::nullopt;
        using Kind = PackedAttribute::Kind;
        writeInsert(attribute && attribute->kind == Kind::Value);
        if (isRecord(record, "INSERT")) {
            owner = first(record, "5");
            insert = std::move(record);
            return;
        }
        if (!attribute) {
            for (const auto& g : record) {
                out += g.source;
            }
            return;
        }
        if (attribute->kind == Kind::End) {
            out += group(0, "SEQEND") + group(5, first(record, "5")) + group(330, owner) + group(100, "AcDbEntity");
            out += first(record, "67").empty() ? std::string{} : group(67, "1");
            out += group(8, first(record, "8"));
            return;
        }
        const bool definition = attribute->kind == Kind::Definition;
        const int flags = (attribute->hidden ? kHidden : 0) | (attribute->constant ? kConstant : 0);
        out += group(0, definition ? "ATTDEF" : "ATTRIB");
        bool textBegun = false;
        for (const auto& g : record) {
            if (g.code == "0") {
                continue;
            }
            if (g.code == "1") {
                out += group(1, attribute->value);
            } else if (g.code == "5" && !definition) {
                out += std::string{g.source} + group(330, owner);
            } else if (g.code == "73") {
                out += group(74, g.value);
            } else if (g.code == "100" && g.value == "AcDbText" && std::exchange(textBegun, true)) {
                out += group(100, definition ? "AcDbAttributeDefinition" : "AcDbAttribute");
                out += definition ? group(3, attribute->prompt) : std::string{};
                out += group(2, attribute->tag) + group(70, std::to_string(flags));
            } else {
                out += g.source;
            }
        }
    });
    writeInsert(false);
    return out;
}

} // namespace microcad::io::dxf
