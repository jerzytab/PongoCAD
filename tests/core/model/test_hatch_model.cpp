#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/HatchBoundary.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <vector>

namespace geo = pongocad::core::geometry;
using namespace pongocad::core::model;
using geo::isClose;

namespace {

geo::Hatch sample(const char* pattern) {
    geo::Hatch h;
    h.loops = {geo::Polyline::makeRectangle({0, 0}, {40, 20}), *boundaryCurve(geo::Circle{{10, 10}, 5})};
    h.pattern = *geo::findHatchPattern(pattern);
    return h;
}

double areaOf(const std::vector<geo::Polyline>& loops) {
    geo::Hatch h;
    h.loops = loops;
    return h.area();
}

} // namespace

TEST_CASE("Hatch follows move, rotate, scale and mirror", "[model][hatch]") {
    const EntityGeometry g = sample("ANSI31");
    const double area = std::get<geo::Hatch>(g).area();
    const auto moved = std::get<geo::Hatch>(translateGeometry(g, {5, 5}));
    CHECK(geo::areClose(moved.origin, {5, 5}));
    CHECK(moved.contains({44, 24}));
    const auto turned = std::get<geo::Hatch>(rotateGeometry(g, {0, 0}, geo::Angle::fromDegrees(90)));
    CHECK(isClose(turned.rotation.degrees(), 90.0));
    CHECK(isClose(turned.area(), area));
    const auto scaled = std::get<geo::Hatch>(scaleGeometry(g, {0, 0}, 2.0));
    CHECK(isClose(scaled.scale, 2.0));
    CHECK(isClose(scaled.area(), 4.0 * area));
    CHECK(scaled.patternLines(1000)->size() == std::get<geo::Hatch>(g).patternLines(1000)->size());
    const auto mirrored = std::get<geo::Hatch>(mirrorGeometry(g, {0, 0}, {0, 1}));
    CHECK(isClose(mirrored.area(), area));
    CHECK_FALSE(mirrored.contains({-10, 10}));
    CHECK(mirrored.contains({-30, 10}));
}

TEST_CASE("Hatch selection boxes and exploding", "[model][hatch]") {
    const EntityGeometry g = sample("ANSI31");
    CHECK(doesGeometryCrossOrInsideBox(g, {{25, 5}, {26, 6}}));       // within the area
    CHECK_FALSE(doesGeometryCrossOrInsideBox(g, {{9, 9}, {11, 11}})); // within the hole
    CHECK(doesGeometryCrossOrInsideBox(g, {{-5, 5}, {1, 6}}));
    CHECK_FALSE(explodeGeometry(g).empty());
    CHECK(explodeGeometry(sample("SOLID")).empty());
    CHECK_FALSE(offsetGeometry(g, 1.0, {0, 0}));
}

TEST_CASE("Hatch boundary around a point", "[model][hatch]") {
    Document doc;
    // Four lines, one of them on a hidden layer in the second part.
    doc.addEntity(geo::LineSegment{{0, 0}, {100, 0}});
    doc.addEntity(geo::LineSegment{{100, 0}, {100, 60}});
    doc.addEntity(geo::LineSegment{{100, 60}, {0, 60}});
    const auto last = doc.addEntity(geo::LineSegment{{0, 60}, {0, 0}});
    doc.addEntity(geo::Ellipse{{70, 30}, {10, 0}, 0.5, {}, {}});
    const double shape = 6000.0 - geo::kPi * 50.0;
    CHECK(isClose(areaOf(*HatchBoundary{doc}.around({5, 5})), shape, 0.01));

    doc.addEntity(geo::Point{{20, 20}});
    doc.addEntity(sample("ANSI31")); // a hatch bounds nothing
    const geo::Text text{{20, 40}, 5.0, {}, "Opis"};
    doc.addEntity(text);
    const auto around = HatchBoundary{doc}.around({5, 5});
    REQUIRE(around);
    CHECK(around->size() == 3); // the text is left free
    CHECK_FALSE(geo::isInsideLoops(*around, text.frameCenter()));

    auto hidden = *doc.findEntity(last);
    hidden.layerId = doc.addLayer("Ukryta", ColorRgb{1, 2, 3});
    REQUIRE(doc.updateEntity(hidden));
    CHECK(HatchBoundary{doc}.around({5, 5}));
    auto layer = *doc.findLayer(hidden.layerId);
    layer.visible = false;
    REQUIRE(doc.updateLayer(layer));
    CHECK_FALSE(HatchBoundary{doc}.around({5, 5}));
}

TEST_CASE("Outlines of selected objects", "[model][hatch]") {
    Document doc;
    const std::array ids{
        doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {50, 50})), doc.addEntity(geo::Circle{{25, 25}, 10}),
        doc.addEntity(geo::Arc{{100, 0}, 10.0, {}, geo::Angle::fromDegrees(180)}),
        doc.addEntity(geo::LineSegment{{90, 0}, {110, 0}}),
    };
    CHECK(isClose(areaOf(outlinesOf(doc, ids)), 2500.0 - 100.0 * geo::kPi + 50.0 * geo::kPi, 1e-6));
    CHECK(outlinesOf(doc, std::array{ids[2]}).empty());
}

TEST_CASE("Hatch boundary looks as far as it has to", "[model][hatch]") {
    // A frame around a field of squares: the search near the point sees only
    // some of them, the space between them reaches to the frame.
    Document doc;
    doc.addEntity(geo::Polyline::makeRectangle({-5, -5}, {405, 405}));
    for (int i = 0; i < 40; ++i) {
        for (int j = 0; j < 40; ++j) {
            const geo::Vec2 corner{i * 10.0, j * 10.0};
            doc.addEntity(geo::Polyline::makeRectangle(corner, corner + geo::Vec2{6, 6}));
        }
    }
    HatchBoundary boundary{doc};
    const auto one = boundary.around({203, 203}, 100); // few objects are enough
    REQUIRE(one);
    CHECK(isClose(areaOf(*one), 36.0));
    CHECK_FALSE(boundary.around({208, 208}, 100));
    const auto between = boundary.around({208, 208});
    REQUIRE(between);
    CHECK(between->size() == 1601);
    CHECK(isClose(areaOf(*between), 410.0 * 410.0 - 1600.0 * 36.0, 1e-5));
    CHECK_FALSE(boundary.around({-10, 0}));
}

TEST_CASE("A gradient moves, turns and scales with its area", "[model][hatch][gradient]") {
    namespace geo = pongocad::core::geometry;
    namespace model = pongocad::core::model;
    geo::Hatch h;
    h.loops = {geo::Polyline::makeRectangle({0, 0}, {40, 20})};
    h.gradient.emplace();
    const auto turned = std::get<geo::Hatch>(model::rotateGeometry(h, {0, 0}, geo::Angle::fromDegrees(90)));
    CHECK(turned.gradient == h.gradient);
    const auto fill = turned.gradientFill();
    CHECK(geo::areClose(fill->from, geo::Vec2{-10, 0}, 1e-9));
    CHECK(geo::areClose(fill->to, geo::Vec2{-10, 40}, 1e-9));
    CHECK(std::get<geo::Hatch>(model::mirrorGeometry(h, {0, 0}, {0, 1})).gradient);
    CHECK(model::explodeGeometry(h).empty());
}
