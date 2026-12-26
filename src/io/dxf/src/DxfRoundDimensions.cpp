#include "DxfRoundDimensions.hpp"

#include "DxfRecords.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <ranges>

namespace pongocad::io::dxf {

namespace geo = core::geometry;

namespace {

constexpr std::string_view kArc = "AcDbArcDimension";
constexpr std::string_view kJogged = "AcDbRadialDimensionLarge";

geo::Vec2 pointIn(const std::vector<Group>& record, std::string_view x, std::string_view y) {
    const auto real = [&](std::string_view code) { return std::strtod(std::string{first(record, code)}.c_str(), nullptr); };
    return {real(x), real(y)};
}

std::string point(int code, const geo::Vec2& p) {
    return group(code, std::format("{}", p.x)) + group(code + 10, std::format("{}", p.y)) + group(code + 20, "0.0");
}

bool hasSubclass(const std::vector<Group>& record, std::string_view name) {
    return std::ranges::any_of(record, [&](const Group& g) { return g.code == "100" && g.value == name; });
}

} // namespace

std::string roundDimensionsAsUsual(const std::string& dxf, RoundDimensions& found) {
    if (!dxf.contains(kArc) && !dxf.contains(kJogged)) {
        return dxf;
    }
    std::string out;
    out.reserve(dxf.size());
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        const bool arc = isRecord(record, "ARC_DIMENSION");
        const bool jogged = isRecord(record, "LARGE_RADIAL_DIMENSION");
        if (!arc && !jogged) {
            for (const auto& g : record) {
                out += g.source;
            }
            return;
        }
        const auto handle = handleIn(record);
        if (arc) {
            found.arcs.insert(handle);
        } else {
            found.jogged.emplace(handle, RoundDimensions::Jogged{pointIn(record, "13", "23"), pointIn(record, "14", "24")});
        }
        out += group(0, "DIMENSION");
        constexpr std::array kOnlyPicture{"160", "310"};
        constexpr std::array kOfArcs{"70", "71", "40", "41", "16", "26", "36", "17", "27", "37"};
        constexpr std::array kOfJogs{"13", "23", "33", "14", "24", "34"};
        bool own = false;
        for (const auto& g : record | std::views::drop(1)) {
            if (g.code == "100" && (g.value == kArc || g.value == kJogged)) {
                own = true;
                out += group(100, arc ? "AcDb3PointAngularDimension" : "AcDbRadialDimension");
            } else if (jogged && !own && g.code == "70") {
                constexpr int kRadius = 4;
                out += group(70, std::to_string((std::atoi(std::string{g.value}.c_str()) & ~0x0f) | kRadius));
            } else if (!std::ranges::contains(kOnlyPicture, g.code)
                       && !(own && (arc ? std::ranges::contains(kOfArcs, g.code) : std::ranges::contains(kOfJogs, g.code)))) {
                out += g.source;
            }
        }
    });
    return out;
}

std::string joggedRadiusGroups(const geo::Dimension& d) {
    return group(100, kJogged) + point(13, d.vertex) + point(14, d.jogPoint());
}

std::string arcLengthGroups(const geo::Dimension& d) {
    const auto angle = [&](const geo::Vec2& p) { return std::format("{}", (p - d.vertex).angle().normalizedTwoPi().radians()); };
    return group(70, "0") + group(40, angle(d.first)) + group(41, angle(d.second)) + group(71, "0") + point(16, d.first)
        + point(17, d.second);
}

std::string withRoundDimensions(std::string dxf) {
    if (!dxf.contains(kArc) && !dxf.contains(kJogged)) {
        return dxf;
    }
    std::size_t arcs = 0;
    std::size_t jogged = 0;
    std::string body;
    body.reserve(dxf.size());
    std::size_t classes = 0; // where their section ends
    bool inClasses = false;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "SECTION")) {
            inClasses = first(record, "2") == "CLASSES";
        } else if (inClasses && isRecord(record, "ENDSEC")) {
            classes = body.size();
        }
        const bool dimension = isRecord(record, "DIMENSION");
        const bool isArc = dimension && hasSubclass(record, kArc);
        const bool isJogged = dimension && hasSubclass(record, kJogged);
        arcs += isArc ? 1U : 0U;
        jogged += isJogged ? 1U : 0U;
        body += isArc ? group(0, "ARC_DIMENSION") : isJogged ? group(0, "LARGE_RADIAL_DIMENSION") : std::string{record.front().source};
        for (const auto& g : record | std::views::drop(1)) {
            body += g.source;
        }
    });
    const auto one = [](std::string_view record, std::string_view name, std::size_t count) {
        return count == 0 ? std::string{}
                          : group(0, "CLASS") + group(1, record) + group(2, name) + group(3, "ObjectDBX Classes") + group(90, "1025")
                + group(91, std::to_string(count)) + group(280, "0") + group(281, "1");
    };
    return body.insert(classes, one("ARC_DIMENSION", kArc, arcs) + one("LARGE_RADIAL_DIMENSION", kJogged, jogged));
}

geo::Angle ordinateLevel(const geo::Dimension& d) {
    const double turn = std::abs((d.rotation - d.level).normalizedSymmetric().radians());
    const bool alongX = turn < 0.25 * std::numbers::pi || turn > 0.75 * std::numbers::pi;
    return alongX ? d.rotation : (d.rotation - geo::Angle::fromDegrees(90.0)).normalizedTwoPi();
}

} // namespace pongocad::io::dxf
