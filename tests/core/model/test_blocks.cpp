// Stage 8a: block definitions and inserts in the model.

#include <opencad2d/core/commands/Command.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/core/model/Block.hpp>
#include <opencad2d/core/model/Document.hpp>
#include <opencad2d/core/model/EditGeometry.hpp>
#include <opencad2d/core/model/HatchBoundary.hpp>
#include <opencad2d/core/snap/SnapEngine.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <vector>

using namespace opencad2d::core;
using namespace opencad2d::core::model;
namespace geo = opencad2d::core::geometry;
using geo::Angle;
using geo::Vec2;

namespace {

Entity made(EntityGeometry geometry, LayerId layer = LayerId{1}, ColorRgb color = ColorRgb::fromByLayer()) {
    Entity entity;
    entity.geometry = std::move(geometry);
    entity.layerId = layer;
    entity.color = color;
    return entity;
}

/// A flag: a pole from the base point up and a circle at its top.
BlockPtr flag(double height = 10.0) {
    return makeBlock("Flaga", {1.0, 1.0}, {
        made(geo::LineSegment{{1.0, 1.0}, {1.0, 1.0 + height}}),
        made(geo::Circle{{1.0, 1.0 + height}, 2.0}),
    });
}

bool near(const Vec2& a, const Vec2& b) {
    return a.distanceTo(b) < 1e-9;
}

template <typename T>
T part(const Insert& insert, std::size_t index) {
    const auto parts = partsOf(made(insert));
    REQUIRE(index < parts.size());
    REQUIRE(std::holds_alternative<T>(parts[index].geometry));
    return std::get<T>(parts[index].geometry);
}

} // namespace

TEST_CASE("An insert places the contents by base point, scale and rotation", "[model][block]") {
    const Insert insert{flag(), {100.0, 50.0}, 2.0, 2.0, Angle::fromDegrees(90.0)};
    const auto pole = part<geo::LineSegment>(insert, 0);
    CHECK(near(pole.start, {100.0, 50.0}));
    CHECK(near(pole.end, {80.0, 50.0}));
    const auto top = part<geo::Circle>(insert, 1);
    CHECK(near(top.center, {80.0, 50.0}));
    CHECK(geo::isClose(top.radius, 4.0));

    const auto box = insert.boundingBox();
    CHECK(near(box.min, {76.0, 46.0}));
    CHECK(near(box.max, {100.0, 54.0}));
    CHECK(geo::isClose(insert.distanceToPoint({90.0, 53.0}), 3.0));
    CHECK(near(insert.closestPoint({90.0, 53.0}), {90.0, 50.0}));
}

TEST_CASE("Unequal scales turn circles into ellipses and keep every point", "[model][block]") {
    const auto block = makeBlock("Krzywe", {}, {
        made(geo::Circle{{1.0, 2.0}, 3.0}),
        made(geo::Arc{{0.0, 0.0}, 5.0, Angle::fromDegrees(20.0), Angle::fromDegrees(130.0)}),
        made(geo::Ellipse{{2.0, 1.0}, {4.0, 3.0}, 0.5, Angle::fromDegrees(10.0), Angle::fromDegrees(200.0)}),
        made(geo::Polyline{{{{0.0, 0.0}, 1.0}, {{4.0, 0.0}, 0.0}, {{4.0, 5.0}, -0.3}}, true}),
    });
    for (const double sy : {0.5, -0.5}) {
        const Insert insert{block, {10.0, 20.0}, 3.0, sy, {}};
        const auto at = [&](const Vec2& p) { return Vec2{10.0 + p.x * 3.0, 20.0 + p.y * sy}; };

        const auto circle = part<geo::Ellipse>(insert, 0);
        CHECK(circle.isFull());
        CHECK(near(circle.center, at({1.0, 2.0})));
        CHECK(geo::isClose(circle.majorRadius(), 9.0));
        CHECK(geo::isClose(circle.minorRadius(), 1.5));

        const auto arc = std::get<geo::Arc>(block->entities[1].geometry);
        const auto stretchedArc = part<geo::Ellipse>(insert, 1);
        CHECK(stretchedArc.distanceToPoint(at(arc.startPoint())) < 1e-6);
        CHECK(stretchedArc.distanceToPoint(at(arc.midPoint())) < 1e-6);
        CHECK(stretchedArc.distanceToPoint(at(arc.endPoint())) < 1e-6);
        CHECK(stretchedArc.distanceToPoint(at({0.0, -5.0})) > 0.1); // the part that is not there

        const auto ellipse = std::get<geo::Ellipse>(block->entities[2].geometry);
        const auto stretchedEllipse = part<geo::Ellipse>(insert, 2);
        CHECK(stretchedEllipse.ratio <= 1.0);
        for (const double degrees : {10.0, 90.0, 150.0, 200.0}) {
            CHECK(stretchedEllipse.distanceToPoint(at(ellipse.pointAt(Angle::fromDegrees(degrees)))) < 1e-6);
        }
        CHECK(stretchedEllipse.distanceToPoint(at(ellipse.pointAt(Angle::fromDegrees(280.0)))) > 0.1);

        const auto outline = part<geo::Polyline>(insert, 3);
        CHECK(outline.closed);
        CHECK(outline.distanceToPoint(at({2.0, -2.0})) < 1e-3); // the lowest point of the half circle
        CHECK(outline.distanceToPoint(at({4.0, 2.5})) < 1e-9);
    }
}

