#include "DxfWidths.hpp"

#include "DxfRecords.hpp"

#include <array>
#include <utility>

namespace pongocad::io::dxf {

std::string widthsAtVertices(const std::string& dxf) {
    if (dxf.find("POLYLINE") == std::string::npos || dxf.find("VERTEX") == std::string::npos) {
        return dxf;
    }
    std::string out;
    out.reserve(dxf.size());
    std::array<std::pair<std::string_view, std::string_view>, 2> widths{{{"40", {}}, {"41", {}}}};
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        const bool isPolyline = isRecord(record, "POLYLINE");
        const bool isVertex = isRecord(record, "VERTEX");
        if (!isVertex) {
            for (auto& [code, value] : widths) {
                value = isPolyline ? first(record, code) : std::string_view{};
            }
        }
        for (const auto& g : record) {
            if (!isPolyline || (g.code != "40" && g.code != "41")) {
                out += g.source;
            }
        }
        for (const auto& [code, value] : widths) {
            if (isVertex && !value.empty() && first(record, code).empty()) {
                out += group(code == "40" ? 40 : 41, value);
            }
        }
    });
    return out;
}

std::string VertexWidths::before(std::string_view code) {
    const bool had = std::exchange(hasStart_, code == "40");
    if (code == "41") {
        return had ? std::string{} : group(40, "0");
    }
    return had ? group(41, "0") : std::string{};
}

} // namespace pongocad::io::dxf
