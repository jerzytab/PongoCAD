// REVCLOUD, and the corner commands on curves.

#include "fake_host.hpp"

#include <microcad/core/geometry/Ellipse.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

using namespace microcad::test;

TEST_CASE("CHMURKA draws a rectangle of arcs", "[tools][cloud]") {
    FakeHost host;
    auto tool = started(ToolKind::RevisionCloud, host);
    CHECK(tool->onKeyword(host, "A"));
    CHECK(tool->onNumber(host, 10.0, {}));
    CHECK_FALSE(tool->onNumber(host, 10.0, {}));
    tool->onPoint(host, {0, 0});
    CHECK(tool->treatsPairAsRelative());
    CHECK(tool->preview(host.doc, {}, {40, 20}).shapes.size() == 2);
    CHECK(tool->preview(host.doc, {}, {0, 0}).shapes.empty());
    tool->onPoint(host, {40, 20});
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 1);
    CHECK(geometryOf<geo::Polyline>(host.doc.entities()[0]).vertices.size() == 12);
    CHECK(host.toolSettings.cloudArcLength == 10.0); // for the next one
    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 0);
}

TEST_CASE("CHMURKA goes round a polygon", "[tools][cloud]") {
    FakeHost host;
    auto tool = started(ToolKind::RevisionCloud, host);
    CHECK(tool->onKeyword(host, "P"));
    CHECK(tool->onKeyword(host, "S"));
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {30, 0});
    tool->onPoint(host, {99, 99});
    CHECK_FALSE(tool->onKeyword(host, "O")); // too late for another shape
    CHECK(tool->onKeyword(host, "U"));
    tool->onPoint(host, {30, 30});
    tool->onPoint(host, {0, 30});
    tool->finish(host);
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 1);
    const auto box = geometryOf<geo::Polyline>(host.doc.entities()[0]).boundingBox();
    CHECK(geo::isClose(box.min.x, 0.0, 1e-9)); // the arcs go inwards
    CHECK(host.toolSettings.cloudInward);
    CHECK(host.toolSettings.cloudPolygon);
}

TEST_CASE("CHMURKA turns an object into a cloud", "[tools][cloud]") {
    FakeHost host;
    const auto circle = host.doc.addEntity(geo::Circle{{0, 0}, 20});
    geo::Text text;
    text.content = "opis";
    text.position = {100, 100};
    host.doc.addEntity(text);
    auto tool = started(ToolKind::RevisionCloud, host);
    CHECK(tool->onKeyword(host, "O"));
    CHECK_FALSE(tool->acquiresPoints());
    tool->onPoint(host, {101, 101});
    tool->onPoint(host, {500, 500});
    CHECK_FALSE(tool->isFinished());
    tool->onPoint(host, {20, 0});
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 2);
    CHECK(geometryOf<geo::Polyline>(*host.doc.findEntity(circle)).closed);
}

TEST_CASE("FAZUJ takes a line and an arc", "[tools][edit]") {
    FakeHost host;
    const auto line = host.doc.addEntity(geo::LineSegment{{0, 0}, {20, 0}});
    host.doc.addEntity(geo::Arc{{0, 0}, 5, {}, geo::Angle::fromDegrees(90)});
    host.toolSettings.chamferFirstDistance = 3.0;
    host.toolSettings.chamferSecondDistance = 2.0;
    auto tool = started(ToolKind::Chamfer, host);
    tool->onPoint(host, {15, 0});
    tool->onPoint(host, {0, 5});
    CHECK(tool->isFinished());
    CHECK(host.doc.entityCount() == 3);
    CHECK(geo::areClose(geometryOf<geo::LineSegment>(*host.doc.findEntity(line)).start, {8, 0}));
}

TEST_CASE("The fillet tool takes an ellipse", "[tools][edit]") {
    FakeHost host;
    host.doc.addEntity(geo::Ellipse{{0, 0}, {20, 0}, 0.5, {}, geo::Angle::fromDegrees(180)});
    host.doc.addEntity(geo::LineSegment{{0, 0}, {0, 30}});
    host.toolSettings.filletRadius = 2.0;
    auto tool = started(ToolKind::Fillet, host);
    tool->onPoint(host, {0, 25});
    tool->onPoint(host, geo::Ellipse{{0, 0}, {20, 0}, 0.5}.pointAt(geo::Angle::fromDegrees(45)));
    CHECK(tool->isFinished());
    CHECK(host.doc.entityCount() == 3);
}