TEST_CASE("Unequal scales keep text in place and in proportion", "[model][block]") {
    geo::Text text{{2.0, 3.0}, 2.5, Angle{}, "Opis"};
    const Insert insert{makeBlock("Tekst", {}, {made(text)}), {}, 3.0, 2.0, {}};
    const auto wide = part<geo::Text>(insert, 0);
    CHECK(near(wide.position, {6.0, 6.0}));
    CHECK(geo::isClose(wide.height, 5.0));
    CHECK(geo::isClose(wide.shownWidthFactor(), 1.5));
}

TEST_CASE("Inserts move, turn, grow and mirror like their contents", "[model][block]") {
    const Insert insert{flag(), {10.0, 5.0}, 2.0, -3.0, Angle::fromDegrees(30.0)};
    const auto sameAs = [&](const EntityGeometry& changed, auto change) {
        const auto& result = std::get<Insert>(changed);
        const auto before = part<geo::LineSegment>(insert, 0);
        const auto after = part<geo::LineSegment>(result, 0);
        const auto expected = std::get<geo::LineSegment>(change(EntityGeometry{before}));
        CHECK(near(after.start, expected.start));
        CHECK(near(after.end, expected.end));
    };
    const Vec2 a{3.0, -2.0};
    const Vec2 b{8.0, 11.0};
    const auto turn = Angle::fromDegrees(70.0);
    sameAs(translateGeometry(insert, a), [&](const auto& g) { return translateGeometry(g, a); });
    sameAs(rotateGeometry(insert, a, turn), [&](const auto& g) { return rotateGeometry(g, a, turn); });
    sameAs(scaleGeometry(insert, a, 1.7), [&](const auto& g) { return scaleGeometry(g, a, 1.7); });
    sameAs(mirrorGeometry(insert, a, b), [&](const auto& g) { return mirrorGeometry(g, a, b); });

    REQUIRE(computeGripPoints(insert).size() == 1);
    CHECK(near(std::get<Insert>(applyGripMove(insert, 0, b)).position, b));
    CHECK_FALSE(offsetGeometry(insert, 1.0, a).has_value());
}

TEST_CASE("Contents take the layer and colour of the insert where they ask", "[model][block]") {
    Document doc;
    const auto other = doc.addLayer("Inna", ColorRgb{1, 2, 3});
    const auto mine = doc.addLayer("Wstawienia", ColorRgb{9, 8, 7});
    const auto block = makeBlock("B", {}, {
        made(geo::Point{{0.0, 0.0}}),
        made(geo::Point{{1.0, 0.0}}, other),
        made(geo::Point{{2.0, 0.0}}, other, ColorRgb::fromByBlock()),
        made(geo::Point{{3.0, 0.0}}, LayerId{1}, ColorRgb{50, 60, 70}),
    });
    const auto id = doc.addEntity(Insert{block, {}, 1.0, 1.0, {}}, mine, ColorRgb{200, 0, 0});
    const auto parts = partsOf(*doc.findEntity(id));
    REQUIRE(parts.size() == 4);
    CHECK(parts[0].layerId == mine);
    CHECK(doc.resolveEntityColor(parts[0]) == ColorRgb{9, 8, 7});
    CHECK(parts[1].layerId == other);
    CHECK(doc.resolveEntityColor(parts[1]) == ColorRgb{1, 2, 3});
    CHECK(doc.resolveEntityColor(parts[2]) == ColorRgb{200, 0, 0});
    CHECK(doc.resolveEntityColor(parts[3]) == ColorRgb{50, 60, 70});
    CHECK(parts[3].id == id);

    // A layer used only inside a block must stay.
    CHECK(doc.entityCountOnLayer(other) == 2);
    CHECK_FALSE(doc.removeLayer(other));
}

