// Dimensions and hatches follow the objects they were put on.

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/commands/Paste.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Associations.hpp>
#include <microcad/core/model/EditGeometry.hpp>
#include <microcad/core/model/HatchBoundary.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <numbers>
#include <vector>

namespace geo = microcad::core::geometry;
using namespace microcad::core::model;
using namespace microcad::core::commands;
using Catch::Approx;

namespace {

struct Drawing {
    Document doc;
    UndoStack undo;

    EntityId add(EntityGeometry geometry) {
        auto command = std::make_unique<AddEntityCommand>(std::move(geometry));
        const auto& ref = *command;
        undo.executeAndPush(std::move(command), doc);
        return ref.createdEntityId();
    }
    void change(EntityId id, EntityGeometry geometry) {
        auto after = *doc.findEntity(id);
        after.geometry = std::move(geometry);
        undo.executeAndPush(std::make_unique<ModifyEntitiesCommand>(std::vector{*doc.findEntity(id)}, std::vector{after}), doc);
    }
    void move(const std::vector<EntityId>& ids, const geo::Vec2& delta) {
        std::vector<Entity> before;
        std::vector<Entity> after;
        for (const auto id : ids) {
            before.push_back(*doc.findEntity(id));
            after.push_back(before.back());
            after.back().geometry = translateGeometry(before.back().geometry, delta);
        }
        undo.executeAndPush(std::make_unique<ModifyEntitiesCommand>(before, after), doc);
    }
    void erase(EntityId id) { undo.executeAndPush(std::make_unique<RemoveEntitiesCommand>(std::vector{id}), doc); }

    EntityId hatch(const geo::Vec2& inside) {
        geo::Hatch h;
        h.loops = HatchBoundary{doc}.around(inside).value();
        return add(h);
    }
    [[nodiscard]] geo::Dimension dimension(EntityId id) const { return std::get<geo::Dimension>(doc.findEntity(id)->geometry); }
    [[nodiscard]] geo::Hatch hatchOf(EntityId id) const { return std::get<geo::Hatch>(doc.findEntity(id)->geometry); }
    [[nodiscard]] bool linked(EntityId id) const { return doc.findEntity(id)->links != nullptr; }
};

geo::Dimension measure(geo::DimensionKind kind, geo::Vec2 a, geo::Vec2 b, geo::Vec2 line, geo::Vec2 vertex = {}) {
    geo::Dimension d;
    d.kind = kind;
    d.first = a;
    d.second = b;
    d.linePoint = line;
    d.vertex = vertex;
    return d;
}

const auto kRoom = geo::Polyline::makeRectangle({0, 0}, {10, 6});

} // namespace

TEST_CASE("A dimension follows the line it measures", "[model][links]") {
    Drawing d;
    const auto line = d.add(geo::LineSegment{{0, 0}, {10, 0}});
    const auto dim = d.add(measure(geo::DimensionKind::Linear, {0, 0}, {10, 0}, {10, 5}));
    REQUIRE(d.linked(dim));

    d.move({line}, {3, 4});
    CHECK(geo::areClose(d.dimension(dim).first, {3, 4}));
    CHECK(geo::areClose(d.dimension(dim).second, {13, 4}));
    CHECK(d.dimension(dim).linePoint.y == Approx(9));
    d.change(line, geo::LineSegment{{3, 4}, {28, 4}});
    CHECK(d.dimension(dim).value() == Approx(25));
    CHECK(d.dimension(dim).linePoint.y == Approx(9));

    // One step each, both ways.
    d.undo.undo(d.doc);
    CHECK(d.dimension(dim).value() == Approx(10));
    d.undo.undo(d.doc);
    CHECK(geo::areClose(d.dimension(dim).first, {0, 0}));
    d.undo.redo(d.doc);
    d.undo.redo(d.doc);
    CHECK(d.dimension(dim).value() == Approx(25));

    SECTION("moved together they stay together") {
        d.move({line, dim}, {1, 1});
        CHECK(geo::areClose(d.dimension(dim).first, {4, 5}));
        CHECK(d.dimension(dim).linePoint.y == Approx(10));
        CHECK(d.linked(dim));
    }
    SECTION("taken away it stops following") {
        d.move({dim}, {0, 20});
        CHECK_FALSE(d.linked(dim));
        d.move({line}, {1, 1});
        CHECK(geo::areClose(d.dimension(dim).first, {3, 24}));
    }
    SECTION("its line can be placed anew") {
        auto g = d.dimension(dim);
        g.placeLine({5, 40});
        d.change(dim, g);
        CHECK(d.linked(dim));
    }
    SECTION("it outlives the object") {
        d.erase(line);
        CHECK(d.dimension(dim).value() == Approx(25));
        CHECK_FALSE(d.linked(dim));
        d.undo.undo(d.doc);
        CHECK(d.linked(dim));
    }
}

