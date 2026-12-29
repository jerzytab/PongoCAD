#include "fake_host.hpp"

#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/TouchingObjects.hpp>

#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <cmath>

using namespace pongocad::test;
using Catch::Approx;

namespace {

class SightHost : public FakeHost {
public:
    void select(std::span<const model::EntityId> ids) override { selected.assign(ids.begin(), ids.end()); }
    void hideObjects(std::span<const model::EntityId> ids) override { doc.hideObjects(ids); }
    void showHiddenObjects() override { doc.showHiddenObjects(); }
};

geo::Text label(double x, double y, std::string content) {
    geo::Text out;
    out.position = {x, y};
    out.content = std::move(content);
    return out;
}

const geo::Text& textOf(const FakeHost& host, model::EntityId id) {
    return geometryOf<geo::Text>(*host.doc.findEntity(id));
}

double gapBetween(const geo::Text& left, const geo::Text& right) {
    return right.boundingBox().min.x - left.boundingBox().max.x;
}

} // namespace

TEST_CASE("Hidden objects are out of reach until they are shown", "[sight]") {
    SightHost host;
    const auto a = host.doc.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    const auto b = host.doc.addEntity(geo::Circle{{100, 100}, 5});
    const auto revision = host.doc.revision();
    host.selected = {b};
    REQUIRE(started(ToolKind::HideObjects, host)->isFinished());
    CHECK(host.selected.empty());
    CHECK(host.doc.queryEntities({{-500, -500}, {500, 500}}).size() == 1);
    CHECK(host.doc.computeExtents().max.x == Approx(10.0));
    CHECK(host.doc.revision() == revision); // looking is not a change

    started(ToolKind::ShowObjects, host);
    CHECK(host.doc.hiddenObjects().empty());

    host.selected = {b};
    started(ToolKind::IsolateObjects, host);
    CHECK(host.doc.hiddenObjects() == std::set{a});
    const auto c = host.doc.addEntity(geo::Point{{1, 1}}); // drawn later: in sight
    CHECK_FALSE(host.doc.isOutOfReach(*host.doc.findEntity(c)));
}

TEST_CASE("FS selects what touches an object, or the whole chain", "[touching]") {
    SightHost host;
    const auto a = host.doc.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    const auto b = host.doc.addEntity(geo::LineSegment{{10, 0}, {10, 10}});
    const auto c = host.doc.addEntity(geo::LineSegment{{10, 10}, {20, 10}});
    const auto far = host.doc.addEntity(geo::Circle{{50, 50}, 5});
    host.selected = {a};
    started(ToolKind::SelectTouching, host);
    CHECK(host.selected == std::vector{a, b});

    host.selected.clear();
    auto tool = started(ToolKind::SelectTouching, host);
    REQUIRE(tool->onKeyword(host, "C"));
    tool->onPoint(host, {0, 0});
    CHECK(host.selected == std::vector{a, b, c});
    CHECK_FALSE(std::ranges::contains(host.selected, far));
}

TEST_CASE("Objects touch by ends, along each other and by frames", "[touching]") {
    const auto touch = [](const model::EntityGeometry& a, const model::EntityGeometry& b) {
        model::Document doc;
        const auto first = doc.addEntity(a);
        doc.addEntity(b);
        return model::withTouching(doc, std::span{&first, 1}, false).size() == 2;
    };
    const geo::LineSegment line{{0, 0}, {10, 0}};
    CHECK(touch(line, geo::LineSegment{{5, 0}, {15, 0}}));
    CHECK(touch(line, geo::LineSegment{{2, 0}, {8, 0}}));
    CHECK(touch(geo::LineSegment{{2, 0}, {8, 0}}, line));
    CHECK(touch(line, geo::Circle{{5, 3}, 3}));
    CHECK(touch(line, geo::Point{{4, 0}}));
    CHECK(touch(line, label(3, -1, "abc")));
    CHECK(touch(geo::Circle{{0, 0}, 3}, geo::Circle{{0, 0}, 3}));
    CHECK(touch(line, *geo::solidFill({{{0, 0}, {0, 5}, {5, 0}, {5, 5}}})));
    CHECK_FALSE(touch(line, geo::LineSegment{{0, 1}, {10, 1}}));
    CHECK_FALSE(touch(line, geo::LineSegment{{10.01, 0}, {15, 0}}));
}

