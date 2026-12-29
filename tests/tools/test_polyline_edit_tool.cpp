// PEDIT: the options, and clicking the vertices.

#include "fake_host.hpp"

#include <pongocad/tools/ToolInput.hpp>

using namespace pongocad::test;

namespace {

struct Editing {
    FakeHost host;
    std::unique_ptr<pongocad::tools::Tool> tool;

    void begin() { tool = started(ToolKind::PolylineEdit, host); }
    void type(const char* text) { REQUIRE(applyTypedInput(*tool, host, text, {})); }
    [[nodiscard]] const geo::Polyline& line() const { return geometryOf<geo::Polyline>(host.doc.entities().front()); }
};

geo::Polyline corner() {
    geo::Polyline out;
    out.vertices = {{{0.0, 0.0}}, {{10.0, 0.0}}, {{10.0, 10.0}}};
    return out;
}

} // namespace

TEST_CASE("A line becomes a polyline and takes in its neighbours", "[tools][pedit]") {
    Editing e;
    const auto id = e.host.doc.addEntity(geo::LineSegment{{0.0, 0.0}, {10.0, 0.0}});
    e.host.doc.addEntity(geo::LineSegment{{10.0, 0.0}, {10.0, 10.0}});
    e.host.doc.addEntity(geo::LineSegment{{40.0, 0.0}, {50.0, 10.0}});
    e.begin();
    CHECK(e.host.prompts.back().starts_with("EDPLIN Wskaż polilinię"));
    e.tool->onPoint(e.host, {4.0, 0.0});
    CHECK(e.line().vertices.size() == 2);

    e.type("D");
    CHECK_FALSE(e.tool->acquiresPoints());
    e.tool->onPoint(e.host, {45.0, 5.0}); // far away
    CHECK(e.host.doc.entityCount() == 3);
    e.tool->onPoint(e.host, {10.0, 7.0});
    CHECK(e.host.doc.entityCount() == 2);
    REQUIRE(e.host.doc.findEntity(id) != nullptr);
    CHECK(geometryOf<geo::Polyline>(*e.host.doc.findEntity(id)).vertices.size() == 3);

    e.tool->finish(e.host); // back to the options
    CHECK_FALSE(e.tool->isFinished());
    e.type("C");
    e.type("C"); // a line again
    CHECK(std::holds_alternative<geo::LineSegment>(e.host.doc.findEntity(id)->geometry));
    e.type("C"); // nothing more of its own
    e.tool->finish(e.host);
    CHECK(e.tool->isFinished());
}

TEST_CASE("The selected polyline is taken at once, closed and opened", "[tools][pedit]") {
    Editing e;
    e.host.selected = {e.host.doc.addEntity(corner())};
    e.begin();
    CHECK(e.host.prompts.back().contains("Zamknij (Z)"));
    e.type("Z");
    CHECK(e.line().closed);
    CHECK(e.host.prompts.back().contains("Otwórz (O)"));
    e.type("O");
    CHECK_FALSE(e.line().closed);
    e.type("_R");
    CHECK(geo::areClose(e.line().vertices.front().position, {10.0, 10.0}));
    e.type("G");
    CHECK(e.line().vertices.front().bulge != 0.0);
    e.type("Y");
    CHECK(e.line().vertices.front().bulge == 0.0);
}

TEST_CASE("Vertices are clicked", "[tools][pedit]") {
    Editing e;
    e.host.selected = {e.host.doc.addEntity(corner())};
    e.begin();
    SECTION("added") {
        e.type("W");
        CHECK(e.tool->acquiresPoints());
        CHECK(e.tool->preview(e.host.doc, {}, {5.0, 2.0}).shapes.size() == 1);
        e.type("5,2");
        e.tool->onPoint(e.host, {10.0, 15.0});
        CHECK(e.line().vertices.size() == 5);
    }
    SECTION("moved") {
        e.type("P");
        e.tool->onPoint(e.host, {9.0, 1.0});
        CHECK(geo::areClose(e.tool->trackingBase().value_or(geo::Vec2{}), {10.0, 0.0}));
        e.tool->onPoint(e.host, {12.0, -3.0});
        CHECK(geo::areClose(e.line().vertices[1].position, {12.0, -3.0}));
        e.tool->onPoint(e.host, {0.0, 1.0}); // the next one, by a distance towards the cursor
        REQUIRE(e.tool->onNumber(e.host, 4.0, {0.0, 9.0}));
        CHECK(geo::areClose(e.line().vertices[0].position, {0.0, 4.0}));
    }
    SECTION("deleted") {
        e.type("U");
        e.tool->onPoint(e.host, {9.0, 1.0});
        CHECK(e.line().vertices.size() == 2);
        e.tool->onPoint(e.host, {9.0, 1.0}); // needs two
        CHECK(e.line().vertices.size() == 2);
    }
}

TEST_CASE("A circle is no polyline", "[tools][pedit]") {
    Editing e;
    e.host.doc.addEntity(geo::Circle{{0.0, 0.0}, 5.0});
    e.begin();
    e.tool->onPoint(e.host, {5.0, 0.0});
    CHECK(e.host.prompts[e.host.prompts.size() - 2] == "EDPLIN To nie jest polilinia, linia ani łuk.");
    CHECK_FALSE(e.tool->isFinished());
}