TEST_CASE("An aligned dimension turns with its line and keeps its distance", "[model][links]") {
    Drawing d;
    const auto line = d.add(geo::LineSegment{{0, 0}, {10, 0}});
    const auto dim = d.add(measure(geo::DimensionKind::Aligned, {0, 0}, {10, 0}, {10, 5}));
    d.change(line, geo::LineSegment{{0, 0}, {0, 20}});
    const auto now = d.dimension(dim);
    CHECK(now.value() == Approx(20));
    CHECK(now.linePoint.x == Approx(-5));
}

TEST_CASE("Radius and diameter follow the circle", "[model][links]") {
    Drawing d;
    const auto circle = d.add(geo::Circle{{0, 0}, 5});
    const auto diameter = d.add(measure(geo::DimensionKind::Diameter, {-3, -4}, {3, 4}, {6, 8}));
    const auto arc = d.add(geo::Arc{{50, 0}, 8, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(90)});
    const auto radius = d.add(measure(geo::DimensionKind::Radius, {50, 0}, {50, 8}, {50, 4}));
    d.change(circle, geo::Circle{{10, 0}, 10});
    CHECK(d.dimension(diameter).value() == Approx(20));
    CHECK(geo::areClose(d.dimension(diameter).second, {16, 8}));
    CHECK(d.dimension(diameter).linePoint.distanceTo({10, 0}) == Approx(15)); // 5 outside, as before
    d.change(arc, geo::Arc{{50, 0}, 16, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(90)});
    CHECK(d.dimension(radius).value() == Approx(16));
    CHECK(d.dimension(radius).linePoint.y == Approx(8));
}

TEST_CASE("An angle follows its arms", "[model][links]") {
    Drawing d;
    const auto flat = d.add(geo::LineSegment{{2, 0}, {10, 0}}); // the arms do not meet
    const auto steep = d.add(geo::LineSegment{{0, 2}, {0, 10}});
    const auto angle = geo::Dimension::betweenLines({{2, 0}, {10, 0}}, {{0, 2}, {0, 10}}, {4, 4});
    const auto dim = d.add(*angle);
    REQUIRE(d.linked(dim));
    d.change(steep, geo::LineSegment{{2, 2}, {10, 10}});
    CHECK(d.dimension(dim).value() == Approx(45));
    CHECK(d.dimension(dim).linePoint.distanceTo({0, 0}) == Approx(std::sqrt(32.0)));
    CHECK(d.dimension(dim).linePoint.angle().degrees() == Approx(22.5));
    d.move({flat, steep}, {5, 5});
    CHECK(geo::areClose(d.dimension(dim).vertex, {5, 5}));
    d.change(steep, geo::LineSegment{{0, 9}, {10, 9}}); // parallel: no angle
    CHECK(d.dimension(dim).value() == Approx(45));
    CHECK_FALSE(d.linked(dim));

    const auto room = d.add(geo::Polyline::makeRectangle({100, 0}, {110, 10}));
    const auto corner = d.add(measure(geo::DimensionKind::Angular, {110, 0}, {100, 10}, {103, 3}, {100, 0}));
    d.move({room}, {0, 7});
    CHECK(geo::areClose(d.dimension(corner).vertex, {100, 7}));
    CHECK(geo::areClose(d.dimension(corner).linePoint, {103, 10}));
}

