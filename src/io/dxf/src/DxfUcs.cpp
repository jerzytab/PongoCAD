#include "DxfUcs.hpp"

#include "DxfRecords.hpp"
#include "WholeNumber.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/View.hpp>
#include <pongocad/io/dxf/DxfText.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>
#include <span>
#include <utility>

namespace pongocad::io::dxf {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

double number(std::string_view text) {
    return std::strtod(std::string{text}.c_str(), nullptr);
}

struct Axes {
    geo::Vec2 origin{};
    geo::Vec2 x{1.0, 0.0};
    geo::Vec2 y{0.0, 1.0};
    double lift{0.0}; ///< how far the axes leave the plane

    /// None when they are not in the plane, or are mirrored in it.
    [[nodiscard]] std::optional<model::Ucs> system() const {
        constexpr double kFlat = 1e-6;
        if (lift > kFlat || x.length() < kFlat || x.cross(y) < kFlat) {
            return std::nullopt;
        }
        return model::Ucs{origin, x.angle().normalizedTwoPi()};
    }
};

/// The value after the variable `name` of the header.
double headerNumber(std::span<const Group> header, std::string_view name, std::string_view code, double otherwise) {
    auto it = std::ranges::find_if(header, [&](const Group& g) { return g.code == "9" && trimmed(g.value) == name; });
    if (it == header.end()) {
        return otherwise;
    }
    for (++it; it != header.end() && it->code != "9"; ++it) {
        if (it->code == code) {
            return number(it->value);
        }
    }
    return otherwise;
}

Axes currentIn(std::span<const Group> header) {
    const auto read = [&](std::string_view name, std::string_view code, double otherwise) {
        return headerNumber(header, name, code, otherwise);
    };
    return {
        {read("$UCSORG", "10", 0.0), read("$UCSORG", "20", 0.0)},
        {read("$UCSXDIR", "10", 1.0), read("$UCSXDIR", "20", 0.0)},
        {read("$UCSYDIR", "10", 0.0), read("$UCSYDIR", "20", 1.0)},
        std::max(std::abs(read("$UCSXDIR", "30", 0.0)), std::abs(read("$UCSYDIR", "30", 0.0))),
    };
}

Axes namedIn(const std::vector<Group>& record) {
    const auto read = [&](std::string_view code) { return number(first(record, code)); };
    return {
        {read("10"), read("20")},
        {read("11"), read("21")},
        {read("12"), read("22")},
        std::max(std::abs(read("31")), std::abs(read("32"))),
    };
}

struct Directions {
    geo::Vec2 x;
    geo::Vec2 y;
};

Directions directionsOf(const model::Ucs& ucs) {
    return {ucs.directionToWorld({1.0, 0.0}), ucs.directionToWorld({0.0, 1.0})};
}

/// The name is in capitals in some versions.
bool isActive(std::string_view name) {
    return std::ranges::equal(name, std::string_view{"*ACTIVE"}, {}, [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; });
}

std::string numberGroup(int code, double value) {
    return group(code, std::format("{}", value));
}

} // namespace

RawUcs ucsIn(const std::string& dxf, const std::function<std::string(std::string_view)>& decoded) {
    RawUcs out;
    std::optional<model::Ucs> current;
    bool currentTilted = false;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "SECTION") && trimmed(first(record, "2")) == "HEADER") {
            current = currentIn(record).system();
            currentTilted = !current;
        } else if (isRecord(record, "UCS")) {
            const auto name = plainFromText(decoded(first(record, "2")));
            const auto system = namedIn(record).system();
            if (!system) {
                ++out.tilted;
            } else if (!name.empty()) {
                out.state.current = *system;
                out.state = out.state.savedAs(name);
            }
        }
    });
    out.state.current = current.value_or(model::Ucs{});
    out.tilted += currentTilted && out.tilted == 0 ? 1U : 0U; // else it is most likely one of the named
    return out;
}

std::unordered_map<std::uint64_t, geo::Angle> dimensionLevelsIn(const std::string& dxf) {
    std::unordered_map<std::uint64_t, geo::Angle> out;
    if (dxf.find("DIMENSION") == std::string::npos) {
        return out;
    }
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (!record.front().value.ends_with("DIMENSION")) { // also of arcs
            return;
        }
        const auto level = geo::Angle::fromDegrees(-number(first(record, "51"))).normalizedTwoPi();
        if (!geo::isZero(level.radians())) {
            out.emplace(handleIn(record), level);
        }
    });
    return out;
}

std::string dimensionLevelGroup(geo::Angle level) {
    return level.radians() == 0.0 ? std::string{} : numberGroup(51, (-level).normalizedTwoPi().degrees());
}

