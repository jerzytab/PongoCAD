#include "DxfWipeouts.hpp"

#include "DxfRecords.hpp"

#include <microcad/core/geometry/Flatten.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace microcad::io::dxf {

namespace geo = core::geometry;

namespace {

constexpr char kKind = 'W';
constexpr std::string_view kSubclass = "AcDbWipeout";
/// A wipeout is a picture of one pixel, whose middle is 0,0.
constexpr double kMiddle = 0.5;

double real(std::string_view text) {
    return std::strtod(std::string{text}.c_str(), nullptr);
}

std::optional<geo::Hatch> wipeoutOf(const std::vector<Group>& record) {
    const auto place = [&](std::string_view x, std::string_view y) { return geo::Vec2{real(first(record, x)), real(first(record, y))}; };
    const auto origin = place("10", "20");
    const auto u = place("11", "21");
    const auto v = place("12", "22");
    const bool inverted = trimmed(first(record, "290")) == "1"; // hides what is outside
    if (inverted || geo::isZero(u.cross(v))) {
        return std::nullopt;
    }
    std::vector<geo::Vec2> corners;
    for (const auto& g : record) {
        if (g.code == "14") {
            corners.emplace_back(real(g.value), 0.0);
        } else if (g.code == "24" && !corners.empty()) {
            corners.back().y = real(g.value);
        }
    }
    if (corners.size() == 2) {
        const auto a = corners[0];
        const auto b = corners[1];
        corners = {a, {b.x, a.y}, b, {a.x, b.y}};
    } else if (corners.size() > 3 && geo::areClose(corners.front(), corners.back())) {
        corners.pop_back();
    }
    if (corners.size() < 3) {
        return std::nullopt;
    }
    geo::Polyline outline;
    outline.closed = true;
    for (const auto& p : corners) {
        outline.vertices.emplace_back(origin + u * (p.x + kMiddle) + v * (kMiddle - p.y));
    }
    geo::Hatch out;
    out.cover = true;
    out.loops.push_back(std::move(outline));
    return out;
}

std::string wipeoutGroups(const geo::Hatch& hatch) {
    const auto box = hatch.boundingBox();
    const double side = std::max(box.width(), box.height());
    // Wipeouts have no arcs.
    auto corners = geo::flattened(hatch.loops.front(), 1e-3 * side);
    if (corners.size() > 1 && geo::areClose(corners.front(), corners.back())) {
        corners.pop_back();
    }
    corners.push_back(corners.front());

    const auto number = [](int code, double value) { return group(code, std::format("{}", value)); };
    const auto point = [&](int code, double x, double y) {
        return number(code, x) + number(code + 10, y) + number(code + 20, 0.0);
    };
    std::string out = group(100, kSubclass) + group(90, "0") + point(10, box.min.x, box.min.y) + point(11, side, 0.0)
        + point(12, 0.0, side) + number(13, 1.0) + number(23, 1.0) + group(340, "0") + group(70, "7") + group(280, "1")
        + group(281, "50") + group(282, "50") + group(283, "0") + group(360, "0") + group(71, "2")
        + group(91, std::to_string(corners.size()));
    for (const auto& p : corners) {
        out += number(14, (p.x - box.min.x) / side - kMiddle) + number(24, kMiddle - (p.y - box.min.y) / side);
    }
    return out;
}

std::string wipeoutClass(std::size_t count) {
    return group(0, "CLASS") + group(1, "WIPEOUT") + group(2, kSubclass) + group(3, "WipeOut") + group(90, "127")
        + group(91, std::to_string(count)) + group(280, "0") + group(281, "1");
}

} // namespace

std::string wipeoutsAsTexts(const std::string& dxf, std::vector<geo::Hatch>& found) {
    if (!dxf.contains(kSubclass)) {
        return dxf;
    }
    std::string out;
    out.reserve(dxf.size());
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        const auto own = std::ranges::find_if(record, [](const Group& g) { return g.code == "100" && g.value == kSubclass; });
        auto wipeout = isRecord(record, "WIPEOUT") && own != record.end() ? wipeoutOf(record) : std::nullopt;
        if (!wipeout) {
            for (const auto& g : record) {
                out += g.source;
            }
            return;
        }
        out += group(0, "TEXT");
        for (auto g = record.begin() + 1; g != own; ++g) {
            out += g->source;
        }
        out += group(10, "0.0") + group(20, "0.0") + group(40, "1.0");
        out += group(1, std::string{kMark} + kKind + std::to_string(found.size()));
        found.push_back(std::move(*wipeout));
    });
    return out;
}

std::optional<std::size_t> wipeoutIndex(std::string_view text) {
    return markedIndex(text, kKind);
}

std::string withWipeouts(std::string dxf, const std::vector<const geo::Hatch*>& hatches) {
    const auto count = std::ranges::count_if(hatches, &geo::Hatch::cover);
    if (count == 0) {
        return dxf;
    }
    std::string out;
    out.reserve(dxf.size());
    std::size_t next = 0;
    bool inClasses = false;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "SECTION")) {
            inClasses = first(record, "2") == "CLASSES";
        } else if (inClasses && isRecord(record, "ENDSEC")) {
            out += wipeoutClass(static_cast<std::size_t>(count));
        }
        const auto* hatch = isRecord(record, "HATCH") && next < hatches.size() ? hatches[next++] : nullptr;
        if (hatch == nullptr || !hatch->cover) {
            for (const auto& g : record) {
                out += g.source;
            }
            return;
        }
        out += group(0, "WIPEOUT");
        const auto own = std::ranges::find_if(record, [](const Group& g) { return g.code == "100" && g.value == "AcDbHatch"; });
        for (auto g = record.begin() + 1; g != own; ++g) {
            out += g->source;
        }
        out += wipeoutGroups(*hatch);
        for (auto g = std::ranges::find(own, record.end(), "1001", &Group::code); g != record.end(); ++g) {
            out += g->source;
        }
    });
    return out;
}

} // namespace microcad::io::dxf