TEST_CASE("A dimension goes with crossings, corners and blocks", "[model][links]") {
    Drawing d;
    const auto across = d.add(geo::LineSegment{{0, 5}, {20, 5}});
    const auto up = d.add(geo::LineSegment{{4, 0}, {4, 12}});
    const auto dim = d.add(measure(geo::DimensionKind::Linear, {0, 5}, {4, 5}, {4, 8}));
    d.move({up}, {6, 0});
    CHECK(d.dimension(dim).value() == Approx(10));
    d.move({across}, {0, 1});
    CHECK(geo::areClose(d.dimension(dim).second, {10, 6}));

    const auto room = d.add(geo::Polyline::makeRectangle({100, 0}, {110, 6}));
    const auto width = d.add(measure(geo::DimensionKind::Linear, {100, 6}, {110, 6}, {110, 9}));
    auto wider = kRoom;
    for (auto& v : wider.vertices) {
        v.position = {v.position.x > 5 ? 114.0 : 100.0, v.position.y};
    }
    d.change(room, wider);
    CHECK(d.dimension(width).value() == Approx(14));
    // Exactly one width further every corner lands on another one.
    d.move({room}, {14, 0});
    CHECK(geo::areClose(d.dimension(width).first, {114, 6}));
    // A rounded corner renumbers the vertices.
    auto rounded = std::get<geo::Polyline>(d.doc.findEntity(room)->geometry);
    rounded.vertices.front() = {{115, 0}};
    rounded.vertices.insert(rounded.vertices.begin(), geo::PolylineVertex{{114, 1}, 0.4});
    d.change(room, rounded);
    CHECK(geo::areClose(d.dimension(width).first, {114, 6}));
    CHECK(d.dimension(width).value() == Approx(14));

    Entity part;
    part.geometry = geo::LineSegment{{0, 0}, {3, 0}};
    const auto block = makeBlock("OKNO", {0, 0}, {part});
    const auto window = d.add(Insert{block, {200, 0}, 1, 1, {}});
    const auto opening = d.add(measure(geo::DimensionKind::Linear, {200, 0}, {203, 0}, {203, 4}));
    d.change(window, Insert{block, {210, 0}, 2, 2, {}});
    CHECK(d.dimension(opening).value() == Approx(6));
}

TEST_CASE("Cutting and breaking up keeps dimensions on what is left", "[model][links]") {
    Drawing d;
    const auto line = d.add(geo::LineSegment{{0, 0}, {30, 0}});
    const auto dim = d.add(measure(geo::DimensionKind::Linear, {0, 0}, {30, 0}, {30, 5}));
    std::vector<AddEntitiesCommand::NewEntitySpec> specs(2);
    specs[0].geometry = geo::LineSegment{{0, 0}, {10, 0}};
    specs[0].keeps = line;
    specs[1].geometry = geo::LineSegment{{20, 0}, {30, 0}};
    d.undo.executeAndPush(std::make_unique<ReplaceEntitiesCommand>(std::vector{line}, specs), d.doc);
    CHECK(d.dimension(dim).value() == Approx(30));
    REQUIRE(d.doc.findEntity(line) != nullptr); // the same object, shortened
    const auto rest = d.doc.entities().back().id;
    d.move({rest}, {5, 0});
    CHECK(d.dimension(dim).value() == Approx(35));
    d.undo.undo(d.doc);
    d.undo.undo(d.doc);
    CHECK(std::get<geo::LineSegment>(d.doc.findEntity(line)->geometry).end.x == Approx(30));

    const auto room = d.add(geo::Polyline::makeRectangle({100, 0}, {110, 6}));
    const auto width = d.add(measure(geo::DimensionKind::Linear, {100, 6}, {110, 6}, {110, 9}));
    std::vector<AddEntitiesCommand::NewEntitySpec> pieces;
    for (const auto& piece : explodeGeometry(d.doc.findEntity(room)->geometry)) {
        pieces.push_back(AddEntitiesCommand::NewEntitySpec::like(*d.doc.findEntity(room), piece));
    }
    d.undo.executeAndPush(std::make_unique<ReplaceEntitiesCommand>(std::vector{room}, pieces), d.doc);
    CHECK(d.linked(width));
    CHECK(d.dimension(width).value() == Approx(10));
}

