// ARC: through three points and from the start, the end, the center and one value.

#include "fake_host.hpp"

#include <pongocad/tools/ToolInput.hpp>

using namespace pongocad::test;
using pongocad::tools::ArcWay;

namespace {

struct Drawing {
    FakeHost host;
    std::unique_ptr<pongocad::tools::Tool> tool;

    explicit Drawing(ArcWay way = ArcWay::ThreePoints) {
        host.settings().arcWay = way;
        tool = started(ToolKind::Arc, host);
    }
    void type(std::initializer_list<const char*> lines) {
        for (const char* line : lines) {
            INFO(line);
            REQUIRE(applyTypedInput(*tool, host, line, {}));
        }
    }
    [[nodiscard]] geo::Arc arc() const {
        REQUIRE(tool->isFinished());
        REQUIRE(host.doc.entityCount() == 1);
        return geometryOf<geo::Arc>(host.doc.entities().back());
    }
};

void check(const geo::Arc& arc, const geo::Vec2& center, const geo::Vec2& from, const geo::Vec2& to) {
    CHECK(geo::areClose(arc.center, center, 1e-9));
    CHECK(geo::areClose(arc.startPoint(), from, 1e-9));
    CHECK(geo::areClose(arc.endPoint(), to, 1e-9));
}

} // namespace

TEST_CASE("Arc through three points", "[tools][arc]") {
    Drawing d;
    d.type({"5,0", "0,5"});
    d.tool->onPoint(d.host, {10.0, -5.0}); // on one line
    CHECK(d.host.prompts.back() == "ŁUK Określ punkt końcowy łuku:");
    d.type({"-5,0"});
    check(d.arc(), {}, {5.0, 0.0}, {-5.0, 0.0});
}

TEST_CASE("Arc from the start and the center", "[tools][arc]") {
    SECTION("end, typed all the way") {
        Drawing d;
        d.type({"5,0", "S", "0,0", "0,20"});
        check(d.arc(), {}, {5.0, 0.0}, {0.0, 5.0});
    }
    SECTION("center first") {
        Drawing d;
        d.type({"S", "0,0", "0,5", "9,0"}); // counterclockwise: the long way
        check(d.arc(), {}, {0.0, 5.0}, {5.0, 0.0});
        CHECK(geo::isClose(d.arc().sweepAngle().degrees(), 270.0));
    }
    SECTION("angle") {
        Drawing d;
        d.type({"5,0", "S", "0,0", "K", "90"});
        check(d.arc(), {}, {5.0, 0.0}, {0.0, 5.0});
    }
    SECTION("clockwise") {
        Drawing d{ArcWay::StartCenterAngle};
        d.type({"5,0", "0,0", "-90"});
        check(d.arc(), {}, {0.0, -5.0}, {5.0, 0.0});
    }
    SECTION("chord") {
        Drawing d{ArcWay::StartCenterLength};
        d.type({"5,0", "0,0", "11"});
        CHECK_FALSE(d.tool->isFinished()); // longer than the diameter
        d.type({"5"});
        CHECK(geo::isClose(d.arc().sweepAngle().degrees(), 60.0, 1e-9));
    }
    SECTION("the longer arc of a chord") {
        Drawing d{ArcWay::StartCenterLength};
        d.type({"5,0", "0,0", "-5"});
        CHECK(geo::isClose(d.arc().sweepAngle().degrees(), 300.0, 1e-9));
        CHECK(geo::areClose(d.arc().startPoint(), {5.0, 0.0}, 1e-9));
    }
}

TEST_CASE("Arc from the start and the end", "[tools][arc]") {
    SECTION("center") {
        Drawing d;
        d.type({"5,0", "K", "0,9", "0,0"});
        check(d.arc(), {}, {5.0, 0.0}, {0.0, 5.0});
    }
    SECTION("angle") {
        Drawing d;
        d.type({"5,0", "K", "0,5", "K", "90"});
        check(d.arc(), {}, {5.0, 0.0}, {0.0, 5.0});
    }
    SECTION("clockwise") {
        Drawing d{ArcWay::StartEndAngle};
        d.type({"5,0", "0,5", "360"});
        CHECK_FALSE(d.tool->isFinished()); // a whole circle is no arc
        d.type({"-90"});
        check(d.arc(), {5.0, 5.0}, {0.0, 5.0}, {5.0, 0.0});
    }
    SECTION("direction") {
        Drawing d;
        d.type({"5,0", "K", "0,5", "I", "0"});
        // Sets off to the right, so it goes the long way round.
        CHECK(geo::areClose(d.arc().startPoint(), {5.0, 0.0}, 1e-9));
        CHECK(geo::isClose(d.arc().sweepAngle().degrees(), 270.0, 1e-9));
        CHECK(geo::areClose(d.arc().center, {5.0, 5.0}, 1e-9));
    }
    SECTION("direction to a point, clockwise") {
        Drawing d{ArcWay::StartEndDirection};
        d.type({"0,0", "10,0"});
        d.tool->onPoint(d.host, {-7.0, 0.0}); // straight away from the end
        CHECK_FALSE(d.tool->isFinished());
        d.tool->onPoint(d.host, {0.0, 3.0});
        check(d.arc(), {5.0, 0.0}, {10.0, 0.0}, {0.0, 0.0});
    }
    SECTION("radius") {
        Drawing d;
        d.type({"5,0", "K", "0,5", "P", "3"});
        CHECK_FALSE(d.tool->isFinished()); // too short to reach
        d.type({"5"});
        check(d.arc(), {}, {5.0, 0.0}, {0.0, 5.0});
    }
    SECTION("the longer arc of a radius") {
        Drawing d{ArcWay::StartEndRadius};
        d.type({"5,0", "0,5", "-5"});
        check(d.arc(), {5.0, 5.0}, {5.0, 0.0}, {0.0, 5.0});
    }
}

TEST_CASE("An arc shows itself and its value before the last click", "[tools][arc]") {
    Drawing d{ArcWay::StartCenterAngle};
    d.type({"5,0"});
    d.tool->onPoint(d.host, {5.0, 0.0}); // no radius
    CHECK(d.host.prompts.back() == "ŁUK Określ środek łuku:");
    d.type({"0,0"});
    const auto shown = d.tool->preview(d.host.doc, {}, {0.0, 8.0});
    REQUIRE_FALSE(shown.shapes.empty());
    CHECK(geo::isClose(std::get<geo::Arc>(shown.shapes.front().geometry).sweepAngle().degrees(), 90.0));
    REQUIRE(shown.labels.size() == 1);
    CHECK(shown.labels.front().text.starts_with("90"));
    CHECK(d.tool->preview(d.host.doc, {}, {0.0, 0.0}).labels.empty());
}