TEST_CASE("Redefining a block changes every insert, nested ones too, and undo brings it back", "[model][block]") {
    Document doc;
    commands::UndoStack undo;
    REQUIRE(doc.defineBlock(flag()));
    const auto pair = makeBlock("Para", {}, {
        made(Insert{flag(), {0.0, 0.0}, 1.0, 1.0, {}}),
        made(Insert{flag(), {20.0, 0.0}, 1.0, 1.0, {}}),
    });
    CHECK(pair->partCount == 4);
    CHECK(pair->depth == 2);
    const auto id = doc.addEntity(Insert{pair, {}, 1.0, 1.0, {}});
    CHECK(doc.blocks().size() == 2);
    CHECK(doc.findBlock("PARA") != nullptr);
    CHECK(geo::isClose(doc.findEntity(id)->boundingBox().max.y, 12.0));

    undo.executeAndPush(std::make_unique<commands::DefineBlockCommand>(flag(100.0)), doc);
    CHECK(doc.blocks().size() == 2);
    CHECK(geo::isClose(doc.findEntity(id)->boundingBox().max.y, 102.0));
    // The spatial index knows the new size.
    CHECK(doc.queryEntities({Vec2{-1.0, 99.0}, Vec2{1.0, 101.0}}).size() == 1);

    undo.undo(doc);
    CHECK(geo::isClose(doc.findEntity(id)->boundingBox().max.y, 12.0));
    CHECK(doc.queryEntities({Vec2{-1.0, 99.0}, Vec2{1.0, 101.0}}).empty());
}

TEST_CASE("A block cannot contain itself, nor draw without end", "[model][block]") {
    Document doc;
    REQUIRE(doc.defineBlock(flag()));
    const auto outer = makeBlock("Zewn", {}, {made(Insert{flag(), {}, 1.0, 1.0, {}})});
    REQUIRE(doc.defineBlock(outer));
    CHECK_FALSE(doc.defineBlock(makeBlock("flaga", {}, {made(Insert{outer, {}, 1.0, 1.0, {}})})));
    CHECK_FALSE(doc.defineBlock(makeBlock("Flaga", {}, {made(Insert{flag(), {}, 1.0, 1.0, {}})})));
    CHECK(doc.findBlock("Flaga")->entities.size() == 2);

    auto growing = flag();
    for (int i = 0; i < 30; ++i) {
        const Insert twice{growing, {}, 1.0, 1.0, {}};
        growing = makeBlock("B" + std::to_string(i), {}, {made(twice), made(twice)});
    }
    CHECK(growing->isTooLarge());
    CHECK_FALSE(doc.defineBlock(growing));
}

TEST_CASE("Style changes reach the contents of blocks", "[model][block]") {
    Document doc;
    doc.defineBlock(makeBlock("Opis", {}, {made(geo::Text{{}, 2.5, Angle{}, "Tekst"})}));
    const auto id = doc.addEntity(Insert{doc.findBlock("Opis"), {}, 1.0, 1.0, {}});
    auto styles = doc.textStyles();
    styles.styles[0].widthFactor = 2.0;
    doc.setTextStyles(styles);
    const auto parts = partsOf(*doc.findEntity(id));
    CHECK(geo::isClose(std::get<geo::Text>(parts.at(0).geometry).shownWidthFactor(), 2.0));
}

