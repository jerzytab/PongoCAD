#include <pongocad/core/commands/Audit.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <span>
#include <variant>

namespace commands = pongocad::core::commands;
namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
using commands::Fault;

using Ids = std::vector<model::EntityId>;

namespace {

/// What would be removed, of one kind.
Ids removed(const model::Document& document, Fault fault, double gap = 1.0) {
    Ids out;
    for (const auto& problem : commands::findProblems(document, gap)) {
        if (problem.fault == fault) {
            out.insert(out.end(), problem.removed.begin(), problem.removed.end());
        }
    }
    return out;
}

std::ptrdiff_t count(const model::Document& document, Fault fault, double gap = 1.0) {
    return std::ranges::count(commands::findProblems(document, gap), fault, &commands::Problem::fault);
}

void repairAll(model::Document& document, commands::UndoStack& stack, double gap = 1.0) {
    auto change = commands::repairProblems(document, gap, {}, commands::kFaults);
    REQUIRE(change);
    stack.executeAndPush(std::move(change), document);
}

template <typename Shape>
Shape shapeOf(const model::Document& document, model::EntityId id) {
    const auto* entity = document.findEntity(id);
    REQUIRE(entity != nullptr);
    REQUIRE(std::holds_alternative<Shape>(entity->geometry));
    return std::get<Shape>(entity->geometry);
}

void checkAt(const geo::Vec2& p, double x, double y) {
    CHECK(p.x == Catch::Approx(x).margin(1e-6));
    CHECK(p.y == Catch::Approx(y).margin(1e-6));
}

} // namespace

TEST_CASE("AUDIT finds objects without any size and empty texts", "[audit]") {
    model::Document document;
    document.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    const auto dot = document.addEntity(geo::LineSegment{{5, 5}, {5, 5}});
    const auto none = document.addEntity(geo::Circle{{0, 0}, 0.0});
    geo::Polyline still;
    still.vertices = {geo::Vec2{1, 1}, geo::Vec2{1, 1}};
    const auto same = document.addEntity(still);
    geo::Text text;
    text.content = " \n";
    const auto blank = document.addEntity(text);
    text.content = "Hall";
    document.addEntity(text);
    text.content.clear();
    text.attribute = geo::AttributeDefinition{};
    document.addEntity(text); // has a tag to show
    CHECK(removed(document, Fault::Empty) == Ids{dot, none, same, blank});
    CHECK(commands::findProblems(document, 1.0).size() == 4);
}

TEST_CASE("AUDIT finds doubles that look the same", "[audit]") {
    model::Document document;
    document.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    const auto again = document.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    const auto back = document.addEntity(geo::LineSegment{{10, 0}, {0, 0}});
    document.addEntity(geo::LineSegment{{0, 0}, {10, 0}}, std::nullopt, model::ColorRgb{255, 0, 0});
    document.addEntity(geo::LineSegment{{0, 0}, {10, 0}}, document.layers()[1].id);
    document.addEntity(geo::Circle{{0, 0}, 5});
    const auto ring = document.addEntity(geo::Circle{{0, 0}, 5});
    CHECK(removed(document, Fault::Double) == Ids{again, back, ring});
    CHECK(commands::findProblems(document, 1.0).size() == 3);

    auto locked = document.layers().front();
    locked.locked = true;
    REQUIRE(document.updateLayer(locked));
    CHECK(commands::findProblems(document, 1.0).empty());
}

TEST_CASE("AUDIT compares only objects of the same sheet", "[audit]") {
    model::Document document;
    document.addEntity(geo::Circle{{0, 0}, 5});
    const auto sheet = document.makeLayout();
    document.setLayouts({sheet});
    document.setCurrentSpace(sheet.id);
    document.addEntity(geo::Circle{{0, 0}, 5});
    CHECK(commands::findProblems(document, 1.0).empty());
}

