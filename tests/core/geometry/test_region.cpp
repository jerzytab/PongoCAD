#include <pongocad/core/geometry/Region.hpp>

#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <random>
#include <vector>

using namespace pongocad::core::geometry;

namespace {

using Loops = std::vector<Polyline>;

Polyline rectangle(double x0, double y0, double x1, double y1) {
    return Polyline::makeRectangle({x0, y0}, {x1, y1});
}

Polyline circle(const Vec2& c, double r) {
    Polyline out;
    out.closed = true;
    out.vertices = {{c + Vec2{r, 0.0}, 1.0}, {c - Vec2{r, 0.0}, 1.0}};
    return out;
}

Region united(const Loops& a, const Loops& b) { return combined(a, b, RegionOperation::Union); }
Region without(const Loops& a, const Loops& b) { return combined(a, b, RegionOperation::Subtract); }
Region common(const Loops& a, const Loops& b) { return combined(a, b, RegionOperation::Intersect); }

} // namespace

TEST_CASE("Region measures", "[geometry][region]") {
    const auto disc = regionWithin(circle({5, 7}, 2));
    CHECK(isClose(disc.area(), 4.0 * kPi));
    CHECK(isClose(disc.perimeter(), 4.0 * kPi));
    CHECK(areClose(disc.centroid(), Vec2{5, 7}, 1e-9));

    // Half a disc: 4r / 3pi from the diameter.
    Polyline half;
    half.closed = true;
    half.vertices = {{{-3, 0}, 0.0}, {{3, 0}, 1.0}};
    CHECK(areClose(regionWithin(half).centroid(), Vec2{0, 4.0 / kPi}, 1e-9));

    // A plate with a hole off its centre.
    const auto plate = without({rectangle(0, 0, 10, 10)}, {circle({7, 5}, 2)});
    REQUIRE(plate.loops.size() == 2);
    const double area = 100.0 - 4.0 * kPi;
    CHECK(isClose(plate.area(), area));
    CHECK(isClose(plate.perimeter(), 40.0 + 4.0 * kPi));
    CHECK(areClose(plate.centroid(), Vec2{(500.0 - 28.0 * kPi) / area, 5.0}, 1e-9));
    CHECK(plate.contains({1, 1}));
    CHECK_FALSE(plate.contains({7, 5}));
    CHECK(isClose(plate.distanceToPoint({7, 5}), 2.0));
    const auto moved = plate.withGripMoved(0, plate.centroid() + Vec2{100, 50});
    CHECK(areClose(moved.loops[0].vertices[0].position, plate.loops[0].vertices[0].position + Vec2{100, 50}, 1e-9));
}