TEST_CASE("TEXTALIGN moves texts onto a line", "[textalign]") {
    SightHost host;
    const auto a = host.doc.addEntity(label(0, 0, "one"));
    const auto b = host.doc.addEntity(label(30, 4, "three hundred"));
    const auto c = host.doc.addEntity(label(80, -3, "x"));
    const auto line = host.doc.addEntity(geo::LineSegment{{0, 50}, {1, 50}});
    host.selected = {c, line, b, a};

    SECTION("keeping their places") {
        auto tool = started(ToolKind::AlignTexts, host);
        tool->onPoint(host, {0.5, 0.5});
        tool->onPoint(host, {40, 0});
        CHECK(tool->isFinished());
        CHECK(geo::areClose(textOf(host, b).position, {30, 0}));
        CHECK(geo::areClose(textOf(host, c).position, {80, 0}));
        host.undoLast();
        CHECK(geo::areClose(textOf(host, b).position, {30, 4}));
    }
    SECTION("with equal gaps between two points") {
        auto tool = started(ToolKind::AlignTexts, host);
        REQUIRE(tool->onKeyword(host, "P"));
        tool->onPoint(host, {0, 10});
        REQUIRE(tool->onKeyword(host, "E"));
        tool->onPoint(host, {100, 10});
        CHECK(geo::areClose(textOf(host, a).position, {0, 10}));
        CHECK(geo::areClose(textOf(host, c).position, {100, 10}));
        CHECK(gapBetween(textOf(host, a), textOf(host, b)) == Approx(gapBetween(textOf(host, b), textOf(host, c))));
    }
    SECTION("at a given distance from the one that stays") {
        auto tool = started(ToolKind::AlignTexts, host);
        tool->onPoint(host, {31, 5});
        REQUIRE(tool->onKeyword(host, "G"));
        REQUIRE(tool->onNumber(host, 7.0, {}));
        tool->onPoint(host, {60, 4});
        CHECK(geo::areClose(textOf(host, b).position, {30, 4}));
        CHECK(gapBetween(textOf(host, a), textOf(host, b)) == Approx(7.0));
        CHECK(gapBetween(textOf(host, b), textOf(host, c)) == Approx(7.0));
    }
}

TEST_CASE("SOLID draws filled areas one after another", "[solid]") {
    FakeHost host;
    auto tool = started(ToolKind::Solid, host);
    for (const auto& point : {geo::Vec2{0, 0}, {0, 10}, {10, 0}, {10, 10}, {20, 0}, {20, 10}}) {
        tool->onPoint(host, point);
    }
    tool->finish(host);
    REQUIRE(host.doc.entityCount() == 2);
    for (const auto& entity : host.doc.entities()) {
        CHECK(geometryOf<geo::Hatch>(entity).area() == Approx(100.0));
        CHECK(geometryOf<geo::Hatch>(entity).pattern.lines.empty());
    }

    auto triangle = started(ToolKind::Solid, host);
    triangle->onPoint(host, {0, 0});
    triangle->onPoint(host, {10, 0});
    triangle->onPoint(host, {0, 10});
    triangle->finish(host);
    REQUIRE(host.doc.entityCount() == 3);
    CHECK(geometryOf<geo::Hatch>(host.doc.entities().back()).area() == Approx(50.0));
}

TEST_CASE("A solid with crossing sides is two triangles", "[solid]") {
    const auto bow = geo::solidFill({{{0, 0}, {10, 0}, {10, 10}, {0, 10}}});
    REQUIRE(bow);
    CHECK(bow->loops.size() == 2);
    CHECK(bow->area() == Approx(50.0));
    CHECK_FALSE(geo::solidFill({{{0, 0}, {5, 0}, {10, 0}, {10, 0}}}));
}
