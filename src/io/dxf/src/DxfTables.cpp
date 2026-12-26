#include "DxfTables.hpp"

#include "DxfRecords.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <map>
#include <numbers>
#include <span>
#include <unordered_map>
#include <utility>

namespace pongocad::io::dxf {

namespace geo = core::geometry;

namespace {

constexpr std::string_view kVersion = "TABLE2";
constexpr std::size_t kMostCells = 100'000;

template <typename T>
std::optional<T> numberFrom(std::string_view s) {
    T value{};
    s = trimmed(s);
    const auto end = s.data() + s.size();
    const auto read = std::from_chars(s.data(), end, value);
    return read.ec == std::errc{} && read.ptr == end ? std::optional{value} : std::nullopt;
}

bool sensible(int columns, int rows) {
    return columns > 0 && rows > 0 && static_cast<std::size_t>(columns) <= kMostCells / static_cast<std::size_t>(rows);
}

/// All there is to know about a table, one after another.
std::vector<std::string> fieldsOf(const PackedTable& packed) {
    const auto& t = packed.table;
    std::vector<std::string> out;
    const auto integer = [&](auto value) { out.push_back(std::to_string(value)); };
    const auto real = [&](double value) { out.push_back(std::format("{}", value)); };
    integer(t.columns.size());
    integer(t.rows.size());
    integer(t.merged.size());
    integer(packed.styled ? 1 : 0);
    integer(t.title ? 1 : 0);
    integer(t.header ? 1 : 0);
    integer(t.align ? static_cast<int>(*t.align) : -1);
    real(t.scale);
    out.push_back(t.style.name);
    out.push_back(t.style.textStyle.name);
    real(t.style.titleHeight);
    real(t.style.headerHeight);
    real(t.style.dataHeight);
    real(t.style.margin);
    integer(static_cast<int>(t.style.align));
    integer(static_cast<int>(t.style.borders));
    integer(t.style.decimals);
    out.emplace_back(1, t.style.decimalSeparator);
    std::ranges::for_each(t.columns, real);
    std::ranges::for_each(t.rows, real);
    for (const auto& b : t.merged) {
        integer(b.row);
        integer(b.column);
        integer(b.rows);
        integer(b.columns);
    }
    out.insert(out.end(), t.cells.begin(), t.cells.end());
    return out;
}

template <typename Text>
std::optional<PackedTable> fromFields(const std::vector<Text>& fields) {
    std::size_t next = 0;
    bool wrong = false;
    const auto text = [&]() -> std::string_view {
        if (next >= fields.size()) {
            wrong = true;
            return {};
        }
        return fields[next++];
    };
    const auto integer = [&](int least, int most) {
        const auto value = numberFrom<int>(text());
        wrong = wrong || !value || *value < least || *value > most;
        return wrong ? least : *value;
    };
    const auto real = [&] {
        const auto value = numberFrom<double>(text());
        wrong = wrong || !value;
        return value.value_or(0.0);
    };
    constexpr int kMost = static_cast<int>(kMostCells);
    PackedTable out;
    auto& t = out.table;
    const int columns = integer(1, kMost);
    const int rows = integer(1, kMost);
    const int merged = integer(0, kMost);
    out.styled = integer(0, 1) == 1;
    t.title = integer(0, 1) == 1;
    t.header = integer(0, 1) == 1;
    if (const int align = integer(-1, 2); align >= 0) {
        t.align = static_cast<geo::TextAlignH>(align);
    }
    t.scale = real();
    t.style.name = text();
    t.style.textStyle.name = text();
    t.style.titleHeight = real();
    t.style.headerHeight = real();
    t.style.dataHeight = real();
    t.style.margin = real();
    t.style.align = static_cast<geo::TextAlignH>(integer(0, 2));
    t.style.borders = static_cast<geo::TableBorders>(integer(0, 2));
    t.style.decimals = integer(0, 8);
    t.style.decimalSeparator = text() == "." ? '.' : ',';
    if (wrong || !sensible(columns, rows)
        || fields.size() - next != static_cast<std::size_t>(columns) + static_cast<std::size_t>(rows)
                + 4 * static_cast<std::size_t>(merged)
                + static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows)) {
        return std::nullopt;
    }
    std::generate_n(std::back_inserter(t.columns), columns, real);
    std::generate_n(std::back_inserter(t.rows), rows, real);
    for (int i = 0; i < merged; ++i) {
        geo::CellBlock b;
        for (auto* part : {&b.row, &b.column, &b.rows, &b.columns}) {
            *part = static_cast<std::size_t>(integer(0, kMost));
        }
        t.merged.push_back(b);
    }
    while (next < fields.size()) {
        t.cells.emplace_back(text());
    }
    return wrong ? std::nullopt : std::optional{std::move(out)};
}

/// nullopt for tables ours cannot show: with blocks in cells.
std::optional<PackedTable> fromAcadTable(const std::vector<Group>& record) {
    const auto begin = std::ranges::find_if(record, [](const Group& g) { return g.code == "100" && g.value == "AcDbTable"; });
    const auto firstCell = std::find_if(begin, record.end(), [](const Group& g) { return g.code == "171"; });
    const std::vector<Group> head(begin, firstCell);
    const auto rows = numberFrom<int>(first(head, "91"));
    const auto columns = numberFrom<int>(first(head, "92"));
    if (!rows || !columns || !sensible(*columns, *rows)) {
        return std::nullopt;
    }
    PackedTable packed;
    packed.styled = false;
    auto& out = packed.table;
    for (const auto& g : head) {
        if (g.code == "141" || g.code == "142") {
            const auto size = numberFrom<double>(g.value);
            if (!size) {
                return std::nullopt;
            }
            (g.code == "141" ? out.rows : out.columns).push_back(*size);
        }
    }
    const auto wide = static_cast<std::size_t>(*columns);
    if (out.rows.size() != static_cast<std::size_t>(*rows) || out.columns.size() != wide) {
        return std::nullopt;
    }
    std::vector<bool> covered;
    for (auto g = firstCell; g != record.end();) {
        const auto end = std::find_if(g + 1, record.end(), [](const Group& x) { return x.code == "171"; });
        std::string text;
        std::string shown; // of a number or a field
        geo::CellBlock block{out.cells.size() / wide, out.cells.size() % wide, 1, 1};
        covered.push_back(false);
        if (numberFrom<int>(g->value).value_or(0) == 2) {
            return std::nullopt;
        }
        for (; g != end; ++g) {
            if (g->code == "1" || g->code == "2" || g->code == "3") {
                text += g->value;
            } else if (g->code == "302" || g->code == "303") {
                shown += g->value;
            } else if (g->code == "173") {
                covered.back() = g->value != "0";
            } else if (g->code == "175" || g->code == "176") {
                const int count = std::clamp(numberFrom<int>(g->value).value_or(1), 1, static_cast<int>(kMostCells));
                (g->code == "175" ? block.columns : block.rows) = static_cast<std::size_t>(count);
            } else if (g->code == "170" && out.cells.size() >= wide) {
                const int align = (numberFrom<int>(g->value).value_or(1) - 1) % 3; // that of the last cell
                out.align = static_cast<geo::TextAlignH>(std::max(align, 0));
            }
        }
        out.cells.push_back(shown.empty() ? std::move(text) : std::move(shown));
        if (block == geo::CellBlock{0, 0, 1, wide} && wide > 1) {
            out.title = true;
        } else if (block.rows > 1 || block.columns > 1) {
            out.merged.push_back(block);
        }
    }
    if (out.cells.size() != out.rows.size() * wide) {
        return std::nullopt;
    }
    for (std::size_t i = 0; i < covered.size(); ++i) {
        if (covered[i]) {
            out.cells[i].clear();
        }
    }
    return packed; // tableOf() finds out whether the merged cells make sense
}

/// The parts of an ACAD_TABLE that an INSERT has too.
std::string asInsert(const std::vector<Group>& record) {
    std::string out = group(0, "INSERT");
    constexpr std::array<std::string_view, 9> kKept{"5", "8", "6", "62", "420", "370", "48", "60", "67"};
    for (const auto& g : record) {
        if (g.code == "100" && g.value == "AcDbBlockReference") {
            break;
        }
        if (std::ranges::contains(kKept, g.code)) {
            out += g.source;
        }
    }
    out += group(100, "AcDbBlockReference") + group(2, first(record, "2"));
    for (const auto* code : {"10", "20", "30", "210", "220", "230"}) {
        if (const auto value = first(record, code); !value.empty()) {
            out += group(std::atoi(code), value);
        }
    }
    const auto x = numberFrom<double>(first(record, "11")).value_or(1.0);
    const auto y = numberFrom<double>(first(record, "21")).value_or(0.0);
    return out + group(50, std::format("{}", std::atan2(y, x) * 180.0 / std::numbers::pi));
}

/// What follows an INSERT: only the layer matters to libdxfrw.
std::string asText(const std::vector<Group>& insert, const PackedTable& table) {
    std::string out = group(0, "TEXT") + group(8, first(insert, "8"));
    if (const auto space = first(insert, "67"); !space.empty()) {
        out += group(67, space);
    }
    return out + group(1, packTable(table));
}

/// At most `size` bytes, without cutting a character of UTF-8.
std::string_view firstPart(std::string_view s, std::size_t size) {
    if (s.size() <= size) {
        return s;
    }
    while (size > 1 && (static_cast<unsigned char>(s[size]) & 0xC0U) == 0x80U) {
        --size;
    }
    return s.substr(0, size);
}

/// The fields as groups 1000: "=" begins one, "+" goes on with it and "~n"
/// stands for n empty ones.
std::vector<std::string> piecesOf(const std::vector<std::string>& fields) {
    constexpr std::size_t kLongest = 240; // AutoCAD takes 255
    std::vector<std::string> out;
    std::size_t empty = 0;
    const auto endRun = [&] {
        if (empty > 0) {
            out.push_back("~" + std::to_string(std::exchange(empty, 0)));
        }
    };
    for (const auto& field : fields) {
        if (field.empty()) {
            ++empty;
            continue;
        }
        endRun();
        std::string_view rest = field;
        for (char sign = '='; !rest.empty(); sign = '+') {
            const auto part = firstPart(rest, kLongest);
            out.push_back(sign + std::string{part});
            rest.remove_prefix(part.size());
        }
    }
    endRun();
    return out;
}

std::optional<std::vector<std::string>> fieldsFrom(const std::vector<std::string_view>& pieces) {
    std::vector<std::string> out;
    for (const auto piece : pieces) {
        const auto rest = piece.empty() ? piece : piece.substr(1);
        if (piece.starts_with('=')) {
            out.emplace_back(rest);
        } else if (piece.starts_with('+') && !out.empty()) {
            out.back() += rest;
        } else if (const auto count = piece.starts_with('~') ? numberFrom<std::size_t>(rest) : std::nullopt;
                   count && *count <= kMostCells) {
            out.resize(out.size() + *count);
        } else {
            return std::nullopt;
        }
        if (out.size() > 7 * kMostCells) {
            return std::nullopt;
        }
    }
    return out;
}

/// The extended data of a table, in parts that fit in an object each.
std::vector<std::string> ownData(const PackedTable& table) {
    constexpr std::size_t kMost = 16'000; // AutoCAD takes 16 383
    std::vector<std::string> bodies(1);
    for (const auto& piece : piecesOf(fieldsOf(table))) {
        auto next = group(1000, piece);
        constexpr std::size_t kHead = 100; // for what comes before
        if (bodies.back().size() + next.size() + kHead > kMost) {
            bodies.emplace_back();
        }
        bodies.back() += next;
    }
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        bodies[i] = group(1001, kTableApplication) + group(1000, kVersion) + group(1070, std::to_string(i))
            + group(1070, std::to_string(bodies.size())) + bodies[i];
    }
    return bodies;
}