TEST_CASE("Hatches follow their boundary", "[model][links][hatch]") {
    Drawing d;
    const auto room = d.add(kRoom);
    const auto column = d.add(geo::Circle{{5, 3}, 1});
    const auto hatch = d.hatch({1, 1});
    const double pi = std::numbers::pi;
    REQUIRE(d.linked(hatch));
    CHECK(d.hatchOf(hatch).area() == Approx(60 - pi));

    d.change(column, geo::Circle{{6, 3}, 2});
    CHECK(d.hatchOf(hatch).area() == Approx(60 - 4 * pi));
    d.move({room, column}, {100, 50});
    CHECK(d.hatchOf(hatch).contains({101, 51}));
    CHECK(d.hatchOf(hatch).area() == Approx(60 - 4 * pi));
    CHECK(geo::areClose(d.hatchOf(hatch).origin, {100, 50}));
    d.erase(column);
    CHECK(d.hatchOf(hatch).area() == Approx(60));
    d.change(room, geo::Polyline::makeRectangle({0, 0}, {20, 6}));
    CHECK(d.hatchOf(hatch).area() == Approx(120));
    for (int i = 0; i < 4; ++i) {
        d.undo.undo(d.doc);
    }
    CHECK(d.hatchOf(hatch).area() == Approx(60 - pi));
    d.move({hatch}, {0, 100});
    CHECK_FALSE(d.linked(hatch));
}

TEST_CASE("A hatch keeps to its side of a wall", "[model][links][hatch]") {
    Drawing d;
    const auto left = d.add(geo::LineSegment{{0, 0}, {0, 10}});
    d.add(geo::LineSegment{{0, 0}, {10, 0}});
    d.add(geo::LineSegment{{0, 10}, {10, 10}});
    const auto right = d.add(geo::LineSegment{{10, 0}, {10, 10}});
    const auto wall = d.add(geo::LineSegment{{5, 0}, {5, 10}});
    const auto hatch = d.hatch({1, 1});
    for (const double x : {2.0, 8.0, 0.5, 5.0}) {
        d.change(wall, geo::LineSegment{{x, 0}, {x, 10}});
        CHECK(d.hatchOf(hatch).area() == Approx(10 * x));
        CHECK(d.hatchOf(hatch).contains({0.25, 5}));
    }
    SECTION("no new area opens past a lost edge") {
        d.erase(left);
        CHECK_FALSE(d.linked(hatch));
        CHECK(d.hatchOf(hatch).area() == Approx(50));
    }
    SECTION("the other room does not matter") {
        d.erase(right);
        CHECK(d.linked(hatch));
        CHECK(d.hatchOf(hatch).area() == Approx(50));
    }
}

TEST_CASE("A rounded corner rounds the hatch", "[model][links][hatch]") {
    Drawing d;
    const auto a = d.add(geo::LineSegment{{0, 0}, {10, 0}});
    const auto b = d.add(geo::LineSegment{{0, 0}, {0, 10}});
    d.add(geo::LineSegment{{10, 0}, {0, 10}});
    const auto hatch = d.hatch({2, 2});
    const auto corner = filletCurves(d.doc.findEntity(a)->geometry, {5, 0}, d.doc.findEntity(b)->geometry, {0, 5}, 2);
    REQUIRE(corner);
    std::vector<AddEntitiesCommand::NewEntitySpec> specs(3);
    specs[0].geometry = corner->first;
    specs[0].keeps = a;
    specs[1].geometry = corner->second;
    specs[1].keeps = b;
    specs[2].geometry = *corner->bridge;
    d.undo.executeAndPush(std::make_unique<ReplaceEntitiesCommand>(std::vector{a, b}, specs), d.doc);
    CHECK(d.hatchOf(hatch).area() == Approx(50 - (4 - std::numbers::pi)));
    CHECK(d.doc.findEntity(hatch)->links->boundary.size() == 4);
}

