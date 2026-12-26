#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/core/geometry/RegionFinder.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using namespace pongocad::core::geometry;

namespace {

Polyline circle(Vec2 c, double r) {
    Polyline p;
    p.closed = true;
    p.vertices = {{c + Vec2{r, 0}, 1.0}, {c - Vec2{r, 0}, 1.0}};
    return p;
}

Polyline line(Vec2 a, Vec2 b) {
    Polyline p;
    p.vertices = {a, b};
    return p;
}

double areaOf(const std::optional<std::vector<Polyline>>& loops) {
    REQUIRE(loops);
    Hatch h;
    h.loops = *loops;
    return h.area();
}

Hatch hatched(std::vector<Polyline> loops, const char* pattern) {
    Hatch h;
    h.loops = std::move(loops);
    REQUIRE(findHatchPattern(pattern) != nullptr);
    h.pattern = *findHatchPattern(pattern);
    return h;
}

double totalLength(const std::vector<LineSegment>& lines) {
    double sum = 0.0;
    for (const auto& l : lines) {
        sum += l.length();
    }
    return sum;
}

} // namespace

TEST_CASE("Hatch area and inside follow the even-odd rule", "[geometry][hatch]") {
    Hatch h;
    h.loops = {Polyline::makeRectangle({0, 0}, {40, 20}), circle({10, 10}, 5)};
    CHECK(isClose(h.area(), 800.0 - 25.0 * kPi));
    CHECK(h.contains({30, 10}));
    CHECK_FALSE(h.contains({10, 10}));
    CHECK_FALSE(h.contains({50, 10}));
    // Level with vertices and with the ends of the circle's diameter.
    CHECK(h.contains({1, 10}));
    CHECK_FALSE(h.contains({-5, 0}));
    CHECK_FALSE(h.contains({-5, 20}));
    CHECK_FALSE(h.contains({-5, 15}));
    CHECK(h.distanceToPoint({30, 10}) == 0.0);
    CHECK(isClose(h.distanceToPoint({10, 12}), 3.0));
}

TEST_CASE("Pattern lines are cut to the loops", "[geometry][hatch]") {
    auto h = hatched({Polyline::makeRectangle({0, 0}, {10, 10}), Polyline::makeRectangle({4, 4}, {6, 6})}, "LINE");
    h.scale = 1.0 / 3.175; // a line every unit
    h.origin = {0, 0.5};
    const auto lines = h.patternLines(1000);
    REQUIRE(lines);
    CHECK(lines->size() == 12); // ten lines, two of them split by the hole
    CHECK(isClose(totalLength(*lines), 96.0));
    CHECK_FALSE(h.patternLines(5));

    const auto near = h.patternLines(1000, BoundingBox{{0, 0}, {2, 2}});
    REQUIRE(near);
    CHECK(near->size() == 2);
    CHECK(isClose(totalLength(*near), 4.0));

    // Picked on a line, not between them.
    CHECK(isClose(h.distanceToPoint({2, 2.5}), 0.0));
    CHECK(isClose(h.distanceToPoint({2, 2.7}), 0.2));
}

TEST_CASE("Pattern lines fill the area evenly whatever the angle", "[geometry][hatch]") {
    // Line length times spacing approximates the area, for every rotation.
    auto h = hatched({circle({100, 50}, 40), Polyline::makeRectangle({90, 40}, {110, 60})}, "ANSI31");
    h.scale = 0.1;
    for (int degrees = 0; degrees < 180; degrees += 15) {
        h.rotation = Angle::fromDegrees(degrees);
        const auto lines = h.patternLines(100000);
        REQUIRE(lines);
        CHECK(isClose(totalLength(*lines) * 0.3175, h.area(), h.area() * 0.002));
        for (const auto& l : *lines) {
            REQUIRE(h.contains(l.midpoint()));
        }
    }
}

TEST_CASE("Dashes and dots keep their phase", "[geometry][hatch]") {
    Hatch h;
    h.loops = {Polyline::makeRectangle({0, 0}, {10, 2})};
    h.pattern = {"T", "", {HatchLine{Angle{}, {0, 1}, {0, 10}, {2.0, -1.0, 0.0, -1.0}}}};
    const auto lines = h.patternLines(100);
    REQUIRE(lines);
    // 0-2, dot 3, 4-6, dot 7, 8-10
    REQUIRE(lines->size() == 5);
    CHECK(isClose(totalLength(*lines), 6.0));
    CHECK(areClose((*lines)[1].start, {3, 1}));
    CHECK(areClose((*lines)[2].start, {4, 1}));

    CHECK(hatched({Polyline::makeRectangle({0, 0}, {1, 1})}, "solid").patternLines(1)->empty());
    for (const auto& pattern : hatchPatterns()) {
        INFO(pattern.name);
        const auto drawn = hatched({Polyline::makeRectangle({0, 0}, {50, 50})}, pattern.name.c_str()).patternLines(20000);
        REQUIRE(drawn);
        CHECK(drawn->empty() == pattern.isSolid());
    }
}