struct OwnPart {
    int index{0};
    int count{0};
    std::vector<std::string_view> pieces{};
};

/// The part of a table in the extended data of an object.
std::optional<OwnPart> ownPart(const std::vector<Group>& record) {
    const auto own = std::ranges::find_if(record, [](const Group& g) {
        return g.code == "1001" && isOurApplication(g.value);
    });
    const std::span rest{own, record.end()};
    if (rest.size() < 4 || rest[1].value != kVersion) {
        return std::nullopt;
    }
    const auto index = numberFrom<int>(rest[2].value);
    const auto count = numberFrom<int>(rest[3].value);
    if (!index || !count) {
        return std::nullopt;
    }
    OwnPart out{*index, *count, {}};
    for (const auto& g : rest.subspan(4)) {
        if (g.code != "1000") {
            break; // of another application
        }
        out.pieces.push_back(g.value);
    }
    return out;
}

} // namespace

std::string packTable(const PackedTable& packed) {
    std::string out{kMark};
    out += 'T';
    for (const auto& field : fieldsOf(packed)) {
        (out += kSeparator) += field;
    }
    return out;
}

std::optional<PackedTable> unpackTable(std::string_view text) {
    if (!text.starts_with(std::string{kMark, 'T', kSeparator})) {
        return std::nullopt;
    }
    std::vector<std::string_view> fields;
    for (std::size_t at = 3; at <= text.size();) {
        const auto end = std::min(text.find(kSeparator, at), text.size());
        fields.push_back(text.substr(at, end - at));
        at = end + 1;
    }
    return fromFields(fields);
}