TEST_CASE("Copies follow the copies", "[model][links]") {
    Drawing d;
    const auto room = d.add(kRoom);
    const auto dim = d.add(measure(geo::DimensionKind::Linear, {0, 6}, {10, 6}, {10, 9}));
    const auto hatch = d.hatch({1, 1});
    const std::vector ids{room, dim, hatch};
    const auto check = [&](Document& doc, std::size_t from, std::size_t dimensionAt, std::size_t hatchAt) {
        const auto copy = doc.entities()[from];
        auto wide = copy;
        wide.geometry = geo::Polyline::makeRectangle(
            copy.boundingBox().min, copy.boundingBox().max + geo::Vec2{10, 0}
        );
        UndoStack{}.executeAndPush(std::make_unique<ModifyEntitiesCommand>(std::vector{copy}, std::vector{wide}), doc);
        CHECK(std::get<geo::Dimension>(doc.entities()[dimensionAt].geometry).value() == Approx(20));
        CHECK(std::get<geo::Hatch>(doc.entities()[hatchAt].geometry).area() == Approx(120));
        CHECK(d.dimension(dim).value() == Approx(10));
    };
    std::vector<AddEntitiesCommand::NewEntitySpec> specs;
    for (const auto id : ids) {
        const auto& e = *d.doc.findEntity(id);
        specs.push_back(AddEntitiesCommand::NewEntitySpec::like(e, translateGeometry(e.geometry, {10, 0})));
    }
    d.undo.executeAndPush(std::make_unique<AddEntitiesCommand>(specs), d.doc);
    check(d.doc, 3, 4, 5);

    const auto objects = std::make_shared<const Document>(copyOfObjects(d.doc, ids));
    d.undo.executeAndPush(std::make_unique<PasteCommand>(objects, geo::Vec2{0, 100}, "WKLEJ"), d.doc);
    check(d.doc, 7, 8, 6); // the hatch is drawn first

    // A dimension copied alone follows nothing.
    const auto alone = copyOfObjects(d.doc, std::vector{dim});
    CHECK_FALSE(alone.entities().front().links);
}

TEST_CASE("A preview shows followers as the change will leave them", "[associations][preview]") {
    Drawing d;
    const auto wall = d.add(geo::Polyline::makeRectangle({0, 0}, {100, 60}));
    const auto lone = d.add(geo::LineSegment{{0, 200}, {50, 200}});
    const auto width = d.add(measure(geo::DimensionKind::Linear, {0, 60}, {100, 60}, {50, 80}));
    const auto fill = d.hatch({10, 10});
    REQUIRE(d.linked(width));
    REQUIRE(d.linked(fill));
    const auto change = [](const Entity& e) { return scaleGeometry(e.geometry, {0, 0}, 1.5); };

    CHECK(followersOf(d.doc, std::vector{lone}, change).empty());
    CHECK(followersOf(d.doc, {}, change).empty());
    const auto expected = followersOf(d.doc, std::vector{wall}, change);
    REQUIRE(expected.size() == 2);
    CHECK(d.dimension(width).value() == Approx(100.0)); // the drawing is as it was
    d.change(wall, change(*d.doc.findEntity(wall)));
    for (const auto& entity : expected) {
        const auto& real = d.doc.findEntity(entity.id)->geometry;
        if (const auto* shown = std::get_if<geo::Dimension>(&entity.geometry)) {
            const auto& dimension = std::get<geo::Dimension>(real);
            CHECK(geo::areClose(shown->first, dimension.first));
            CHECK(geo::areClose(shown->second, dimension.second));
            CHECK(geo::areClose(shown->linePoint, dimension.linePoint));
        } else {
            const auto& loops = std::get<geo::Hatch>(entity.geometry).loops;
            const auto& realLoops = std::get<geo::Hatch>(real).loops;
            REQUIRE(loops.size() == 1);
            REQUIRE(realLoops.size() == 1);
            CHECK(std::ranges::equal(loops[0].vertices, realLoops[0].vertices, [](const auto& a, const auto& b) {
                return geo::areClose(a.position, b.position);
            }));
        }
    }
    CHECK(d.dimension(width).value() == Approx(150.0));
}
