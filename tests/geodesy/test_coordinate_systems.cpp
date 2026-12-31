#include <pongocad/core/commands/MapConversion.hpp>
#include <pongocad/geodesy/CoordinateSystems.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

using namespace pongocad;
using namespace pongocad::core;
namespace geo = core::geometry;
using Catch::Approx;
using geo::Vec2;

namespace {

void checkNear(const std::optional<Vec2>& point, const Vec2& expected, double within) {
    REQUIRE(point);
    CHECK(point->distanceTo(expected) < within);
}

} // namespace

TEST_CASE("The list of coordinate systems begins with the Polish ones", "[geodesy]") {
    const auto systems = geodesy::projectedSystems();
    REQUIRE(systems.size() > 1000);
    CHECK(systems.front().area.starts_with("Poland"));
    for (const auto* code : {"EPSG:2176", "EPSG:2177", "EPSG:2178", "EPSG:2179", "EPSG:2180"}) {
        const auto it = std::ranges::find(systems, code, &geodesy::SystemInfo::code);
        REQUIRE(it != systems.end());
        CHECK(it->area.starts_with("Poland"));
    }
    CHECK(geodesy::findSystem("EPSG:2178")->name == "ETRS89-POL [PL-ETRF2000] / CS2000/21");
    CHECK_FALSE(geodesy::findSystem("EPSG:4326")); // degrees, not a plane
    CHECK_FALSE(geodesy::findSystem("EPSG:1"));
    CHECK_FALSE(geodesy::findSystem("nonsense"));
}

TEST_CASE("Points go between the systems of Polish maps", "[geodesy]") {
    // Three towns, worked out apart from PROJ with the series of Krueger.
    const auto to1992 = geodesy::Conversion::between("EPSG:2178", "EPSG:2180", 1.0);
    REQUIRE(to1992);
    checkNear((*to1992)({7500683.2023, 5788489.8425}), {637231.0903, 486786.3937}, 0.001);
    checkNear((*to1992)({7424103.7254, 5547631.9699}), {567262.4529, 244060.6145}, 0.001);
    const auto from1992 = geodesy::Conversion::between("EPSG:2180", "EPSG:2177", 1.0);
    REQUIRE(from1992);
    checkNear((*from1992)({477257.4115, 720712.9531}), {6542262.3615, 6024604.8067}, 0.001);

    SECTION("a drawing in millimetres") {
        const auto millimetres = geodesy::Conversion::between("EPSG:2178", "EPSG:2180", 0.001);
        REQUIRE(millimetres);
        checkNear((*millimetres)({7500683202.3, 5788489842.5}), {637231090.3, 486786393.7}, 1.0);
    }
    SECTION("there and back") {
        const auto back = geodesy::Conversion::between("EPSG:2180", "EPSG:2178", 1.0);
        REQUIRE(back);
        checkNear((*back)(*(*to1992)({7500000, 5800000})), {7500000, 5800000}, 0.0001);
    }
    SECTION("what cannot be") {
        CHECK_FALSE(geodesy::Conversion::between("EPSG:2178", "EPSG:4326", 1.0));
        CHECK_FALSE(geodesy::Conversion::between("EPSG:2178", "", 1.0));
        CHECK_FALSE(geodesy::Conversion::between("EPSG:2178", "EPSG:2180", 0.0));
    }
}

TEST_CASE("It is seen when a drawing lies off the map", "[geodesy]") {
    const Vec2 warsaw{7500683, 5788490};
    CHECK(geodesy::isUsedAt("EPSG:2178", 1.0, warsaw));
    CHECK(geodesy::isUsedAt("EPSG:2178", 0.001, warsaw * 1000.0));
    CHECK_FALSE(geodesy::isUsedAt("EPSG:2178", 0.001, warsaw)); // another unit
    CHECK_FALSE(geodesy::isUsedAt("EPSG:2177", 1.0, warsaw));   // another zone
    CHECK_FALSE(geodesy::isUsedAt("EPSG:2178", 1.0, {5788490, 7500683})); // X and Y the other way round
    CHECK_FALSE(geodesy::isUsedAt("EPSG:2178", 1.0, {0, 0}));
}

TEST_CASE("The accuracy of an old system is told", "[geodesy]") {
    const auto old = geodesy::Conversion::between("EPSG:2173", "EPSG:2180", 1.0); // the system of 1965, zone III
    REQUIRE(old);
    REQUIRE((*old)({4600000, 5800000}));
    REQUIRE(old->accuracy());
    CHECK(*old->accuracy() >= 0.5);
}

TEST_CASE("A drawing goes to another map and back", "[geodesy][commands]") {
    model::Document document;
    auto units = document.units();
    units.insertUnit = 6; // metres
    document.setUnits(units);
    document.setCoordinateSystem({"EPSG:2178", "ETRF2000-PL / CS2000/21"});
    const Vec2 corner{7500683.2023, 5788489.8425};
    const model::LayerId layer{1};
    const auto line = document.addEntity(geo::LineSegment{corner, corner + Vec2{100, 0}}, layer);
    // Joined to the end of the line.
    const auto arc = document.addEntity(*geo::Arc::fromThreePoints(corner + Vec2{100, 0}, corner + Vec2{150, 50}, corner + Vec2{100, 100}), layer);
    geo::Text note;
    note.position = corner;
    note.height = 2.5;
    note.content = "24/7";
    const auto text = document.addEntity(note, layer);
    // An attached map: its insertion point lies where no map reaches.
    REQUIRE(document.defineBlock(model::makeBlock("Map", {}, {model::Entity{.id = model::EntityId{1}, .layerId = layer, .geometry = geo::Circle{corner, 10}}})));
    const auto insert = document.addEntity(model::Insert{document.findBlock("Map"), {}, 1, 1, {}}, layer);

    const auto way = geodesy::Conversion::between("EPSG:2178", "EPSG:2180", 1.0);
    REQUIRE(way);
    const auto place = [&](const Vec2& p) { return (*way)(p); };
    const auto change = commands::convertToMap(document, {"EPSG:2180", "ETRF2000-PL / CS92"}, place);
    REQUIRE(change);
    change->execute(document);

    CHECK(document.coordinateSystem().code == "EPSG:2180");
    const auto& line2 = std::get<geo::LineSegment>(document.findEntity(line)->geometry);
    CHECK(line2.start.distanceTo({637231.0903, 486786.3937}) < 0.001);
    const auto& arc2 = std::get<geo::Arc>(document.findEntity(arc)->geometry);
    CHECK(std::min(arc2.startPoint().distanceTo(line2.end), arc2.endPoint().distanceTo(line2.end)) < 1e-6);
    const auto& text2 = std::get<geo::Text>(document.findEntity(text)->geometry);
    CHECK(text2.position.distanceTo(line2.start) < 1e-6);
    CHECK(text2.height == 2.5);
    CHECK(text2.rotation.radians() == Approx((line2.end - line2.start).angle().radians()).margin(1e-4));
    const auto box = document.findEntity(insert)->boundingBox();
    CHECK(box.center().distanceTo(line2.start) < 0.01);

    change->undo(document);
    CHECK(document.coordinateSystem().code == "EPSG:2178");
    CHECK(std::get<geo::LineSegment>(document.findEntity(line)->geometry).start.distanceTo(corner) == 0.0);

    SECTION("not when something lies off the map") {
        document.addEntity(geo::Point{{1e9, 1e9}}, layer);
        CHECK(commands::convertToMap(document, {"EPSG:2180", ""}, place) == nullptr);
    }
}