TEST_CASE("Joining, taking away and the common part of regions", "[geometry][region]") {
    const Loops a{rectangle(0, 0, 10, 10)};
    const Loops b{rectangle(5, 5, 15, 15)};
    CHECK(isClose(united(a, b).area(), 175.0));
    CHECK(united(a, b).loops.size() == 1);
    CHECK(united(a, b).loops[0].vertices.size() == 8);
    CHECK(isClose(without(a, b).area(), 75.0));
    CHECK(isClose(common(a, b).area(), 25.0));

    SECTION("apart") {
        const Loops far{rectangle(20, 0, 30, 10)};
        CHECK(united(a, far).loops.size() == 2);
        CHECK(isClose(without(a, far).area(), 100.0));
        CHECK(common(a, far).loops.empty());
    }
    SECTION("one within the other") {
        const Loops small{rectangle(2, 2, 4, 4)};
        CHECK(united(a, small).loops.size() == 1);
        CHECK(isClose(united(a, small).area(), 100.0));
        CHECK(without(a, small).loops.size() == 2);
        CHECK(without(small, a).loops.empty());
        CHECK(isClose(common(a, small).area(), 4.0));
    }
    SECTION("side by side, sharing part of an edge") {
        const Loops next{rectangle(10, 2, 20, 8)};
        const auto both = united(a, next);
        CHECK(both.loops.size() == 1);
        CHECK(isClose(both.area(), 160.0));
        CHECK(common(a, next).loops.empty());
        CHECK(isClose(without(a, next).area(), 100.0));
        const auto flush = united(a, {rectangle(10, 0, 20, 10)});
        REQUIRE(flush.loops.size() == 1);
        CHECK(flush.loops[0].vertices.size() == 4);
    }
    SECTION("the same twice") {
        CHECK(isClose(united(a, a).area(), 100.0));
        CHECK(united(a, a).loops[0].vertices.size() == 4);
        CHECK(isClose(common(a, a).area(), 100.0));
        CHECK(without(a, a).loops.empty());
    }
    SECTION("touching at a corner") {
        const auto both = united(a, {rectangle(10, 10, 20, 20)});
        CHECK(isClose(both.area(), 200.0));
        CHECK(both.contains({5, 5}));
        CHECK(both.contains({15, 15}));
        CHECK_FALSE(both.contains({5, 15}));
    }
    SECTION("a hole and an island in it") {
        const auto ring = without(a, {rectangle(2, 2, 8, 8)});
        const auto target = united(ring.loops, {rectangle(4, 4, 6, 6)});
        CHECK(target.loops.size() == 3);
        CHECK(isClose(target.area(), 64.0 + 4.0));
        CHECK(isClose(common(target.loops, {rectangle(0, 0, 5, 10)}).area(), 34.0));
        CHECK(isClose(without(a, target.loops).area(), 32.0));
    }
    SECTION("arcs") {
        const Loops c{circle({0, 0}, 5)};
        const Loops d{circle({5, 0}, 5)};
        const double lens = 25.0 * (2.0 * kPi / 3.0 - std::sqrt(3.0) / 2.0);
        CHECK(isClose(common(c, d).area(), lens));
        CHECK(isClose(united(c, d).area(), 50.0 * kPi - lens));
        CHECK(isClose(without(c, d).area(), 25.0 * kPi - lens));
        // Cut in two and put together again it is a circle of two arcs.
        const Loops right{rectangle(1, -9, 9, 9)};
        const auto whole = united(without(c, right).loops, common(c, right).loops);
        REQUIRE(whole.loops.size() == 1);
        CHECK(whole.loops[0].vertices.size() <= 3);
        CHECK(isClose(whole.area(), 25.0 * kPi));
        // Tangent from the inside.
        CHECK(isClose(without(c, {circle({3, 0}, 2)}).area(), 21.0 * kPi));
    }
}

TEST_CASE("A curve crossing itself makes a region by the even-odd rule", "[geometry][region]") {
    Polyline bow;
    bow.closed = true;
    bow.vertices = {{{0, 0}, 0.0}, {{10, 10}, 0.0}, {{10, 0}, 0.0}, {{0, 10}, 0.0}};
    const auto region = regionWithin(bow);
    CHECK(isClose(region.area(), 50.0));
    CHECK(region.contains({1, 5}));
    CHECK_FALSE(region.contains({5, 1}));
    Polyline flat;
    flat.closed = true;
    flat.vertices = {{{0, 0}, 0.0}, {{10, 0}, 0.0}};
    CHECK(regionWithin(flat).loops.empty());
    CHECK(regionWithin({}).loops.empty());
}

TEST_CASE("Regions agree with the rule for single points", "[geometry][region]") {
    std::mt19937 random{7};
    std::uniform_real_distribution<double> place{0.0, 100.0};
    std::uniform_int_distribution<int> grid{0, 9};
    for (int round = 0; round < 60; ++round) {
        const auto shape = [&](Region& into) {
            for (int i = 0; i < 6; ++i) {
                // On a grid, so that edges often fall on one another.
                const Vec2 at{grid(random) * 10.0, grid(random) * 10.0};
                const auto loop = i % 2 == 0 ? Polyline::makeRectangle(at, at + Vec2{20.0, 10.0 + 10.0 * (i % 3)})
                                             : circle(at, 10.0 + 5.0 * (i % 3));
                into = combined(into.loops, std::span{&loop, 1}, i % 4 == 3 ? RegionOperation::Subtract : RegionOperation::Union);
            }
        };
        Region a;
        Region b;
        shape(a);
        shape(b);
        const auto sum = united(a.loops, b.loops);
        const auto difference = without(a.loops, b.loops);
        const auto product = common(a.loops, b.loops);
        INFO("round " << round);
        CHECK(isClose(sum.area() + product.area(), a.area() + b.area(), 1e-5));
        CHECK(isClose(difference.area() + product.area(), a.area(), 1e-5));
        for (int i = 0; i < 50; ++i) {
            const Vec2 p{place(random), place(random)};
            const bool inA = a.contains(p);
            const bool inB = b.contains(p);
            CHECK(sum.contains(p) == (inA || inB));
            CHECK(difference.contains(p) == (inA && !inB));
            CHECK(product.contains(p) == (inA && inB));
        }
    }
}

