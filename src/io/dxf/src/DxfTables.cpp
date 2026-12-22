#include "DxfTables.hpp"

#include "DxfRecords.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <numbers>
#include <span>
#include <utility>

namespace microcad::io::dxf {

namespace {

constexpr std::string_view kVersion = "TABLE1";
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

/// The table in the data of INSERTs that textsAsTables() wrote.
std::optional<PackedTable> fromOwnData(std::span<const Group> data) {
    std::size_t next = 0;
    const auto take = [&](std::string_view code) -> std::optional<std::string_view> {
        return next < data.size() && data[next].code == code ? std::optional{data[next++].value} : std::nullopt;
    };
    const auto integer = [&] { return numberFrom<int>(take("1070").value_or("")); };
    const auto real = [&] { return numberFrom<double>(take("1040").value_or("")); };
    if (take("1000") != kVersion) {
        return std::nullopt;
    }
    const auto columns = integer();
    const auto rows = integer();
    const auto title = integer();
    const auto align = integer();
    const auto height = real();
    const auto style = take("1000");
    if (!columns || !rows || !title || !align || !height || !style || !sensible(*columns, *rows)) {
        return std::nullopt;
    }
    PackedTable out;
    out.title = *title != 0;
    out.align = *align;
    out.textHeight = *height;
    out.style = *style;
    for (auto [sizes, count] : {std::pair{&out.columns, *columns}, std::pair{&out.rows, *rows}}) {
        for (int i = 0; i < count; ++i) {
            const auto size = real();
            if (!size) {
                return std::nullopt;
            }
            sizes->push_back(*size);
        }
    }
    // "=" begins a cell, "+" goes on with it.
    while (const auto part = take("1000")) {
        if (part->starts_with('=')) {
            out.cells.emplace_back(part->substr(1));
        } else if (part->starts_with('+') && !out.cells.empty()) {
            out.cells.back() += part->substr(1);
        } else {
            return std::nullopt;
        }
    }
    return out.cells.size() == out.columns.size() * out.rows.size() ? std::optional{std::move(out)} : std::nullopt;
}

/// nullopt for tables ours cannot show: with blocks in cells, or with cells
/// merged otherwise than into a title.
std::optional<PackedTable> fromAcadTable(const std::vector<Group>& record) {
    const auto begin = std::ranges::find_if(record, [](const Group& g) { return g.code == "100" && g.value == "AcDbTable"; });
    const auto firstCell = std::find_if(begin, record.end(), [](const Group& g) { return g.code == "171"; });
    const std::vector<Group> head(begin, firstCell);
    const auto rows = numberFrom<int>(first(head, "91"));
    const auto columns = numberFrom<int>(first(head, "92"));
    if (!rows || !columns || !sensible(*columns, *rows)) {
        return std::nullopt;
    }
    PackedTable out;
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
    for (auto g = firstCell; g != record.end();) {
        const auto end = std::find_if(g + 1, record.end(), [](const Group& x) { return x.code == "171"; });
        std::string text;
        std::string shown; // of a number or a field
        int across = 1;
        int down = 1;
        bool covered = false;
        const int type = numberFrom<int>(g->value).value_or(0);
        for (; g != end; ++g) {
            if (g->code == "1" || g->code == "2" || g->code == "3") {
                text += g->value;
            } else if (g->code == "302" || g->code == "303") {
                shown += g->value;
            } else if (g->code == "173") {
                covered = g->value != "0";
            } else if (g->code == "175") {
                across = numberFrom<int>(g->value).value_or(1);
            } else if (g->code == "176") {
                down = numberFrom<int>(g->value).value_or(1);
            } else if (g->code == "170" && out.cells.size() >= wide) {
                out.align = (numberFrom<int>(g->value).value_or(1) - 1) % 3; // that of the last cell
            }
        }
        const auto index = out.cells.size();
        const bool isTitle = index == 0 && wide > 1 && across == *columns && down <= 1;
        const bool underTitle = out.title && index < wide;
        if (type == 2 || (!isTitle && !underTitle && (covered || across > 1 || down > 1))) {
            return std::nullopt;
        }
        out.title = out.title || isTitle;
        out.cells.push_back(underTitle ? std::string{} : shown.empty() ? std::move(text) : std::move(shown));
    }
    out.align = std::max(out.align, 0);
    return out.cells.size() == out.rows.size() * wide ? std::optional{std::move(out)} : std::nullopt;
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

/// What follows a packed table: only the layer matters to libdxfrw.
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

std::string ownData(const PackedTable& table) {
    std::string out = group(1001, kTableApplication) + group(1000, kVersion);
    const auto integer = [&](std::size_t value) { out += group(1070, std::to_string(value)); };
    const auto real = [&](double value) { out += group(1040, std::format("{}", value)); };
    integer(table.columns.size());
    integer(table.rows.size());
    integer(table.title ? 1 : 0);
    integer(static_cast<std::size_t>(table.align));
    real(table.textHeight);
    out += group(1000, table.style);
    std::ranges::for_each(table.columns, real);
    std::ranges::for_each(table.rows, real);
    constexpr std::size_t kLongest = 240; // AutoCAD takes 255
    for (const auto& cell : table.cells) {
        std::string_view rest = cell;
        char sign = '=';
        do {
            const auto part = firstPart(rest, kLongest);
            out += group(1000, sign + std::string{part});
            rest.remove_prefix(part.size());
            sign = '+';
        } while (!rest.empty());
    }
    return out;
}

} // namespace

std::string packTable(const PackedTable& table) {
    std::string out{kMark};
    out += 'T';
    const auto add = [&](std::string_view part) { (out += kSeparator) += part; };
    add(std::to_string(table.columns.size()));
    add(std::to_string(table.rows.size()));
    add(table.title ? "1" : "0");
    add(std::to_string(table.align));
    add(std::format("{}", table.textHeight));
    add(table.style);
    for (const auto* sizes : {&table.columns, &table.rows}) {
        for (const double size : *sizes) {
            add(std::format("{}", size));
        }
    }
    std::ranges::for_each(table.cells, add);
    return out;
}

std::optional<PackedTable> unpackTable(std::string_view text) {
    if (!text.starts_with(std::string{kMark, 'T', kSeparator})) {
        return std::nullopt;
    }
    std::vector<std::string_view> parts;
    for (std::size_t at = 3; at <= text.size();) {
        const auto end = std::min(text.find(kSeparator, at), text.size());
        parts.push_back(text.substr(at, end - at));
        at = end + 1;
    }
    constexpr std::size_t kHead = 6;
    const auto columns = parts.size() > kHead ? numberFrom<int>(parts[0]) : std::nullopt;
    const auto rows = parts.size() > kHead ? numberFrom<int>(parts[1]) : std::nullopt;
    if (!columns || !rows || !sensible(*columns, *rows)) {
        return std::nullopt;
    }
    const auto wide = static_cast<std::size_t>(*columns);
    const auto high = static_cast<std::size_t>(*rows);
    if (parts.size() != kHead + wide + high + wide * high) {
        return std::nullopt;
    }
    PackedTable out;
    out.title = parts[2] == "1";
    out.align = numberFrom<int>(parts[3]).value_or(0);
    out.textHeight = numberFrom<double>(parts[4]).value_or(0.0);
    out.style = parts[5];
    for (std::size_t i = 0; i < wide + high; ++i) {
        (i < wide ? out.columns : out.rows).push_back(numberFrom<double>(parts[kHead + i]).value_or(0.0));
    }
    out.cells.assign(parts.begin() + static_cast<std::ptrdiff_t>(kHead + wide + high), parts.end());
    return out;
}

std::string tablesAsTexts(const std::string& dxf) {
    if (dxf.find("ACAD_TABLE") == std::string::npos && dxf.find(kTableApplication) == std::string::npos) {
        return dxf;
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
        if (!isRecord(record, "INSERT")) {
            return;
        }
        const auto own = std::ranges::find_if(record, [](const Group& g) {
            return g.code == "1001" && g.value == kTableApplication;
        });
        if (own != record.end()) {
            const auto end = std::find_if(own + 1, record.end(), [](const Group& g) { return g.code == "1001"; });
            if (const auto table = fromOwnData(std::span{own + 1, end})) {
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
    std::string out;
    out.reserve(dxf.size());
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (const auto table = isRecord(record, "TEXT") ? unpackTable(first(record, "1")) : std::nullopt) {
            // AutoCAD takes 16 kB with an object. Without it the picture is left.
            constexpr std::size_t kMost = 16'000;
            if (auto data = ownData(*table); data.size() <= kMost) {
                out += data;
            }
            return;
        }
        for (const auto& g : record) {
            out += g.source;
        }
    });
    return out;
}

} // namespace microcad::io::dxf
