#include "DxfFromDwg.hpp"

#include "DxfRecords.hpp"

#include <map>
#include <utility>
#include <vector>

namespace pongocad::io::dxf {

namespace {

using Names = std::map<std::string_view, std::string_view>; // by handle

/// The names that inserts give to their blocks. An attached drawing can have an older one in its block record.
Names namesInInserts(const std::string& dxf) {
    Names inserts;
    std::vector<std::pair<std::string_view, std::string_view>> uses; // record, insert
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "INSERT")) {
            inserts.insert_or_assign(first(record, "5"), first(record, "2"));
        } else if (isRecord(record, "BLOCK_RECORD")) {
            if (const auto insert = first(record, "331"); !insert.empty()) {
                uses.emplace_back(first(record, "5"), insert);
            }
        }
    });
    Names out;
    for (const auto& [record, insert] : uses) {
        if (const auto it = inserts.find(insert); it != inserts.end() && !it->second.empty()) {
            out.emplace(record, it->second);
        }
    }
    return out;
}

} // namespace

std::string withDetailsOfDwg(const std::string& dxf) {
    if (!std::string_view{dxf}.substr(0, 40).contains("LibreDWG")) { // its comment at the beginning
        return dxf;
    }
    const auto names = namesInInserts(dxf);
    std::string out;
    out.reserve(dxf.size());
    bool inBlocks = false;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "SECTION")) {
            inBlocks = first(record, "2") == "BLOCKS";
        }
        const bool block = isRecord(record, "BLOCK");
        const auto name = names.find(block ? first(record, "330") : isRecord(record, "BLOCK_RECORD") ? first(record, "5") : std::string_view{});
        // Dimensions of dynamic blocks that only stand for constraints.
        const bool hidden = inBlocks && isRecord(record, "DIMENSION") && first(record, "8") == "*ADSK_CONSTRAINTS" && first(record, "60").empty();
        bool turning = false; // in the rotation of a dynamic block, which gets the numbers of other groups
        for (const auto& g : record) {
            turning = g.code == "100" ? g.value == "AcDbBlockRotationAction" : turning;
            if (turning && (g.code == "96" || g.code == "305")) {
                out += group(g.code == "96" ? 94 : 303, g.value);
            } else if (name != names.end() && (g.code == "2" || (block && g.code == "3"))) {
                out += group(g.code == "2" ? 2 : 3, name->second);
            } else {
                out += g.source;
            }
            if (hidden && g.code == "8") {
                out += group(60, "1");
            }
        }
    });
    return out;
}

} // namespace pongocad::io::dxf