TEST_CASE("AUDIT makes one line of those that cover or continue each other", "[audit]") {
    model::Document document;
    commands::UndoStack stack;
    const auto first = document.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    document.addEntity(geo::LineSegment{{20, 0}, {8, 0}});
    document.addEntity(geo::LineSegment{{20, 0}, {30, 0}});
    const auto sloping = document.addEntity(geo::LineSegment{{0, 50}, {10, 60}});
    document.addEntity(geo::LineSegment{{10, 60}, {20, 70}});
    document.addEntity(geo::LineSegment{{0, 90}, {10, 90}});
    document.addEntity(geo::LineSegment{{10, 90}, {20, 91}}); // turns
    document.addEntity(geo::LineSegment{{20, 91}, {30, 92}}, std::nullopt, model::ColorRgb{255, 0, 0});
    CHECK(count(document, Fault::Overlap) == 1);
    CHECK(count(document, Fault::Joinable) == 1);
    repairAll(document, stack);
    CHECK(document.entityCount() == 5);
    const auto line = shapeOf<geo::LineSegment>(document, first);
    checkAt(line.start, 0, 0);
    checkAt(line.end, 30, 0);
    checkAt(shapeOf<geo::LineSegment>(document, sloping).end, 20, 70);
    CHECK(commands::repairProblems(document, 1.0, {}, commands::kFaults) == nullptr);
    stack.undo(document);
    CHECK(document.entityCount() == 8);
    checkAt(shapeOf<geo::LineSegment>(document, first).end, 10, 0);
}

TEST_CASE("AUDIT makes one arc or a circle of arcs", "[audit]") {
    const auto arc = [](double from, double to) {
        return geo::Arc{{0, 0}, 10, geo::Angle::fromDegrees(from), geo::Angle::fromDegrees(to)};
    };
    model::Document document;
    commands::UndoStack stack;
    SECTION("over the angle 0") {
        const auto one = document.addEntity(arc(10, 60));
        document.addEntity(arc(300, 20));
        CHECK(count(document, Fault::Overlap) == 1);
        repairAll(document, stack);
        const auto now = shapeOf<geo::Arc>(document, one);
        CHECK(now.sweepAngle().degrees() == Catch::Approx(120));
        checkAt(now.startPoint(), 5, -10 * std::sqrt(0.75));
    }
    SECTION("halves") {
        const auto one = document.addEntity(arc(0, 180));
        document.addEntity(arc(180, 360));
        CHECK(count(document, Fault::Joinable) == 1);
        repairAll(document, stack);
        CHECK(shapeOf<geo::Circle>(document, one).radius == Catch::Approx(10));
    }
    SECTION("apart") {
        document.addEntity(arc(0, 80));
        document.addEntity(arc(100, 200));
        CHECK(commands::findProblems(document, 1.0).empty());
    }
    SECTION("on a circle") {
        document.addEntity(arc(0, 80));
        document.addEntity(geo::Circle{{0, 0}, 10});
        repairAll(document, stack);
        CHECK(document.entityCount() == 1);
        CHECK(std::holds_alternative<geo::Circle>(document.entities().front().geometry));
    }
}

TEST_CASE("AUDIT removes a line on a side of a polyline", "[audit]") {
    model::Document document;
    document.addEntity(geo::Polyline::makeRectangle({0, 0}, {100, 50}));
    const auto on = document.addEntity(geo::LineSegment{{20, 0}, {60, 0}});
    document.addEntity(geo::LineSegment{{20, 10}, {60, 10}});
    CHECK(removed(document, Fault::Overlap) == Ids{on});
}

TEST_CASE("AUDIT closes the corners of an outline", "[audit]") {
    model::Document document;
    commands::UndoStack stack;
    const auto bottom = document.addEntity(geo::LineSegment{{0, 0}, {99.7, 0}});
    const auto right = document.addEntity(geo::LineSegment{{100, 0.2}, {100, 50}});
    document.addEntity(geo::LineSegment{{99.5, 50}, {0.5, 50}});
    document.addEntity(geo::LineSegment{{0, 49.5}, {0, 0}});
    CHECK(count(document, Fault::Gap) == 3);
    CHECK(count(document, Fault::Gap, 0.1) == 0);
    const auto problems = commands::findProblems(document, 1.0);
    CHECK(problems.front().gap == Catch::Approx(std::hypot(0.3, 0.2)));

    // One of them alone.
    auto one = commands::repairProblems(document, 1.0, std::span{problems}.first(1), {});
    REQUIRE(one);
    stack.executeAndPush(std::move(one), document);
    checkAt(shapeOf<geo::LineSegment>(document, bottom).end, 100, 0);
    checkAt(shapeOf<geo::LineSegment>(document, right).start, 100, 0);
    CHECK(count(document, Fault::Gap) == 2);
    repairAll(document, stack);
    CHECK(commands::findProblems(document, 1.0).empty());
    checkAt(shapeOf<geo::LineSegment>(document, right).end, 100, 50);
    stack.undo(document);
    CHECK(count(document, Fault::Gap) == 2);
}