TEST_CASE("Rare dashes on dense lines leave a hatch empty", "[geometry][hatch]") {
    auto h = hatched({Polyline::makeRectangle({0, 0}, {10, 10})}, "ANSI31");
    CHECK(isClose(h.visibleSpacing(), h.lineSpacing()));
    h.pattern = {"T", "", {HatchLine{Angle{}, {}, {50, 0.5}, {2.0, -98.0}}}};
    h.scale = 2.0;
    CHECK(isClose(h.lineSpacing(), 1.0));
    CHECK(isClose(h.visibleSpacing(), 50.0));
    h.pattern.lines[0].dashes = {0.0, -1.0}; // dots
    CHECK(isClose(h.visibleSpacing(), 2.0));
}

TEST_CASE("Hatch grips move the whole or one corner", "[geometry][hatch]") {
    const auto h = hatched({Polyline::makeRectangle({0, 0}, {10, 10})}, "ANSI31");
    REQUIRE(h.gripPoints().size() == 5);
    const auto moved = h.withGripMoved(0, {15, 5});
    CHECK(areClose(moved.origin, {10, 0}));
    CHECK(areClose(moved.loops[0].vertices[0].position, {10, 0}));
    CHECK(areClose(h.withGripMoved(1, {-5, 0}).loops[0].vertices[0].position, {-5, 0}));
    // Smooth joints of arcs are no corners.
    CHECK(hatched({circle({0, 0}, 5)}, "ANSI31").gripPoints().size() == 1);
}

TEST_CASE("Region between separate crossing lines", "[geometry][region]") {
    // A "#": only the middle is closed; the loose ends are ignored.
    const std::vector curves{
        line({0, -5}, {0, 15}), line({10, -5}, {10, 15}), line({-5, 0}, {15, 0}), line({-5, 10}, {15, 10}),
    };
    const RegionFinder finder{curves};
    const auto region = finder.regionAt({5, 5});
    CHECK(isClose(areaOf(region), 100.0));
    CHECK(region->front().vertices.size() == 4);
    CHECK_FALSE(finder.regionAt({-2, -2}));
    CHECK_FALSE(finder.regionAt({12, 5}));
}

TEST_CASE("Region with islands takes only the space around them", "[geometry][region]") {
    const std::vector curves{
        Polyline::makeRectangle({0, 0}, {100, 50}), circle({30, 25}, 10), circle({30, 25}, 4),
        Polyline::makeRectangle({60, 10}, {90, 40}), line({62, 5}, {80, 45}), // crosses the inner rectangle
    };
    const RegionFinder finder{curves};
    const auto outer = finder.regionAt({5, 5});
    REQUIRE(outer);
    CHECK(outer->size() == 3);
    CHECK(isClose(areaOf(outer), 5000.0 - 100.0 * kPi - 900.0));
    CHECK(isClose(areaOf(finder.regionAt({37, 25})), 84.0 * kPi));
    CHECK(isClose(areaOf(finder.regionAt({30, 25})), 16.0 * kPi));
    CHECK(isClose(areaOf(finder.regionAt({62, 38})) + areaOf(finder.regionAt({88, 12})), 900.0));
}

