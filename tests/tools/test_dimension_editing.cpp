// DIMSPACE, DIMBREAK, DIMTEXT..., DIMOBLIQUE, DIMUPDATE and DIMREASSOCIATE.

#include "fake_host.hpp"

#include <pongocad/core/geometry/Dimension.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Associations.hpp>

#include <cmath>
#include <numeric>

using namespace pongocad::test;
using geo::DimensionKind;

namespace {

geo::Dimension linear(double y, double from = 0, double to = 100) {
    geo::Dimension d;
    d.first = {from, 0};
    d.second = {to, 0};
    d.linePoint = {from, y};
    return d;
}

geo::Dimension at(const FakeHost& host, model::EntityId id) {
    return geometryOf<geo::Dimension>(*host.doc.findEntity(id));
}

/// Of all the lines drawn.
double drawnLength(const geo::Dimension& d) {
    const auto lines = d.parts().lines;
    return std::accumulate(lines.begin(), lines.end(), 0.0, [](double sum, const auto& l) { return sum + l.length(); });
}

geo::Angle degrees(double value) {
    return geo::Angle::fromDegrees(value);
}

} // namespace

TEST_CASE("DIMSPACE puts dimension lines at equal distances on both sides", "[tools][dimension]") {
    FakeHost host;
    const auto far = host.doc.addEntity(linear(50));
    const auto near = host.doc.addEntity(linear(27, 0, 40));
    const auto beside = host.doc.addEntity(linear(27, 40, 80)); // in one row with the one before
    const auto below = host.doc.addEntity(linear(-7));
    auto upright = linear(0);
    upright.rotation = degrees(90);
    upright.second = {0, 60};
    upright.linePoint = {-9, 0};
    const auto other = host.doc.addEntity(upright);
    const auto base = host.doc.addEntity(linear(20)); // the last one is picked
    host.selected = {base, far, near, beside, below, other};

    auto tool = started(ToolKind::DimSpace, host);
    tool->onPoint(host, {30, 20});
    REQUIRE(tool->onNumber(host, 10, {}));
    CHECK(tool->isFinished());
    CHECK(geo::isClose(at(host, base).linePoint.y, 20));
    CHECK(geo::isClose(at(host, near).linePoint.y, 30));
    CHECK(geo::isClose(at(host, beside).linePoint.y, 30));
    CHECK(geo::isClose(at(host, far).linePoint.y, 40));
    CHECK(geo::isClose(at(host, below).linePoint.y, 10));
    CHECK(geo::isClose(at(host, other).linePoint.x, -9)); // not parallel
}

TEST_CASE("DIMSPACE with 0 makes one line and Enter chooses the distance", "[tools][dimension]") {
    for (const bool automatic : {false, true}) {
        FakeHost host;
        const auto base = host.doc.addEntity(linear(20, 0, 40));
        const auto next = host.doc.addEntity(linear(27, 40, 80));
        host.selected = {base, next};
        auto tool = started(ToolKind::DimSpace, host);
        tool->onPoint(host, {10, 20});
        if (automatic) {
            tool->finish(host);
            CHECK(at(host, next).linePoint.y > 20 + at(host, base).style.textHeight);
        } else {
            tool->onNumber(host, 0, {});
            CHECK(geo::isClose(at(host, next).linePoint.y, 20));
        }
    }
}

TEST_CASE("DIMBREAK cuts the lines where objects cross and makes them whole again", "[tools][dimension]") {
    FakeHost host;
    const auto id = host.doc.addEntity(linear(20));
    host.doc.addEntity(geo::LineSegment{{30, 10}, {30, 30}});
    host.doc.addEntity(geo::LineSegment{{70, 20}, {70, 30}}); // only touches the line
    const double whole = drawnLength(at(host, id));

    host.selected = {id};
    started(ToolKind::DimBreak, host)->finish(host);
    const auto cut = at(host, id);
    REQUIRE(cut.breaks.size() == 1);
    CHECK(geo::areClose(geo::midpoint(cut.breaks[0].start, cut.breaks[0].end), {30, 20}));
    CHECK(geo::isClose(drawnLength(cut), whole - 1.5 * cut.style.arrowSize, 1e-6));
    CHECK(geo::isClose(cut.value(), 100));

    host.selected = {id};
    auto tool = started(ToolKind::DimBreak, host);
    REQUIRE(tool->onKeyword(host, "R"));
    CHECK(at(host, id).breaks.empty());
    CHECK(geo::isClose(drawnLength(at(host, id)), whole));
}

