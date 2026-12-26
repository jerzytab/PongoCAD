// The part of a block that an insert shows.

#include <pongocad/core/geometry/Outline.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/snap/SnapEngine.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <vector>

using namespace pongocad::core;
using namespace pongocad::core::model;
namespace geo = pongocad::core::geometry;
using geo::Vec2;
using Outline = std::vector<Vec2>;

namespace {

Entity made(EntityGeometry geometry) {
    Entity out;
    out.geometry = std::move(geometry);
    out.layerId = LayerId{1};
    return out;
}

/// Lines across from 0 to 100 at every whole 10 of height.
BlockPtr ladder(Vec2 base = {}, int rungs = 11) {
    std::vector<Entity> lines;
    for (int i = 0; i < rungs; ++i) {
        lines.push_back(made(geo::LineSegment{{0.0, 10.0 * i}, {100.0, 10.0 * i}}));
    }
    return makeBlock("Drabina", base, std::move(lines));
}

Insert clipped(BlockPtr block, Outline outline) {
    Insert out{std::move(block), {}, 1.0, 1.0, {}};
    out.clip.outline = std::move(outline);
    return out;
}

const Outline kSquare{{20.0, 15.0}, {60.0, 15.0}, {60.0, 45.0}, {20.0, 45.0}};

} // namespace

TEST_CASE("Outlines know their inside", "[geometry][clip]") {
    const Outline notched{{0, 0}, {10, 0}, {10, 10}, {5, 2}, {0, 10}};
    CHECK(geo::isSimpleOutline(notched));
    CHECK(geo::isInsideOutline(notched, {1, 5}));
    CHECK_FALSE(geo::isInsideOutline(notched, {5, 5}));
    CHECK(geo::isInsideOutline(notched, {5, 0})); // on a side
    CHECK_FALSE(geo::isInsideOutline(notched, {-1, 0}));

    CHECK_FALSE(geo::isSimpleOutline(Outline{{0, 0}, {10, 0}}));
    CHECK_FALSE(geo::isSimpleOutline(Outline{{0, 0}, {5, 0}, {10, 0}}));
    CHECK_FALSE(geo::isSimpleOutline(Outline{{0, 0}, {10, 10}, {10, 0}, {0, 10}}));  // a bow
    CHECK_FALSE(geo::isSimpleOutline(Outline{{0, 0}, {10, 0}, {4, 0}, {5, 8}}));     // runs back
    CHECK(geo::isSimpleOutline(Outline{{6e6, 5e6}, {6e6 + 100, 5e6}, {6e6 + 100, 5e6 + 50}, {6e6, 5e6 + 50}}));

    CHECK(geo::outlineTouchesBox(notched, {{1, 1}, {2, 2}}));       // box inside
    CHECK(geo::outlineTouchesBox(notched, {{-5, -5}, {20, 20}}));   // box around
    CHECK(geo::outlineTouchesBox(notched, {{-5, 4}, {20, 4.5}}));   // across
    CHECK_FALSE(geo::outlineTouchesBox(notched, {{4, 6}, {6, 9}})); // in the notch
    CHECK_FALSE(geo::outlineTouchesBox(notched, {{20, 0}, {30, 5}}));
}

TEST_CASE("Clipped insert shows only what is inside", "[model][clip]") {
    auto insert = clipped(ladder(), kSquare);
    const auto entity = made(insert);
    CHECK(partsOf(entity).size() == 3); // at 20, 30 and 40
    const auto box = insert.boundingBox();
    CHECK(geo::areClose(box.min, {20.0, 20.0}, 5.1));
    CHECK(geo::areClose(box.max, {60.0, 45.0}));

    CHECK(geo::isClose(insert.distanceToPoint({40.0, 31.0}), 1.0));
    CHECK(insert.distanceToPoint({80.0, 30.0}) > 19.0); // that end of the line is hidden
    CHECK(insert.distanceToPoint({40.0, 0.0}) > 14.0);

    const geo::BoundingBox hidden{{70.0, 25.0}, {80.0, 35.0}};
    CHECK_FALSE(doesGeometryCrossOrInsideBox(insert, hidden));
    CHECK(doesGeometryCrossOrInsideBox(insert, {{50.0, 25.0}, {80.0, 35.0}}));

    insert.clip.on = false;
    CHECK(partsOf(made(insert)).size() == 11);
    CHECK(geo::isClose(insert.distanceToPoint({80.0, 31.0}), 1.0));
}