TEST_CASE("Region bounded by arcs, tangents and shared sides", "[geometry][region]") {
    SECTION("overlapping circles") {
        const RegionFinder finder{std::vector{circle({0, 0}, 10), circle({10, 0}, 10)}};
        const double lens = 100.0 * (2.0 * kPi / 3.0 - std::sqrt(3.0) / 2.0);
        CHECK(isClose(areaOf(finder.regionAt({5, 0})), lens, 1e-6));
        CHECK(isClose(areaOf(finder.regionAt({-5, 0})), 100.0 * kPi - lens, 1e-6));
        REQUIRE(finder.outlines().size() == 1);
        CHECK(isClose(std::abs(signedArea(finder.outlines()[0])), 200.0 * kPi - lens, 1e-6));
    }
    SECTION("circle touching the sides of a square") {
        const RegionFinder finder{std::vector{Polyline::makeRectangle({-10, -10}, {10, 10}), circle({0, 0}, 10)}};
        CHECK(isClose(areaOf(finder.regionAt({9, 9})), 100.0 - 25.0 * kPi, 1e-6));
        CHECK(isClose(areaOf(finder.regionAt({0, 0})), 100.0 * kPi, 1e-6));
    }
    SECTION("rectangles with a common side, drawn twice") {
        const RegionFinder finder{std::vector{
            Polyline::makeRectangle({0, 0}, {10, 10}), Polyline::makeRectangle({10, 2}, {20, 8}),
            Polyline::makeRectangle({0, 0}, {10, 10})
        }};
        CHECK(isClose(areaOf(finder.regionAt({5, 5})), 100.0));
        CHECK(isClose(areaOf(finder.regionAt({15, 5})), 60.0));
    }
    SECTION("islands joined to the outline by a line") {
        const RegionFinder finder{std::vector{
            Polyline::makeRectangle({0, 0}, {20, 20}), circle({10, 10}, 3), line({0, 10}, {7, 10})
        }};
        CHECK(isClose(areaOf(finder.regionAt({2, 2})), 400.0 - 9.0 * kPi));
    }
    SECTION("far from the origin") {
        const Vec2 far{6'500'000.0, 5'500'000.0};
        const RegionFinder finder{std::vector{
            line(far, far + Vec2{100, 0}), line(far + Vec2{100, 0}, far + Vec2{50, 80}), line(far + Vec2{50, 80}, far),
            circle(far + Vec2{50, 30}, 10)
        }};
        CHECK(isClose(areaOf(finder.regionAt(far + Vec2{10, 5})), 4000.0 - 100.0 * kPi, 1e-4));
    }
}

TEST_CASE("Nothing closed gives no region", "[geometry][region]") {
    CHECK_FALSE(RegionFinder{std::vector<Polyline>{}}.regionAt({0, 0}));
    const RegionFinder open{std::vector{line({0, 0}, {10, 0}), line({10, 0}, {10, 10}), line({10, 10}, {0, 0.1})}};
    CHECK_FALSE(open.regionAt({8, 2}));
    CHECK(open.outlines().empty());
}

TEST_CASE("Where the colours of a gradient go", "[geometry][hatch][gradient]") {
    using namespace pongocad::core::geometry;
    Hatch h;
    h.loops = {Polyline::makeRectangle({10, 20}, {50, 40})};
    CHECK_FALSE(h.gradientFill());
    const Rgb a{200, 0, 0};
    const Rgb b{0, 0, 100};
    h.gradient = HatchGradient{GradientShape::Linear, a, b, true};
    auto fill = h.gradientFill();
    REQUIRE(fill);
    CHECK_FALSE(fill->radial);
    CHECK(areClose(fill->from, Vec2{10, 30}));
    CHECK(areClose(fill->to, Vec2{50, 30}));
    REQUIRE(fill->stops.size() == 2);
    CHECK(fill->stops.front().color == a);
    CHECK(fill->stops.back().color == b);

    // Turned by 90 degrees it runs from the bottom to the top.
    h.rotation = Angle::fromDegrees(90);
    fill = h.gradientFill();
    CHECK(areClose(fill->from, Vec2{30, 20}, 1e-9));
    CHECK(areClose(fill->to, Vec2{30, 40}, 1e-9));

    h.rotation = {};
    h.gradient->centered = false;
    fill = h.gradientFill();
    REQUIRE(fill->stops.size() == 3);
    CHECK(isClose(fill->stops[1].at, 0.25));
    CHECK(fill->stops[1].color == Rgb{100, 0, 50});

    h.gradient->shape = GradientShape::Spherical;
    fill = h.gradientFill();
    CHECK(fill->radial);
    CHECK(areClose(fill->from, Vec2{20, 35}));
    CHECK(isClose(fill->from.distanceTo(fill->to), Vec2{30, 15}.length()));
    CHECK(fill->stops.front().color == b);

    // Every shape is laid out, whatever the angle, and covers the area.
    h.rotation = Angle::fromDegrees(33);
    for (int shape = 0; shape < 5; ++shape) {
        h.gradient->shape = static_cast<GradientShape>(shape);
        fill = h.gradientFill();
        REQUIRE(fill);
        CHECK(fill->from.distanceTo(fill->to) > 1.0);
        for (const auto& v : h.loops[0].vertices) {
            if (fill->radial) {
                CHECK(v.position.distanceTo(fill->from) <= fill->from.distanceTo(fill->to) + 1e-9);
            }
        }
    }
    h.loops.clear();
    CHECK_FALSE(h.gradientFill());
}
