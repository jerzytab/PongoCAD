// LENGTHEN: by a value, in percent, to a total and by dragging.

#include "fake_host.hpp"

#include <microcad/tools/ToolInput.hpp>

using namespace microcad::test;

namespace {

geo::LineSegment lineIn(const FakeHost& host) {
    REQUIRE(host.doc.entityCount() == 1);
    return geometryOf<geo::LineSegment>(host.doc.entities().front());
}

} // namespace

TEST_CASE("Objects are lengthened by a value", "[tools][lengthen]") {
    FakeHost host;
    const auto id = host.doc.addEntity(geo::LineSegment{{0.0, 0.0}, {10.0, 0.0}});
    const auto tool = started(ToolKind::Lengthen, host);
    tool->onPoint(host, {5.0, 0.0}); // only tells the length
    CHECK(host.prompts[host.prompts.size() - 2].starts_with("PRZEDŁUŻ Bieżąca długość: 10"));

    REQUIRE(applyTypedInput(*tool, host, "D", {}));
    CHECK_FALSE(applyTypedInput(*tool, host, "0", {}));
    REQUIRE(applyTypedInput(*tool, host, "5", {}));
    tool->onPoint(host, {9.0, 0.0});
    tool->onPoint(host, {1.0, 0.0});
    CHECK(geo::areClose(lineIn(host).start, {-5.0, 0.0}));
    CHECK(geo::areClose(lineIn(host).end, {15.0, 0.0}));
    CHECK(host.doc.findEntity(id) != nullptr); // still the same object

    REQUIRE(applyTypedInput(*tool, host, "C", {}));
    CHECK(geo::areClose(lineIn(host).start, {0.0, 0.0}));
    REQUIRE(applyTypedInput(*tool, host, "C", {}));
    CHECK(geo::areClose(lineIn(host).end, {10.0, 0.0}));
    REQUIRE(applyTypedInput(*tool, host, "C", {})); // nothing more of its own
    CHECK(host.doc.entityCount() == 1);
    tool->finish(host);
    CHECK(tool->isFinished());

    // Enter takes the same value again; more than the line has is refused.
    host.settings().lengthenDelta = -12.0;
    const auto again = started(ToolKind::Lengthen, host);
    REQUIRE(applyTypedInput(*again, host, "D", {}));
    again->finish(host);
    CHECK_FALSE(again->isFinished());
    again->onPoint(host, {9.0, 0.0});
    CHECK(geo::areClose(lineIn(host).end, {10.0, 0.0}));
}

TEST_CASE("Objects are lengthened in percent and to a total", "[tools][lengthen]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0.0, 0.0}, {10.0, 0.0}});
    const auto tool = started(ToolKind::Lengthen, host);
    const auto lengthAfter = [&](const char* way, const char* value) {
        REQUIRE(applyTypedInput(*tool, host, way, {}));
        CHECK_FALSE(applyTypedInput(*tool, host, "-1", {}));
        REQUIRE(applyTypedInput(*tool, host, value, {}));
        tool->onPoint(host, {9.0, 0.0});
        return lineIn(host).length();
    };
    SECTION("percent") { CHECK(geo::isClose(lengthAfter("P", "150"), 15.0)); }
    SECTION("total") { CHECK(geo::isClose(lengthAfter("C", "7"), 7.0)); }
}

TEST_CASE("Arcs are lengthened by an angle", "[tools][lengthen]") {
    FakeHost host;
    host.doc.addEntity(geo::Arc{{0.0, 0.0}, 10.0, geo::Angle::fromDegrees(0.0), geo::Angle::fromDegrees(90.0)});
    const auto tool = started(ToolKind::Lengthen, host);
    const auto sweep = [&] { return geometryOf<geo::Arc>(host.doc.entities().front()).sweepAngle().degrees(); };
    SECTION("added") {
        for (const char* typed : {"D", "K", "-30"}) {
            REQUIRE(applyTypedInput(*tool, host, typed, {}));
        }
        tool->onPoint(host, {0.0, 10.0});
        CHECK(geo::isClose(sweep(), 60.0, 1e-9));
    }
    SECTION("total") {
        for (const char* typed : {"C", "K", "200"}) {
            REQUIRE(applyTypedInput(*tool, host, typed, {}));
        }
        tool->onPoint(host, {0.0, 10.0});
        CHECK(geo::isClose(sweep(), 200.0, 1e-9));
    }
}

TEST_CASE("The end of an object is dragged", "[tools][lengthen]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0.0, 0.0}, {10.0, 0.0}});
    const auto tool = started(ToolKind::Lengthen, host);
    REQUIRE(applyTypedInput(*tool, host, "_DY", {}));
    CHECK_FALSE(tool->acquiresPoints());
    tool->onPoint(host, {9.0, 0.0});
    CHECK(tool->acquiresPoints());
    CHECK(tool->preview(host.doc, {}, {14.0, 3.0}).shapes.size() == 1);
    CHECK(tool->preview(host.doc, {}, {-14.0, 3.0}).shapes.empty());
    tool->onPoint(host, {14.0, 3.0});
    CHECK(geo::areClose(lineIn(host).end, {14.0, 0.0}));
    CHECK_FALSE(tool->acquiresPoints()); // the next object
}

TEST_CASE("A circle has no end to drag", "[tools][lengthen]") {
    FakeHost host;
    host.doc.addEntity(geo::Circle{{0.0, 0.0}, 10.0});
    const auto tool = started(ToolKind::Lengthen, host);
    REQUIRE(applyTypedInput(*tool, host, "Y", {}));
    tool->onPoint(host, {10.0, 0.0});
    CHECK_FALSE(tool->acquiresPoints());
    CHECK(host.prompts[host.prompts.size() - 2] == "PRZEDŁUŻ Obiekt zamknięty nie ma końca do przesunięcia.");
}
