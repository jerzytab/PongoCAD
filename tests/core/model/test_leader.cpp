#include <microcad/core/geometry/Leader.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/core/snap/SnapEngine.hpp>

#include <catch2/catch_test_macros.hpp>

#include <variant>

using namespace microcad::core;
using namespace microcad::core::geometry;
using namespace microcad::core::model;

namespace {

/// Arrow at the origin, up to the right; ISO-25 sizes (2.5, gap 0.625).
Leader sample() {
    Leader leader;
    leader.points = {{0, 0}, {10, 10}};
    leader.text = "Stal S235";
    return leader;
}

const Leader& at(const EntityGeometry& g) {
    REQUIRE(std::holds_alternative<Leader>(g));
    return std::get<Leader>(g);
}

} // namespace

TEST_CASE("A leader has an arrow at its first point and a text past the last", "[geometry][leader]") {
    auto leader = sample();
    const auto parts = leader.parts();
    REQUIRE(parts.lines.size() == 2); // the line and the one by the text
    REQUIRE(parts.arrows.size() == 1);
    CHECK(areClose(parts.arrows[0][0], {0, 0}));
    CHECK(areClose(leader.landingEnd(), Vec2{10 + leader.style.arrowSize, 10}));
    CHECK(parts.text.alignH == TextAlignH::Left);
    CHECK(areClose(parts.text.position, Vec2{10 + leader.style.arrowSize + leader.style.textGap, 10}));
    CHECK(leader.boundingBox().contains({0, 0}));
    CHECK(isClose(leader.distanceToPoint({5, 5}), 0.0));

    leader.points.back() = {-10, 10}; // to the left the text ends at the line
    CHECK(leader.parts().text.alignH == TextAlignH::Right);
    CHECK(areClose(leader.landingEnd(), Vec2{-10 - leader.style.arrowSize, 10}));

    leader.style.scale = 2.0;
    CHECK(isClose(leader.parts().text.height, 2.0 * leader.style.textHeight));

    leader.text.clear();
    CHECK(leader.parts().lines.size() == 1);
    leader.style.arrowSize = 0.0;
    CHECK(leader.parts().arrows.empty());
    CHECK(areClose(leader.landingEnd(), leader.points.back()));
}

TEST_CASE("Leaders are transformed by their points and keep their sizes", "[model][leader]") {
    const auto leader = sample();
    CHECK(areClose(at(translateGeometry(leader, {5, 5})).points[1], {15, 15}));

    const auto turned = at(rotateGeometry(leader, {0, 0}, Angle::fromDegrees(90.0)));
    CHECK(areClose(turned.points[1], {-10, 10}));
    CHECK(isClose(turned.parts().text.rotation.degrees(), 90.0));
    CHECK(areClose(turned.landingEnd(), leader.landingEnd().rotated(Angle::fromDegrees(90.0))));

    const auto scaled = at(scaleGeometry(leader, {0, 0}, 3.0));
    CHECK(areClose(scaled.points[1], {30, 30}));
    CHECK(isClose(scaled.parts().text.height, leader.style.textHeight));

    const auto mirrored = at(mirrorGeometry(leader, {0, 0}, {0, 1}));
    CHECK(areClose(mirrored.points[1], {-10, 10}));
    CHECK(isClose(mirrored.rotation.normalizedSymmetric().degrees(), 0.0));
    CHECK(mirrored.parts().text.alignH == TextAlignH::Right);

    CHECK_FALSE(offsetGeometry(leader, 1.0, {0, 50}));
}

TEST_CASE("Leaders are picked, gripped, stretched and exploded", "[model][leader]") {
    const EntityGeometry leader = sample();
    CHECK(doesGeometryCrossOrInsideBox(leader, {{4, 4}, {6, 6}}));
    CHECK(doesGeometryCrossOrInsideBox(leader, {{16, 9}, {17, 11}})); // the text
    CHECK_FALSE(doesGeometryCrossOrInsideBox(leader, {{0, 6}, {3, 9}}));
    CHECK(isGeometryInsideWindow(leader, {{-1, -1}, {60, 20}}));

    const auto pieces = explodeGeometry(leader);
    REQUIRE(pieces.size() == 4); // two lines, the arrow and the text
    CHECK(std::get<Text>(pieces.back()).content == "Stal S235");
    auto bare = sample();
    bare.text.clear();
    CHECK(explodeGeometry(bare).size() == 2);

    const auto pulled = stretchGeometry(leader, {{5, 5}, {60, 20}}, {4, 1});
    REQUIRE(pulled);
    CHECK(areClose(at(*pulled).points[0], {0, 0}));
    CHECK(areClose(at(*pulled).points[1], {14, 11}));
    CHECK(areClose(at(leader).withGripMoved(0, {1, 2}).points[0], {1, 2}));

    Document doc;
    doc.addEntity(leader);
    snap::SnapEngine engine;
    snap::SnapSettings settings;
    settings.osnapEnabled = settings.endpoint = settings.nearest = true;
    engine.setSettings(settings);
    CHECK(engine.findBestSnap(doc, {0.2, 0.1}, 1.0, std::nullopt, 0.0).type == snap::SnapType::Endpoint);
}

TEST_CASE("A leader follows its style, and in a scaled block its picture", "[model][leader]") {
    Document doc;
    auto leader = sample();
    leader.style = doc.currentLeaderStyle();
    const auto id = doc.addEntity(leader);
    auto styles = doc.leaderStyles();
    styles.styles[0].textHeight = 7.0;
    doc.setLeaderStyles(styles);
    CHECK(isClose(at(doc.findEntity(id)->geometry).parts().text.height, 7.0));

    Insert insert;
    insert.block = makeBlock("Opis", {0, 0}, doc.entities());
    insert.scaleX = insert.scaleY = 2.0;
    bool text = false;
    const auto placed = doc.addEntity(insert);
    for (const auto& part : partsOf(*doc.findEntity(placed))) {
        CHECK_FALSE(std::holds_alternative<Leader>(part.geometry));
        if (const auto* t = std::get_if<Text>(&part.geometry)) {
            text = true;
            CHECK(isClose(t->height, 14.0));
        }
    }
    CHECK(text);
}