TEST_CASE("Exploding gives the objects of the block and keeps nested blocks", "[model][block]") {
    const auto nested = makeBlock("Zewn", {}, {
        made(geo::Point{{5.0, 0.0}}, LayerId{3}, ColorRgb::fromByBlock()),
        made(Insert{flag(), {10.0, 0.0}, 1.0, 1.0, Angle::fromDegrees(30.0)}),
    });
    auto entity = made(Insert{nested, {100.0, 0.0}, 2.0, 2.0, {}}, LayerId{4});
    const auto pieces = explodeEntity(entity);
    REQUIRE(pieces.size() == 2);
    CHECK(near(std::get<geo::Point>(pieces[0].geometry).position, {110.0, 0.0}));
    CHECK(pieces[0].layerId == LayerId{3});
    CHECK(pieces[0].color.byBlock);
    const auto& inner = std::get<Insert>(pieces[1].geometry);
    CHECK(near(inner.position, {120.0, 0.0}));
    CHECK(geo::isClose(inner.scaleX, 2.0));

    // Slanted by unequal scales, the turned nested insert is no longer one.
    std::get<Insert>(entity.geometry).scaleY = 1.0;
    const auto slanted = explodeEntity(entity);
    REQUIRE(slanted.size() == 3);
    CHECK(std::holds_alternative<geo::Ellipse>(slanted[2].geometry));

    // Other objects fall apart as before.
    const auto sides = explodeEntity(made(geo::Polyline::makeRectangle({0.0, 0.0}, {2.0, 1.0}), LayerId{2}));
    REQUIRE(sides.size() == 4);
    CHECK(sides[0].layerId == LayerId{2});
}

TEST_CASE("A dimension in a scaled block still shows the size it was drawn with", "[model][block]") {
    geo::Dimension d;
    d.first = {0.0, 0.0};
    d.second = {90.0, 0.0};
    d.linePoint = {45.0, 20.0};
    const auto block = makeBlock("Drzwi", {}, {made(d)});
    for (const auto& part : partsOf(made(Insert{block, {}, 2.0, 2.0, {}}))) {
        CHECK_FALSE(std::holds_alternative<geo::Dimension>(part.geometry));
        if (const auto* text = std::get_if<geo::Text>(&part.geometry)) {
            CHECK(text->content == "90");
            CHECK(geo::isClose(text->height, 5.0));
        }
    }
    const auto whole = partsOf(made(Insert{block, {}, 1.0, 1.0, {}}));
    CHECK(std::holds_alternative<geo::Dimension>(whole.at(0).geometry));
}

TEST_CASE("Selection windows, snapping, trimming and hatching see inside blocks", "[model][block]") {
    Document doc;
    const auto frame = makeBlock("Rama", {}, {made(geo::Polyline::makeRectangle({0.0, 0.0}, {10.0, 10.0}))});
    const auto id = doc.addEntity(Insert{frame, {100.0, 0.0}, 1.0, 1.0, {}});
    const auto geometry = doc.findEntity(id)->geometry; // the drawing grows below
    CHECK(doesGeometryCrossOrInsideBox(geometry, {Vec2{95.0, 4.0}, Vec2{102.0, 6.0}}));
    CHECK_FALSE(doesGeometryCrossOrInsideBox(geometry, {Vec2{102.0, 4.0}, Vec2{104.0, 6.0}}));

    snap::SnapEngine engine;
    auto settings = engine.settings();
    settings.osnapEnabled = settings.endpoint = settings.insertion = settings.intersection = true;
    engine.setSettings(settings);
    const auto corner = engine.findBestSnap(doc, {110.2, 10.1}, 1.0, std::nullopt, 0.0);
    CHECK(near(corner.point, {110.0, 10.0}));
    doc.addEntity(geo::LineSegment{{105.0, 5.0}, {120.0, 5.0}});
    const auto crossing = engine.findBestSnap(doc, {110.1, 5.1}, 1.0, std::nullopt, 0.0);
    CHECK(crossing.type == snap::SnapType::Intersection);

    CHECK(intersectGeometries(geometry, geo::LineSegment{{105.0, 5.0}, {120.0, 5.0}}).size() == 1);

    HatchBoundary boundary{doc};
    const auto loops = boundary.around({102.0, 2.0});
    REQUIRE(loops.has_value());
    CHECK(near(loops->front().boundingBox().max, {110.0, 10.0}));
}

TEST_CASE("The insertion point of a block can be snapped to", "[model][block]") {
    Document doc;
    doc.addEntity(Insert{flag(), {50.0, 50.0}, 1.0, 1.0, {}});
    doc.addEntity(Insert{makeBlock("Daleko", {}, {made(geo::Circle{{30.0, 0.0}, 1.0})}), {0.0, 0.0}, 1.0, 1.0, {}});
    snap::SnapEngine engine;
    snap::SnapSettings settings;
    settings.osnapEnabled = settings.insertion = true;
    engine.setSettings(settings);
    const auto hit = engine.findBestSnap(doc, {0.2, 0.1}, 1.0, std::nullopt, 0.0);
    CHECK(hit.type == snap::SnapType::Insertion);
    CHECK(near(hit.point, {0.0, 0.0}));
}
