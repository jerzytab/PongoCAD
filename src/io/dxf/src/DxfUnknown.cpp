#include "DxfUnknown.hpp"

#include "DxfRecords.hpp"

#include <algorithm>
#include <array>

namespace pongocad::io::dxf {

namespace {

constexpr char kKind = 'U';

/// What libdxfrw reads, and parts of other objects.
constexpr std::array<std::string_view, 32> kKnown{
    "3DFACE", "ARC", "ATTDEF", "ATTRIB", "BLOCK", "CIRCLE", "DIMENSION", "ELLIPSE", "ENDBLK", "ENDSEC", "EOF", "HATCH", "IMAGE", "INSERT", "LEADER", "LINE",
    "LWPOLYLINE", "MTEXT", "POINT", "POLYLINE", "RAY", "SECTION", "SEQEND", "SOLID", "SPLINE", "TEXT", "TRACE", "VERTEX", "VIEWPORT", "XLINE", "", "ENDTAB",
};

/// Calls visit(record, unknown) for every record.
template <typename Visit>
void eachWithUnknown(const std::string& dxf, Visit visit) {
    bool drawn = false;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "SECTION")) {
            const auto name = first(record, "2");
            drawn = name == "ENTITIES" || name == "BLOCKS";
        }
        const auto& start = record.front();
        visit(record, drawn && start.code == "0" && !std::ranges::contains(kKnown, start.value));
    });
}

} // namespace

std::string unknownAsTexts(const std::string& dxf) {
    bool any = false;
    eachWithUnknown(dxf, [&](const auto&, bool unknown) { any = any || unknown; });
    if (!any) {
        return dxf;
    }
    std::string out;
    out.reserve(dxf.size());
    eachWithUnknown(dxf, [&](const std::vector<Group>& record, bool unknown) {
        if (!unknown) {
            std::ranges::for_each(record, [&](const Group& g) { out += g.source; });
            return;
        }
        out += group(0, "TEXT");
        for (const int code : {5, 8}) {
            if (const auto value = first(record, std::to_string(code)); !value.empty()) {
                out += group(code, value);
            }
        }
        out += group(10, "0.0") + group(20, "0.0") + group(40, "1.0");
        out += group(1, std::string{kMark} + kKind + std::string{record.front().value});
    });
    return out;
}

std::optional<std::string> unknownType(std::string_view text) {
    const bool marked = text.size() > 2 && text[0] == kMark && text[1] == kKind;
    return marked ? std::optional{std::string{text.substr(2)}} : std::nullopt;
}

} // namespace pongocad::io::dxf