std::string ucsRecords(const std::vector<model::NamedUcs>& named, std::uint64_t first) {
    std::string out;
    for (const auto& [name, ucs] : named) {
        const auto [x, y] = directionsOf(ucs);
        out += group(0, "UCS") + group(5, std::format("{:X}", first++)) + group(330, "7"); // libdxfrw's handle of the table
        out += group(100, "AcDbSymbolTableRecord") + group(100, "AcDbUCSTableRecord");
        out += group(2, textFromPlain(name)) + group(70, "0");
        out += numberGroup(10, ucs.origin.x) + numberGroup(20, ucs.origin.y) + numberGroup(30, 0.0);
        out += numberGroup(11, x.x) + numberGroup(21, x.y) + numberGroup(31, 0.0);
        out += numberGroup(12, y.x) + numberGroup(22, y.y) + numberGroup(32, 0.0);
        out += group(79, "0") + numberGroup(146, 0.0);
    }
    return out;
}

geo::Angle viewRotationIn(const std::string& dxf) {
    std::optional<geo::Angle> out; // of the first one: that is where one works when there are several
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (out || !isRecord(record, "VPORT") || !isActive(trimmed(first(record, "2")))) {
            return;
        }
        const bool fromAbove = geo::isZero(number(first(record, "16"))) && geo::isZero(number(first(record, "26")));
        out = fromAbove ? geo::Angle::fromDegrees(-number(first(record, "51"))).normalizedTwoPi() : geo::Angle{};
    });
    return out.value_or(geo::Angle{});
}

std::vector<model::NamedView> viewsIn(const std::string& dxf, const std::function<std::string(std::string_view)>& decoded) {
    std::vector<model::NamedView> out;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (!isRecord(record, "VIEW")) {
            return;
        }
        const auto read = [&](std::string_view code) { return number(first(record, code)); };
        const bool ofSheet = (wholeOf<int>(read("70")) & 1) != 0;
        const bool fromAbove = geo::isZero(read("11")) && geo::isZero(read("21"));
        const auto level = geo::Angle::fromDegrees(-read("50")).normalizedTwoPi();
        model::NamedView view{plainFromText(decoded(first(record, "2"))), {}, {{}, read("41"), read("40"), level}};
        if (ofSheet || !fromAbove || view.name.empty() || view.area.width <= 0.0 || view.area.height <= 0.0) {
            return;
        }
        view.area.center = geo::Vec2{read("12"), read("22")} + geo::Vec2{read("10"), read("20")}.rotated(level);
        out.push_back(std::move(view));
    });
    return out;
}

std::string viewRecords(const std::vector<model::NamedView>& views, std::uint64_t first) {
    std::string out;
    for (const auto& [name, space, area] : views) {
        const auto center = area.center.rotated(-area.level); // as it lies on the screen
        out += group(0, "VIEW") + group(5, std::format("{:X}", first++)) + group(330, "6"); // libdxfrw's handle of the table
        out += group(100, "AcDbSymbolTableRecord") + group(100, "AcDbViewTableRecord");
        out += group(2, textFromPlain(name)) + group(70, "0");
        out += numberGroup(40, area.height) + numberGroup(10, center.x) + numberGroup(20, center.y) + numberGroup(41, area.width);
        out += numberGroup(11, 0.0) + numberGroup(21, 0.0) + numberGroup(31, 1.0);
        out += numberGroup(12, 0.0) + numberGroup(22, 0.0) + numberGroup(32, 0.0);
        out += numberGroup(42, 50.0) + numberGroup(43, 0.0) + numberGroup(44, 0.0);
        out += numberGroup(50, (-area.level).normalizedTwoPi().degrees()) + group(71, "0") + group(281, "0") + group(72, "0");
    }
    return out;
}

RawScreenParts screenPartsIn(const std::string& dxf, const std::function<std::string(std::string_view)>& decoded) {
    std::vector<model::NamedScreenParts> all{{}}; // the first ones are active
    std::vector<std::string> tilted;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (!isRecord(record, "VPORT")) {
            return;
        }
        const auto written = trimmed(first(record, "2"));
        const auto name = isActive(written) ? std::string{} : plainFromText(decoded(written));
        if (!isActive(written) && (name.empty() || name.front() == '*')) {
            return;
        }
        const auto read = [&](std::string_view code) { return number(first(record, code)); };
        if (!geo::isZero(read("16")) || !geo::isZero(read("26"))) {
            tilted.push_back(name);
        }
        const auto level = geo::Angle::fromDegrees(-read("51")).normalizedTwoPi();
        const geo::Vec2 center = geo::Vec2{read("17"), read("27")} + geo::Vec2{read("12"), read("22")}.rotated(level);
        auto known = std::ranges::find(all, name, &model::NamedScreenParts::name);
        if (known == all.end()) {
            known = all.insert(all.end(), {name, {}});
        }
        known->parts.push_back({{{read("10"), read("20")}, {read("11"), read("21")}}, {center, read("40") * read("41"), read("40"), level}});
    });
    std::erase_if(all, [&](const auto& saved) {
        return !saved.name.empty() && (std::ranges::contains(tilted, saved.name) || !model::areScreenParts(saved.parts));
    });
    RawScreenParts out{std::move(all.front().parts), {all.begin() + 1, all.end()}};
    if (out.current.size() < 2 || std::ranges::contains(tilted, std::string{}) || !model::areScreenParts(out.current)) {
        out.current.clear();
    }
    return out;
}

