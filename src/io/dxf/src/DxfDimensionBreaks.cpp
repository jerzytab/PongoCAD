#include "DxfDimensionBreaks.hpp"

#include "DxfObjects.hpp"
#include "DxfRecords.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <map>
#include <ranges>

namespace pongocad::io::dxf {

namespace geo = core::geometry;

namespace {

constexpr std::string_view kClass = "AcDbBreakData";
constexpr std::string_view kEntry = "ACAD_BREAKDATA";
const std::string kGapMark = std::string{kMark} + "GAP";

std::string objectOf(const std::string& handle, const std::string& owner, std::string_view dimension, const std::vector<std::string>& gaps) {
    auto out = group(0, "BREAKDATA") + group(5, handle) + group(102, "{ACAD_REACTORS") + group(330, owner) + group(102, "}")
        + group(330, owner) + group(100, kClass) + group(70, "0") + group(330, dimension) + group(90, std::to_string(gaps.size()));
    for (const auto& gap : gaps) {
        out += group(100, "AcDbBreakPointRef") + group(71, "2") + group(72, "0") + group(91, "0") + gap; // 2: at fixed points
    }
    return out;
}

} // namespace

std::unordered_map<std::uint64_t, std::vector<geo::LineSegment>> dimensionBreaksIn(const std::string& dxf) {
    std::unordered_map<std::uint64_t, std::vector<geo::LineSegment>> out;
    if (!dxf.contains(kClass)) {
        return out;
    }
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (!isRecord(record, "BREAKDATA")) {
            return;
        }
        Kept kept;
        for (const auto& g : record | std::views::drop(1)) {
            kept.emplace_back(g.code, g.value);
        }
        const auto dimension = handleOf(firstOf(partOf(kept, kClass), "330"));
        const auto from = pointsOf(kept, "10");
        const auto to = pointsOf(kept, "11");
        for (std::size_t i = 0; i < std::min(from.size(), to.size()); ++i) {
            if (!geo::areClose(from[i], to[i])) {
                out[dimension].emplace_back(from[i], to[i]);
            }
        }
    });
    return out;
}

std::string breakMarks(const geo::Dimension& d) {
    std::string out;
    for (const auto& gap : d.breaks) {
        out += group(999, kGapMark) + point(10, gap.start) + point(11, gap.end);
    }
    return out;
}

std::string withDimensionBreaks(std::string dxf) {
    if (!dxf.contains(kGapMark)) {
        return dxf;
    }
    std::string out;
    out.reserve(dxf.size());
    std::size_t seedAt = 0; // where the next free handle and the classes go
    std::size_t classesAt = 0;
    std::uint64_t next = 0;
    std::size_t count = 0;
    std::string objects;
    std::map<std::uint64_t, std::string> entries; // of dictionaries that others have written
    std::string_view section;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "SECTION")) {
            section = first(record, "2");
            bool seed = false;
            for (const auto& g : record) {
                if (seed && g.code == "5") {
                    next = handleOf(g.value);
                    seedAt = out.size();
                } else {
                    out += g.source;
                }
                seed = g.code == "9" && g.value == "$HANDSEED";
            }
            return;
        }
        if (isRecord(record, "ENDSEC") && section == "CLASSES") {
            classesAt = out.size();
        } else if (isRecord(record, "ENDSEC") && section == "OBJECTS") {
            out += objects;
        }
        if (!record.front().value.ends_with("DIMENSION")) {
            for (const auto& g : record) {
                out += g.source;
            }
            if (const auto more = entries.find(handleIn(record)); more != entries.end() && isRecord(record, "DICTIONARY")) {
                out += more->second;
            }
            return;
        }
        std::vector<std::string> gaps;
        std::string rest;
        std::size_t linkAt = 0;
        for (std::size_t i = 0; i < record.size(); ++i) {
            if (record[i].code == "999" && record[i].value == kGapMark) {
                auto& gap = gaps.emplace_back();
                for (std::size_t last = i + 6; i < last;) {
                    gap += record[++i].source;
                }
                continue;
            }
            rest += record[i].source;
            linkAt = record[i].code == "5" && linkAt == 0 ? rest.size() : linkAt;
        }
        if (!gaps.empty()) {
            const auto handle = first(record, "5");
            const auto data = hex(next++);
            const auto entry = group(3, kEntry) + group(360, data);
            auto owner = dictionaryOf(record);
            if (owner != 0) {
                entries[owner] += entry;
            } else {
                owner = next++;
                rest.insert(linkAt, dictionaryLink(hex(owner)));
                objects += dictionary(hex(owner), handle, true) + entry;
            }
            objects += objectOf(data, hex(owner), handle, gaps);
            ++count;
        }
        out += rest;
    });
    out.insert(classesAt, group(0, "CLASS") + group(1, "BREAKDATA") + group(2, kClass) + group(3, "ObjectDBX Classes") + group(90, "1024")
                              + group(91, std::to_string(count)) + group(280, "0") + group(281, "0"));
    return out.insert(seedAt, group(5, hex(next)));
}

} // namespace pongocad::io::dxf
