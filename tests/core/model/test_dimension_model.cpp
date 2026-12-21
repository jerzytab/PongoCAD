#include <opencad2d/core/commands/Command.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/core/model/Document.hpp>
#include <opencad2d/core/snap/SnapEngine.hpp>

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <variant>

using namespace opencad2d::core;
using namespace opencad2d::core::geometry;
using namespace opencad2d::core::model;

namespace {

Dimension sample() {
    Dimension d;
    d.first = {0, 0};
    d.second = {40, 0};
    d.linePoint = {0, 20};
    return d;
}

const Dimension& at(const EntityGeometry& g) {
    REQUIRE(std::holds_alternative<Dimension>(g));
    return std::get<Dimension>(g);
}

} // namespace

TEST_CASE("Dimensions are transformed with what they measure", "[model][dimension]") {
    auto d = sample();
    d.textShift = 10.0;

    const auto moved = translateGeometry(d, {5, 5});
    CHECK(areClose(at(moved).parts().textAnchor, {35, 25}));

    const auto turned = rotateGeometry(d, {0, 0}, Angle::fromDegrees(90.0));
    CHECK(isClose(at(turned).value(), 40.0));
    CHECK(areClose(at(turned).parts().textAnchor, {-20, 30}));

    const auto scaled = scaleGeometry(d, {0, 0}, 2.0);
    CHECK(at(scaled).displayedText() == "80");
    CHECK(isClose(at(scaled).parts().text.height, 2.5));
    CHECK(areClose(at(scaled).parts().textAnchor, {60, 40}));

    // Mirrored across the Y axis: the text goes with the second point.
    const auto mirrored = mirrorGeometry(d, {0, 0}, {0, 1});
    CHECK(areClose(at(mirrored).parts().textAnchor, {-30, 20}));
    CHECK(isClose(at(mirrored).parts().text.rotation.radians(), 0.0));

    CHECK_FALSE(offsetGeometry(d, 1.0, {0, 50}));
}

TEST_CASE("Mirrored angle keeps its value and side", "[model][dimension]") {
    Dimension d;
    d.kind = DimensionKind::Angular;
    d.first = {30, 0};
    d.second = {0, 30};
    d.linePoint = {20, 5};
    d.textShift = 5.0;
    const auto anchor = d.parts().textAnchor;
    const auto mirrored = mirrorGeometry(d, {0, 0}, {0, 1});
    CHECK(isClose(at(mirrored).value(), 90.0));
    CHECK(areClose(at(mirrored).parts().textAnchor, {-anchor.x, anchor.y}));
}

TEST_CASE("Exploded dimension leaves its pieces", "[model][dimension]") {
    const auto parts = explodeGeometry(sample());
    REQUIRE(parts.size() == 6); // 3 lines, 2 arrows, text
    CHECK(std::get<Text>(parts.back()).content == "40");
}

TEST_CASE("Dimension is selected by crossing and window", "[model][dimension]") {
    const EntityGeometry d = sample();
    CHECK(doesGeometryCrossOrInsideBox(d, {{10, 15}, {12, 25}}));
    CHECK_FALSE(doesGeometryCrossOrInsideBox(d, {{10, 5}, {30, 15}}));
    CHECK(isGeometryInsideWindow(d, {{-1, -1}, {41, 30}}));
}

TEST_CASE("Style change restyles its dimensions and can be undone", "[model][dimension]") {
    Document doc;
    commands::UndoStack undo;
    const auto id = doc.addEntity(sample());
    auto foreign = sample();
    foreign.style.name = "Budowlany";
    foreign.style.textHeight = 3.5;
    const auto other = doc.addEntity(foreign);
    REQUIRE(doc.findDimensionStyle("BUDOWLANY") != nullptr); // came with the dimension

    auto styles = doc.dimensionStyles();
    styles.styles[0].scale = 10.0;
    styles.current = 1;
    undo.executeAndPush(std::make_unique<commands::SetDimensionStylesCommand>(styles), doc);
    CHECK(isClose(at(doc.findEntity(id)->geometry).style.scale, 10.0));
    CHECK(isClose(at(doc.findEntity(other)->geometry).style.scale, 1.0));
    CHECK(doc.currentDimensionStyle().name == "Budowlany");
    // The bigger text is found where it now is.
    CHECK(doc.queryEntities({{0, 35}, {40, 40}}).size() == 1);

    undo.undo(doc);
    CHECK(isClose(at(doc.findEntity(id)->geometry).style.scale, 1.0));
    CHECK(doc.currentDimensionStyle().name == "ISO-25");
}

TEST_CASE("OSNAP finds the measured points and arrow tips", "[snap][dimension]") {
    Document doc;
    doc.addEntity(sample());
    snap::SnapEngine engine;
    snap::SnapSettings settings;
    settings.osnapEnabled = settings.node = settings.endpoint = settings.nearest = true;
    engine.setSettings(settings);
    const auto node = engine.findBestSnap(doc, {0.2, 0.1}, 1.0, std::nullopt, 0.0);
    CHECK(node.type == snap::SnapType::Node);
    CHECK(areClose(node.point, {0, 0}));
    const auto tip = engine.findBestSnap(doc, {39.8, 20.1}, 1.0, std::nullopt, 0.0);
    CHECK(tip.type == snap::SnapType::Endpoint);
    CHECK(areClose(tip.point, {40, 20}));
}