TEST_CASE("DIMBREAK cuts the arc of an angular dimension", "[tools][dimension]") {
    FakeHost host;
    geo::Dimension d;
    d.kind = DimensionKind::Angular;
    d.vertex = {0, 0};
    d.first = {50, 0};
    d.second = {0, 50};
    d.linePoint = geo::Vec2::fromPolar(40, degrees(45));
    const auto id = host.doc.addEntity(d);
    host.doc.addEntity(geo::LineSegment{{0, 0}, geo::Vec2::fromPolar(80, degrees(20))});
    const auto pieces = d.parts().arcs.size();
    host.selected = {id};
    started(ToolKind::DimBreak, host)->finish(host);
    CHECK(at(host, id).parts().arcs.size() == pieces + 1);
}

TEST_CASE("DIMBREAK leaves the arrowhead on the measured circle", "[tools][dimension]") {
    FakeHost host;
    host.doc.addEntity(geo::Circle{{0, 0}, 10});
    geo::Dimension d;
    d.kind = DimensionKind::Radius;
    d.second = {10, 0};
    d.linePoint = {40, 0};
    const auto id = host.doc.addEntity(d);
    host.selected = {id};
    started(ToolKind::DimBreak, host)->finish(host);
    CHECK(at(host, id).breaks.empty());
}

TEST_CASE("Breaks move with the dimension", "[tools][dimension]") {
    auto d = linear(20);
    d.breaks = {{{28, 20}, {32, 20}}};
    const auto moved = std::get<geo::Dimension>(model::rotateGeometry(model::translateGeometry(d, {5, 7}), {3, 4}, degrees(33)));
    CHECK(geo::isClose(drawnLength(moved), drawnLength(d), 1e-6));
    CHECK(drawnLength(d) < drawnLength(linear(20)));
}

TEST_CASE("DIMOBLIQUE slants the extension lines and keeps the value", "[tools][dimension]") {
    FakeHost host;
    auto slope = linear(60);
    slope.second = {100, 30};
    const auto id = host.doc.addEntity(slope);
    host.selected = {id};
    auto tool = started(ToolKind::DimOblique, host);
    REQUIRE(tool->onNumber(host, 60, {}));
    const auto d = at(host, id);
    CHECK(geo::isClose(d.value(), 100));
    const auto extension = d.parts().lines.front();
    CHECK(geo::isClose(std::tan((extension.end - extension.start).angle().radians()), std::tan(degrees(60).radians()), 1e-6));
    // The feet, as AutoCAD has them.
    const auto [from, to] = d.lineEnds();
    CHECK(geo::areClose(from, {60 / std::tan(degrees(60).radians()), 60}, 1e-6));
    CHECK(geo::areClose(to, {100 + 30 / std::tan(degrees(60).radians()), 60}, 1e-6));

    host.selected = {id};
    started(ToolKind::DimOblique, host)->finish(host);
    CHECK(geo::areClose(at(host, id).lineEnds()[0], {0, 60}));

    host.selected = {id};
    tool = started(ToolKind::DimOblique, host);
    tool->onNumber(host, 180, {}); // along the line
    CHECK(geo::areClose(at(host, id).lineEnds()[0], {0, 60}));
}

TEST_CASE("A slanted dimension stays slanted when turned and mirrored", "[tools][dimension]") {
    auto d = linear(40);
    REQUIRE(d.slantTo(degrees(60)));
    const auto turned = std::get<geo::Dimension>(model::rotateGeometry(d, {}, degrees(30)));
    CHECK(geo::areClose(turned.lineEnds()[0], d.lineEnds()[0].rotatedAround({}, degrees(30)), 1e-6));
    const auto mirrored = std::get<geo::Dimension>(model::mirrorGeometry(d, {0, 0}, {0, 10}));
    const auto foot = d.lineEnds()[0];
    CHECK(geo::areClose(mirrored.lineEnds()[0], {-foot.x, foot.y}, 1e-6));
}