std::string tablesAsTexts(const std::string& dxf) {
    const bool own = dxf.contains(kTableApplication) || dxf.contains(kOldTableApplication);
    if (!own && dxf.find("ACAD_TABLE") == std::string::npos) {
        return dxf;
    }
    // Parts of large tables, by the name of the block with the picture.
    std::unordered_map<std::string_view, std::map<int, std::vector<std::string_view>>> parts;
    if (own) {
        std::string_view block;
        eachRecord(dxf, [&](const std::vector<Group>& record) {
            if (isRecord(record, "BLOCK")) {
                block = first(record, "2");
            } else if (isRecord(record, "ENDBLK")) {
                block = {};
            } else if (!block.empty() && !isRecord(record, "INSERT")) {
                if (auto part = ownPart(record)) {
                    parts[block].try_emplace(part->index, std::move(part->pieces));
                }
            }
        });
    }
    std::string out;
    out.reserve(dxf.size());
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "ACAD_TABLE")) {
            out += asInsert(record);
            if (const auto table = fromAcadTable(record)) {
                out += asText(record, *table);
            }
            return;
        }
        for (const auto& g : record) {
            out += g.source;
        }
        auto part = isRecord(record, "INSERT") ? ownPart(record) : std::nullopt;
        if (!part || part->index != 0) {
            return;
        }
        if (part->count > 1) {
            const auto more = parts.find(first(record, "2"));
            if (more == parts.end() || more->second.size() != static_cast<std::size_t>(part->count - 1)) {
                return; // some are gone: the picture is left
            }
            for (const auto& [index, pieces] : more->second) {
                part->pieces.insert(part->pieces.end(), pieces.begin(), pieces.end());
            }
        }
        if (const auto fields = fieldsFrom(part->pieces)) {
            if (const auto table = fromFields(*fields)) {
                out += asText(record, *table);
            }
        }
    });
    return out;
}

