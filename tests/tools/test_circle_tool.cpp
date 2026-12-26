// CIRCLE: from the center, through points, and tangent to objects.

#include "fake_host.hpp"

#include <pongocad/tools/ToolInput.hpp>

using namespace pongocad::test;
namespace snap = pongocad::core::snap;
using pongocad::tools::CircleWay;
using pongocad::tools::TouchUse;

namespace {

geo::Circle drawn(const FakeHost& host) {
    REQUIRE(host.doc.entityCount() == 1);
    return geometryOf<geo::Circle>(host.doc.entities().back());
}

snap::Touch on(const geo::LineSegment& line, const geo::Vec2& at) {
    return {snap::Touch::Kind::Tangent, {.shape = line, .at = at}};
}

const geo::LineSegment kLevel{{0.0, 0.0}, {4.0, 0.0}};
const geo::LineSegment kUpright{{0.0, 0.0}, {0.0, 3.0}};
const geo::LineSegment kSlant{{4.0, 0.0}, {0.0, 3.0}};

} // namespace

TEST_CASE("Circle from the diameter", "[tools][circle]") {
    FakeHost host;
    const auto tool = started(ToolKind::Circle, host);
    CHECK(host.prompts.back().contains("3 punkty (3P)/2 punkty (2P)/"));
    tool->onPoint(host, {1.0, 2.0});
    REQUIRE(applyTypedInput(*tool, host, "S", {}));
    CHECK(host.prompts.back() == "OKRĄG Określ średnicę okręgu:");
    REQUIRE(applyTypedInput(*tool, host, "10", {}));
    CHECK(tool->isFinished());
    CHECK(geo::isClose(drawn(host).radius, 5.0));
}

TEST_CASE("Circle through two and three points", "[tools][circle]") {
    FakeHost host;
    const auto tool = started(ToolKind::Circle, host);
    SECTION("two") {
        REQUIRE(applyTypedInput(*tool, host, "2P", {}));
        tool->onPoint(host, {0.0, 0.0});
        tool->onPoint(host, {0.0, 0.0}); // no diameter
        CHECK_FALSE(tool->isFinished());
        CHECK(tool->preview(host.doc, {}, {6.0, 8.0}).shapes.size() == 2);
        tool->onPoint(host, {6.0, 8.0});
        CHECK(geo::areClose(drawn(host).center, {3.0, 4.0}));
        CHECK(geo::isClose(drawn(host).radius, 5.0));
    }
    SECTION("three") {
        REQUIRE(applyTypedInput(*tool, host, "_3P", {}));
        tool->onPoint(host, {5.0, 0.0});
        tool->onPoint(host, {0.0, 5.0});
        tool->onPoint(host, {10.0, -5.0}); // on one line with them
        CHECK(host.prompts.back() == "OKRĄG Określ trzeci punkt na okręgu:");
        tool->onPoint(host, {-5.0, 0.0});
        CHECK(geo::areClose(drawn(host).center, {}, 1e-9));
        CHECK(geo::isClose(drawn(host).radius, 5.0));
    }
}

TEST_CASE("Circle tangent to two objects with a radius", "[tools][circle]") {
    FakeHost host;
    const auto tool = started(ToolKind::Circle, host);
    REQUIRE(applyTypedInput(*tool, host, "SSP", {}));
    CHECK(tool->touchUse() == TouchUse::Objects);
    tool->onPoint(host, {1.0, 1.0}); // a typed point is no object
    CHECK_FALSE(applyTypedInput(*tool, host, "5", {}));
    tool->onTouch(host, on(kLevel, {1.0, 0.0}));
    tool->onTouch(host, on(kUpright, {0.0, 1.0}));
    CHECK(tool->touchUse() == TouchUse::None);
    SECTION("typed") {
        REQUIRE(applyTypedInput(*tool, host, "2", {}));
        CHECK(geo::areClose(drawn(host).center, {2.0, 2.0}));
        CHECK(geo::isClose(host.settings().circleRadius, 2.0));
    }
    SECTION("the one used before") {
        host.settings().circleRadius = 3.0;
        tool->finish(host);
        CHECK(geo::areClose(drawn(host).center, {3.0, 3.0}));
    }
    SECTION("shown with two points") {
        tool->onPoint(host, {10.0, 10.0});
        tool->onPoint(host, {10.0, 14.0});
        CHECK(geo::areClose(drawn(host).center, {4.0, 4.0}));
    }
}

TEST_CASE("Circle tangent to three objects", "[tools][circle]") {
    FakeHost host;
    host.settings().circleWay = CircleWay::ThreeTangents; // as from the menu
    const auto tool = started(ToolKind::Circle, host);
    CHECK(host.settings().circleWay == CircleWay::CenterRadius);
    tool->onTouch(host, on(kLevel, {1.0, 0.0}));
    tool->onTouch(host, on(kUpright, {0.0, 1.0}));
    tool->onTouch(host, on(kUpright, {0.0, 1.0})); // the same again
    CHECK(host.prompts.back() == "OKRĄG Kliknij trzecią linię, okrąg lub łuk:");
    tool->setPointedTouch(on(kSlant, {1.6, 1.8}));
    CHECK(tool->preview(host.doc, {}, {}).shapes.size() == 1);
    tool->onTouch(host, on(kSlant, {1.6, 1.8}));
    CHECK(tool->isFinished());
    CHECK(geo::areClose(drawn(host).center, {1.0, 1.0}, 1e-9));
}