TEST_CASE("Texts of dimensions go to the ends, turn and come home", "[tools][dimension]") {
    for (const bool backwards : {false, true}) {
        FakeHost host;
        const auto id = host.doc.addEntity(backwards ? linear(20, 100, 0) : linear(20));
        const auto run = [&](ToolKind kind) {
            host.selected = {id};
            CHECK(started(kind, host)->isFinished());
            return at(host, id).parts().text.position;
        };
        const auto home = at(host, id).parts().text.position;
        CHECK(run(ToolKind::DimTextLeft).x < 30);
        CHECK(run(ToolKind::DimTextRight).x > 70);
        CHECK(geo::areClose(run(ToolKind::DimTextCenter), home));

        host.selected = {id};
        started(ToolKind::DimTextAngle, host)->onNumber(host, 90, {});
        CHECK(geo::isClose(at(host, id).parts().text.rotation.degrees(), 90));
        run(ToolKind::DimTextHome);
        CHECK(!at(host, id).textAngle);
        CHECK(!at(host, id).textShift);
    }
}

TEST_CASE("DIMUPDATE gives the current style", "[tools][dimension]") {
    FakeHost host;
    auto old = linear(20);
    old.style.name = "Old";
    old.style.textHeight = 9;
    const auto id = host.doc.addEntity(old);
    host.doc.addEntity(geo::Circle{{0, 0}, 5});
    host.selected = {id, host.doc.entities().back().id};
    started(ToolKind::DimUpdate, host);
    CHECK(at(host, id).style == host.doc.currentDimensionStyle());
}

TEST_CASE("DIMREASSOCIATE makes a dimension follow an object", "[tools][dimension][associations]") {
    FakeHost host;
    const auto id = host.doc.addEntity(linear(20, 1, 90)); // on nothing
    const auto line = host.doc.addEntity(geo::LineSegment{{0, -10}, {80, -10}});
    auto tool = started(ToolKind::DimReassociate, host);
    tool->onPoint(host, {40, 20});
    tool->onPoint(host, {0, -10});
    tool->onPoint(host, {80, -10});
    CHECK(tool->isFinished());
    CHECK(geo::isClose(at(host, id).value(), 80));
    const auto* links = host.doc.findEntity(id)->links.get();
    REQUIRE(links != nullptr);
    CHECK(links->points[0]->object == line);
    CHECK(links->points[1]->object == line);
    CHECK(geo::isClose(at(host, id).linePoint.y, 20));
}

TEST_CASE("DIMREASSOCIATE moves a radius to another circle", "[tools][dimension][associations]") {
    FakeHost host;
    geo::Dimension d;
    d.kind = DimensionKind::Radius;
    d.first = {0, 0};
    d.second = {10, 0};
    d.linePoint = {25, 0};
    const auto id = host.doc.addEntity(d);
    host.doc.addEntity(geo::Circle{{200, 0}, 30});
    auto tool = started(ToolKind::DimReassociate, host);
    tool->onPoint(host, {5, 0});
    tool->onPoint(host, {200, 30});
    CHECK(tool->isFinished());
    CHECK(geo::isClose(at(host, id).value(), 30));
    CHECK(geo::areClose(at(host, id).first, {200, 0}));
    CHECK(host.doc.findEntity(id)->links != nullptr);
}

TEST_CASE("DIMDISASSOCIATE leaves dimensions as they are", "[tools][dimension][associations]") {
    FakeHost host;
    const auto line = host.doc.addEntity(geo::LineSegment{{0, 0}, {80, 0}});
    const auto id = host.doc.addEntity(linear(20, 0, 80));
    auto entity = *host.doc.findEntity(id);
    entity.links = model::linksOf(host.doc, entity);
    REQUIRE(entity.links != nullptr);
    host.doc.updateEntity(entity);

    host.selected = {line, id};
    CHECK(started(ToolKind::DimDisassociate, host)->isFinished());
    CHECK(host.doc.findEntity(id)->links == nullptr);
    CHECK(geo::isClose(at(host, id).value(), 80));
    CHECK(host.prompts.back().ends_with("1"));
    host.undoLast();
    CHECK(host.doc.findEntity(id)->links != nullptr);
}