std::string textsAsTables(const std::string& dxf) {
    if (dxf.find(kMark) == std::string::npos) {
        return dxf;
    }
    const auto tableIn = [](const std::vector<Group>& record) {
        return isRecord(record, "TEXT") ? unpackTable(first(record, "1")) : std::nullopt;
    };
    // Blocks come before most INSERTs, so the data is made first.
    std::unordered_map<std::string_view, std::vector<std::string>> data;
    std::unordered_map<std::string_view, std::size_t> objects; // in every block
    std::string_view insert;
    std::string_view block;
    const auto isObject = [](const std::vector<Group>& record) {
        return isRecord(record, "LINE") || isRecord(record, "MTEXT");
    };
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "BLOCK")) {
            block = first(record, "2");
        } else if (isRecord(record, "ENDBLK")) {
            block = {};
        } else if (isRecord(record, "INSERT")) {
            insert = first(record, "2");
        } else if (!block.empty() && isObject(record)) {
            ++objects[block];
        }
        if (const auto table = tableIn(record)) {
            data[insert] = ownData(*table);
        }
    });
    std::string out;
    out.reserve(dxf.size());
    std::size_t next = 0;
    const std::vector<std::string>* rest = nullptr; // for the objects of this block
    insert = {};
    const auto fits = [&](std::string_view name) {
        const auto it = data.find(name);
        // With too few objects only the picture is left.
        return it != data.end() && it->second.size() <= objects[name] + 1 ? &it->second : nullptr;
    };
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (tableIn(record)) {
            if (const auto* parts = fits(insert)) {
                out += parts->front();
            }
            return;
        }
        for (const auto& g : record) {
            out += g.source;
        }
        if (isRecord(record, "INSERT")) {
            insert = first(record, "2");
        } else if (isRecord(record, "BLOCK")) {
            rest = fits(first(record, "2"));
            next = 1;
        } else if (isRecord(record, "ENDBLK")) {
            rest = nullptr;
        } else if (rest != nullptr && next < rest->size() && isObject(record)) {
            out += (*rest)[next++];
        }
    });
    return out;
}

} // namespace pongocad::io::dxf