TEST_CASE("PEDIT gives a polyline a width", "[tools][pedit][width]") {
    Editing e;
    e.host.doc.addEntity(corner());
    e.begin();
    e.tool->onPoint(e.host, {4.0, 0.0});
    e.type("S");
    CHECK_FALSE(e.tool->acquiresPoints());
    e.type("2.5");
    CHECK(e.line().vertices[0].startWidth == 2.5);
    CHECK(e.line().vertices[1].endWidth == 2.5);
    CHECK_FALSE(e.tool->isFinished());
    e.type("S");
    e.type("0");
    CHECK(e.line().vertices[0].startWidth == 0.0);
}

TEST_CASE("PLINE draws an arrow", "[tools][pline][width]") {
    FakeHost host;
    auto tool = started(ToolKind::Polyline, host);
    const auto type = [&](const char* text) { REQUIRE(applyTypedInput(*tool, host, text, {})); };
    type("0,0");
    type("S");
    CHECK_FALSE(tool->acquiresPoints());
    type("1");
    tool->finish(host); // the same at the end
    CHECK(host.prompts.back().starts_with("PLINIA Szerokość 1"));
    type("10,0");
    type("S");
    type("4");
    type("0");
    type("14,0");
    tool->finish(host);
    REQUIRE(tool->isFinished());
    const auto& line = geometryOf<geo::Polyline>(host.doc.entities().front());
    CHECK(line.vertices[0].startWidth == 1.0);
    CHECK(line.vertices[0].endWidth == 1.0);
    CHECK(line.vertices[1].startWidth == 4.0);
    CHECK(line.vertices[1].endWidth == 0.0);

    // The width it ended with goes to the next one: here a thin line.
    tool = started(ToolKind::Polyline, host);
    type("0,50");
    type("S");
    type("3");
    type("3");
    type("10,50");
    tool->finish(host);
    tool = started(ToolKind::Polyline, host);
    type("0,60");
    type("10,60");
    tool->finish(host);
    CHECK(geometryOf<geo::Polyline>(host.doc.entities().back()).vertices[0].startWidth == 3.0);
}

TEST_CASE("One segment gets a width of its own", "[tools][pedit][width]") {
    Editing e;
    e.host.selected = {e.host.doc.addEntity(corner())};
    e.begin();
    e.type("E");
    CHECK(e.tool->preview(e.host.doc, {}, {9.0, 7.0}).shapes.size() == 1);
    e.tool->onPoint(e.host, {9.0, 7.0});
    e.type("3");
    e.tool->finish(e.host); // the same at the end
    CHECK(e.line().vertices[0].startWidth == 0.0);
    CHECK(e.line().vertices[1].startWidth == 3.0);
    CHECK(e.line().vertices[1].endWidth == 3.0);
    e.tool->onPoint(e.host, {9.0, 7.0}); // one after another
    e.tool->finish(e.host);
    e.type("0");
    CHECK(e.line().vertices[1].startWidth == 3.0);
    CHECK(e.line().vertices[1].endWidth == 0.0);
    e.tool->finish(e.host);
    CHECK_FALSE(e.tool->isFinished());
}

TEST_CASE("Many objects are joined over gaps", "[tools][pedit]") {
    Editing e;
    const auto first = e.host.doc.addEntity(geo::LineSegment{{0.0, 0.0}, {9.5, 0.0}});
    const auto second = e.host.doc.addEntity(geo::LineSegment{{10.0, 0.5}, {10.0, 10.0}});
    const auto apart = e.host.doc.addEntity(geo::LineSegment{{50.0, 0.0}, {60.0, 0.0}});
    const auto circle = e.host.doc.addEntity(geo::Circle{{80.0, 0.0}, 5.0});
    e.begin();
    e.type("W"); // many
    CHECK(e.tool->wantsMoreObjects());
    e.host.selected = {circle};
    e.tool->start(e.host);
    CHECK_FALSE(e.tool->wantsMoreObjects());
    e.type("W");
    e.host.selected = {first, second, apart, circle};
    e.tool->start(e.host);
    CHECK(e.host.prompts.back().starts_with("EDPLIN Obiekty: 3."));
    CHECK_FALSE(applyTypedInput(*e.tool, e.host, "P", {})); // vertices are of one polyline

    e.type("D");
    e.tool->finish(e.host); // no gap yet
    CHECK(e.host.doc.entityCount() == 4);
    e.type("D");
    e.type("1");
    CHECK(e.host.settings().joinGap == 1.0);
    CHECK(e.host.doc.entityCount() == 3);
    REQUIRE(e.host.doc.findEntity(first) != nullptr);
    CHECK(geo::areClose(geometryOf<geo::Polyline>(*e.host.doc.findEntity(first)).vertices[1].position, {10.0, 0.0}));
    CHECK(e.host.prompts.back().starts_with("EDPLIN Obiekty: 2."));

    e.type("S");
    e.type("2");
    CHECK(geometryOf<geo::Polyline>(*e.host.doc.findEntity(apart)).vertices[0].startWidth == 2.0);
    e.type("C");
    e.type("C"); // all three again
    CHECK(e.host.prompts.back().starts_with("EDPLIN Obiekty: 3."));
    CHECK(e.host.doc.findEntity(second) != nullptr);
}

TEST_CASE("PEDIT turns polylines into splines", "[tools][pedit]") {
    Editing e;
    e.host.selected = {e.host.doc.addEntity(corner()), e.host.doc.addEntity(geo::LineSegment{{50.0, 0.0}, {60.0, 0.0}})};
    e.begin();
    e.type("L");
    CHECK(e.tool->isFinished());
    CHECK(std::holds_alternative<geo::Spline>(e.host.doc.findEntity(e.host.selected[0])->geometry));
    CHECK(std::holds_alternative<geo::LineSegment>(e.host.doc.findEntity(e.host.selected[1])->geometry));
}