TEST_CASE("Offsetting a region", "[geometry][region]") {
    const Loops square{rectangle(0, 0, 10, 10)};
    const auto one = united(square, {});
    CHECK(isClose(one.offset(2).area(), 14.0 * 14.0)); // corners stay sharp
    CHECK(one.offset(2).loops[0].vertices.size() == 4);
    CHECK(isClose(one.offset(-2).area(), 36.0));
    CHECK(one.offset(-5).loops.empty());
    CHECK(isClose(one.offset(0).area(), 100.0));

    const auto disc = regionWithin(circle({3, 4}, 5));
    CHECK(isClose(disc.offset(2).area(), 49.0 * kPi));
    CHECK(isClose(disc.offset(-2).area(), 9.0 * kPi));
    CHECK(disc.offset(-6).loops.empty());

    SECTION("a slot keeps its shape") {
        Polyline slot;
        slot.closed = true;
        slot.vertices = {{{0, 0}, 0.0}, {{40, 0}, 1.0}, {{40, 20}, 0.0}, {{0, 20}, 1.0}};
        const auto grown = regionWithin(slot).offset(5);
        CHECK(isClose(grown.area(), 40.0 * 30.0 + 225.0 * kPi));
        CHECK(grown.loops.size() == 1);
        CHECK(isClose(regionWithin(slot).offset(-5).area(), 400.0 + 25.0 * kPi));
    }
    SECTION("the hole fills, a neck breaks, neighbours join") {
        const auto ring = without({rectangle(0, 0, 20, 20)}, {rectangle(8, 8, 12, 12)});
        CHECK(ring.offset(1).loops.size() == 2);
        CHECK(ring.offset(2).loops.size() == 1);
        const auto dumbbell = united(united({rectangle(0, 0, 10, 10)}, {rectangle(20, 0, 30, 10)}).loops, {rectangle(5, 4, 25, 6)});
        CHECK(dumbbell.loops.size() == 1);
        CHECK(dumbbell.offset(-1.5).loops.size() == 2);
        CHECK(united(square, {rectangle(13, 0, 20, 10)}).offset(2).loops.size() == 1);
    }
    SECTION("turned over") {
        auto mirrored = without(square, {rectangle(4, 4, 6, 6)}).withPointsMoved([](const Vec2& p) { return Vec2{-p.x, p.y}; });
        CHECK(isClose(mirrored.offset(1).area(), 144.0)); // the hole fills up
        CHECK(isClose(mirrored.offset(-1).area(), 64.0 - 16.0));
    }
}

TEST_CASE("Offset regions agree with distances", "[geometry][region]") {
    std::mt19937 random{11};
    std::uniform_real_distribution<double> place{0.0, 100.0};
    for (int round = 0; round < 40; ++round) {
        const bool onlyDiscs = round % 2 == 0;
        Region shape;
        for (int i = 0; i < 6; ++i) {
            const Vec2 at{20.0 + 0.6 * place(random), 20.0 + 0.6 * place(random)};
            const auto loop = onlyDiscs || i % 2 == 0 ? circle(at, 5.0 + 0.1 * place(random))
                                                      : Polyline::makeRectangle(at, at + Vec2{15.0, 9.0});
            shape = combined(shape.loops, std::span{&loop, 1}, i % 3 == 2 ? RegionOperation::Subtract : RegionOperation::Union);
        }
        const double distance = 0.5 + 0.06 * place(random);
        const auto grown = shape.offset(distance);
        const auto shrunk = shape.offset(-distance);
        INFO("round " << round);
        for (int i = 0; i < 100; ++i) {
            const Vec2 p{place(random), place(random)};
            const double away = shape.distanceToPoint(p);
            if (std::abs(away - distance) < 1e-3) {
                continue;
            }
            const bool in = shape.contains(p);
            const bool near = away < distance;
            // Sharp corners reach further, though not more than ten times.
            const bool certain = near || onlyDiscs || away > 10.1 * distance;
            if (certain) {
                CHECK(grown.contains(p) == (in || near));
                CHECK(shrunk.contains(p) == (in && !near));
            }
        }
    }
}

TEST_CASE("Outlines very far away are read without overflow", "[geometry][region]") {
    const auto far = regionWithin(rectangle(1e80, 1e80, 3e80, 2e80));
    CHECK(std::isfinite(far.area()));
}