TEST_CASE("AUDIT brings an end to the object it almost reaches", "[audit]") {
    model::Document document;
    commands::UndoStack stack;
    const auto addPost = [&](double x, double top) { return document.addEntity(geo::LineSegment{{x, top}, {x, 80}}); };
    document.addEntity(geo::Polyline::makeRectangle({0, -10}, {100, 0}));
    const auto shortOne = addPost(20, 0.4);
    addPost(40, 0);    // reaches it
    addPost(60, -0.4); // goes past
    document.addEntity(geo::LineSegment{{10, 0.4}, {15, 0.4}}); // beside it
    REQUIRE(count(document, Fault::Gap) == 1);
    repairAll(document, stack);
    checkAt(shapeOf<geo::LineSegment>(document, shortOne).start, 20, 0);
}

TEST_CASE("AUDIT does not close what is open on purpose", "[audit]") {
    model::Document document;
    SECTION("the ends of a wall of two lines") {
        document.addEntity(geo::LineSegment{{0, 0}, {100, 0}});
        document.addEntity(geo::LineSegment{{0, 0.5}, {100, 0.5}});
    }
    SECTION("lines that cross near their ends") {
        document.addEntity(geo::LineSegment{{0, 0}, {100, 0}});
        document.addEntity(geo::LineSegment{{99.8, -0.2}, {99.8, 50}});
    }
    SECTION("an arc of a dimension of no use to outlines, on a locked layer") {
        auto layer = document.layers()[1];
        layer.locked = true;
        REQUIRE(document.updateLayer(layer));
        document.addEntity(geo::LineSegment{{0, 0}, {99.7, 0}}, layer.id);
        document.addEntity(geo::LineSegment{{100, 0.2}, {100, 50}}, layer.id);
    }
    CHECK(commands::findProblems(document, 1.0).empty());
}

TEST_CASE("AUDIT closes gaps at arcs and in a polyline", "[audit]") {
    model::Document document;
    commands::UndoStack stack;
    const auto arc = document.addEntity(geo::Arc{{0, 0}, 10, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(180)});
    const auto line = document.addEntity(geo::LineSegment{{10, -0.3}, {10, -40}});
    geo::Polyline open;
    open.vertices = {geo::Vec2{200, 0}, geo::Vec2{250, 0}, geo::Vec2{250, 40}, geo::Vec2{200, 40}, geo::Vec2{200, 0.5}};
    const auto outline = document.addEntity(open);
    CHECK(count(document, Fault::Gap) == 2);
    repairAll(document, stack);
    checkAt(shapeOf<geo::LineSegment>(document, line).start, 10, 0);
    CHECK(shapeOf<geo::Arc>(document, arc).radius == Catch::Approx(10));
    const auto closed = shapeOf<geo::Polyline>(document, outline);
    CHECK(geo::areClose(closed.vertices.front().position, closed.vertices.back().position));
}

TEST_CASE("The usual gap is a millimetre", "[audit]") {
    model::Document document;
    auto units = document.units();
    units.insertUnit = 6; // metres
    document.setUnits(units);
    CHECK(commands::usualGap(document) == Catch::Approx(0.001));
}

TEST_CASE("AUDIT of a large drawing takes moments", "[audit]") {
    model::Document document;
    for (int x = 0; x < 100; ++x) {
        for (int y = 0; y < 100; ++y) {
            const geo::Vec2 at{x * 20.0, y * 20.0};
            document.addEntity(geo::LineSegment{at, at + geo::Vec2{15, 0}});
            document.addEntity(geo::LineSegment{at + geo::Vec2{15, 0.5}, at + geo::Vec2{15, 15}});
        }
    }
    const auto start = std::chrono::steady_clock::now();
    CHECK(count(document, Fault::Gap) == 10'000);
    commands::UndoStack stack;
    repairAll(document, stack);
    const auto took = std::chrono::steady_clock::now() - start;
    CHECK(commands::findProblems(document, 1.0).empty());
    CHECK(took < std::chrono::seconds{20}); // a second or so; slow machines run it too
}