TEST_CASE("Clip follows its insert", "[model][clip]") {
    const auto insert = clipped(ladder({50.0, 0.0}), kSquare);
    const auto inside = Vec2{40.0, 30.0}; // of the block
    CHECK(geo::areClose(insert.toDrawing(inside), {-10.0, 30.0}));
    auto moved = translateGeometry(insert, {1000.0, 0.0});
    moved = rotateGeometry(moved, {}, geo::Angle::fromDegrees(35.0));
    moved = mirrorGeometry(moved, {0.0, 0.0}, {1.0, 0.0});
    moved = scaleGeometry(moved, {3.0, 3.0}, 2.5);
    const auto& there = std::get<Insert>(moved);
    CHECK(std::ranges::equal(there.clip.outline, insert.clip.outline, [](const Vec2& a, const Vec2& b) { return geo::areClose(a, b); }));
    CHECK(geo::areClose(there.toBlock(there.toDrawing(inside)), inside, 1e-7));
    CHECK(partsOf(made(there)).size() == 3);
    CHECK(there.distanceToPoint(there.toDrawing(inside)) < 1e-7);
    CHECK(there.distanceToPoint(there.toDrawing({80.0, 30.0})) > 40.0);
}

TEST_CASE("Clips within clips both count", "[model][clip]") {
    const auto inner = clipped(ladder(), kSquare);
    const auto around = makeBlock("Rama", {}, {made(inner), made(geo::LineSegment{{0.0, 5.0}, {100.0, 5.0}})});
    const Insert whole{around, {}, 1.0, 1.0, {}};
    const geo::BoundingBox all{{-1000.0, -1000.0}, {1000.0, 1000.0}};
    const auto open = clippedPartsNear(made(whole), all);
    REQUIRE(open.entities.size() == 4);
    REQUIRE(open.clips.size() == 1);
    CHECK_FALSE(open.shows(open.clipOf[0], {80.0, 20.0}));
    CHECK(open.shows(open.clipOf[3], {80.0, 5.0}));

    const auto both = clippedPartsNear(made(clipped(around, {{50.0, 0.0}, {90.0, 0.0}, {90.0, 32.0}, {50.0, 32.0}})), all);
    REQUIRE(both.entities.size() == 3); // the one at 40 is out
    CHECK(both.shows(both.clipOf[0], {55.0, 20.0}));
    CHECK_FALSE(both.shows(both.clipOf[0], {40.0, 20.0})); // the outer hides it
    CHECK_FALSE(both.shows(both.clipOf[0], {80.0, 20.0})); // the inner hides it
}

TEST_CASE("Large clipped blocks are looked through as small ones", "[model][clip]") {
    const auto block = ladder({}, 2000);
    REQUIRE(block->index);
    const auto insert = clipped(block, {{20.0, 15005.0}, {60.0, 15005.0}, {60.0, 15035.0}, {20.0, 15035.0}});
    CHECK(partsOf(made(insert)).size() == 3);
    CHECK(geo::isClose(insert.distanceToPoint({40.0, 15011.0}), 1.0));
    CHECK(geo::areClose(insert.closestPoint({40.0, 15011.0}), {40.0, 15010.0}));
}

TEST_CASE("Snapping leaves hidden points alone", "[snap][clip]") {
    Document document;
    document.addEntity(clipped(ladder(), kSquare));
    document.addEntity(geo::LineSegment{{40.0, -10.0}, {40.0, 200.0}});
    document.addEntity(geo::LineSegment{{80.0, -10.0}, {80.0, 200.0}});
    snap::SnapEngine engine;
    engine.setEnabled(true);
    auto settings = engine.settings();
    settings.endpoint = settings.midpoint = settings.intersection = settings.nearest = true;
    engine.setSettings(settings);
    const auto at = [&](Vec2 p) { return engine.findBestSnap(document, p, 2.0, std::nullopt, 0.0); };
    CHECK(at({40.5, 30.5}).type == snap::SnapType::Intersection);
    CHECK(at({80.5, 30.5}).type == snap::SnapType::Nearest); // only the plain line
    CHECK_FALSE(at({100.0, 30.0}).isValid());                // a hidden end
    CHECK(at({30.0, 30.5}).type == snap::SnapType::Nearest);
    CHECK_FALSE(at({70.0, 30.5}).isValid());
}