namespace {

std::string partRecord(std::string_view name, const model::ScreenPart& part, const model::Ucs& ucs, std::uint64_t handle) {
    const auto center = part.area.center.rotated(-part.area.level); // as it lies on the screen
    const auto [x, y] = directionsOf(ucs);
    const auto point = [](int code, double px, double py) { return numberGroup(code, px) + numberGroup(code + 10, py); };
    const auto direction = [&](int code, double px, double py, double pz) { return point(code, px, py) + numberGroup(code + 20, pz); };
    std::string out = group(0, "VPORT") + group(5, std::format("{:X}", handle)) + group(330, "8"); // libdxfrw's handle of the table
    out += group(100, "AcDbSymbolTableRecord") + group(100, "AcDbViewportTableRecord");
    out += group(2, name) + group(70, "0");
    out += point(10, part.frame.min.x, part.frame.min.y) + point(11, part.frame.max.x, part.frame.max.y);
    out += point(12, center.x, center.y) + point(13, 0.0, 0.0) + point(14, 10.0, 10.0) + point(15, 10.0, 10.0);
    out += direction(16, 0.0, 0.0, 1.0) + direction(17, 0.0, 0.0, 0.0);
    out += numberGroup(40, part.area.height) + numberGroup(41, part.area.width / part.area.height);
    out += numberGroup(42, 50.0) + numberGroup(43, 0.0) + numberGroup(44, 0.0) + numberGroup(50, 0.0);
    out += numberGroup(51, (-part.area.level).normalizedTwoPi().degrees());
    out += group(71, "0") + group(72, "100") + group(73, "1") + group(74, "3") + group(75, "0") + group(76, "0") + group(77, "0") + group(78, "0");
    out += group(281, "0") + group(65, "1");
    out += direction(110, ucs.origin.x, ucs.origin.y, 0.0) + direction(111, x.x, x.y, 0.0) + direction(112, y.x, y.y, 0.0);
    return out + group(79, "0") + numberGroup(146, 0.0);
}

} // namespace

std::size_t screenPartCount(const model::Document& document) {
    std::size_t out = document.screenParts().empty() ? 0 : document.screenParts().size() - 1;
    for (const auto& saved : document.namedScreenParts()) {
        out += saved.parts.size();
    }
    return out;
}

std::string screenPartRecords(const model::Document& document, std::uint64_t first) {
    const auto& ucs = document.ucsState().current;
    std::string out;
    for (std::size_t i = 1; i < document.screenParts().size(); ++i) {
        out += partRecord("*ACTIVE", document.screenParts()[i], ucs, first++);
    }
    for (const auto& saved : document.namedScreenParts()) {
        for (const auto& part : saved.parts) {
            out += partRecord(textFromPlain(saved.name), part, ucs, first++);
        }
    }
    return out;
}

ActiveView::ActiveView(const model::Document& document) {
    const auto& ucs = document.ucsState().current;
    const auto level = document.viewRotation();
    const auto [x, y] = directionsOf(ucs);
    values_ = {
        {110, ucs.origin.x}, {120, ucs.origin.y}, {111, x.x}, {121, x.y}, {112, y.x}, {122, y.y},
        {51, (-level).normalizedTwoPi().degrees()},
    };
    if (!document.screenParts().empty()) {
        const auto& [frame, area] = document.screenParts().front();
        const auto center = area.center.rotated(-area.level);
        values_.insert(values_.end(), {
            {10, frame.min.x}, {20, frame.min.y}, {11, frame.max.x}, {21, frame.max.y},
            {12, center.x}, {22, center.y}, {40, area.height}, {41, area.width / area.height},
        });
        return;
    }
    const auto extents = document.computeExtents(model::SpaceId::model());
    if (!extents.isValid()) {
        return;
    }
    geo::BoundingBox seen; // as it lies on the screen
    for (const auto& corner : {extents.min, extents.max, geo::Vec2{extents.min.x, extents.max.y}, geo::Vec2{extents.max.x, extents.min.y}}) {
        seen.expandToInclude(corner.rotated(-level));
    }
    // The window it will be opened in is not known; this one is narrower than most.
    constexpr double kRatio = 1.6;
    constexpr double kMargin = 1.15;
    const double height = std::max(seen.height(), seen.width() / kRatio) * kMargin;
    values_.insert(values_.end(), {
        {12, seen.center().x}, {22, seen.center().y}, {40, height > geo::kDefaultEps ? height : 10.0}, {41, kRatio},
    });
}

std::optional<std::string> ActiveView::group(std::string_view code) const {
    const auto it = std::ranges::find_if(values_, [&](const auto& v) { return std::to_string(v.first) == code; });
    return it != values_.end() ? std::optional{numberGroup(it->first, it->second)} : std::nullopt;
}

} // namespace pongocad::io::dxf
