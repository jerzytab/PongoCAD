// Point, ellipse and text through the model operations and OSNAP.

#include <catch2/catch_test_macros.hpp>

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/core/model/EditGeometry.hpp>
#include <microcad/core/snap/SnapEngine.hpp>

#include <vector>

namespace {

using namespace microcad::core::geometry;
using namespace microcad::core::model;
using microcad::core::snap::SnapEngine;
using microcad::core::snap::SnapType;

const Ellipse kEllipse{Vec2{10.0, 0.0}, Vec2{5.0, 0.0}, 0.6, Angle{}, Angle{}};

Angle deg(double d) { return Angle::fromDegrees(d); }

} // namespace

TEST_CASE("Move, rotate and scale work on point, ellipse and text", "[core][model]") {
    CHECK(areClose(std::get<Point>(translateGeometry(Point{{1.0, 2.0}}, {3.0, 4.0})).position, Vec2{4.0, 6.0}));

    const auto turned = std::get<Ellipse>(rotateGeometry(kEllipse, {0.0, 0.0}, deg(90.0)));
    CHECK(areClose(turned.center, Vec2{0.0, 10.0}));
    CHECK(areClose(turned.majorAxis, Vec2{0.0, 5.0}));

    const Text text{{2.0, 0.0}, 3.0, Angle{}, "A"};
    const auto big = std::get<Text>(scaleGeometry(text, {0.0, 0.0}, 2.0));
    CHECK(isClose(big.height, 6.0));
    CHECK(areClose(big.position, Vec2{4.0, 0.0}));
    CHECK(isClose(std::get<Text>(rotateGeometry(text, {0.0, 0.0}, deg(30.0))).rotation.degrees(), 30.0));
}

TEST_CASE("Mirrored elliptical arc covers the mirrored curve", "[core][model]") {
    Ellipse arc = kEllipse;
    arc.startParam = deg(10.0);
    arc.endParam = deg(100.0);
    const auto mirrored = std::get<Ellipse>(mirrorGeometry(arc, {0.0, 0.0}, {0.0, 1.0}));
    CHECK(areClose(mirrored.startPoint(), Vec2{-arc.endPoint().x, arc.endPoint().y}));
    CHECK(areClose(mirrored.endPoint(), Vec2{-arc.startPoint().x, arc.startPoint().y}));
    CHECK(isClose(mirrored.sweepRadians(), arc.sweepRadians()));
}

TEST_CASE("Mirrored text stays readable in the mirrored place", "[core][model]") {
    const Text text{{10.0, 0.0}, 3.0, Angle{}, "Napis"};
    const auto box = text.boundingBox();

    const auto left = std::get<Text>(mirrorGeometry(text, {0.0, 0.0}, {0.0, 1.0}));
    CHECK(isClose(left.rotation.radians(), 0.0));
    CHECK(isClose(left.boundingBox().min.x, -box.max.x));
    CHECK(isClose(left.boundingBox().max.x, -box.min.x));

    const auto below = std::get<Text>(mirrorGeometry(text, {0.0, -5.0}, {1.0, -5.0}));
    CHECK(isClose(below.rotation.radians(), 0.0));
    CHECK(isClose(below.boundingBox().min.x, box.min.x));
}

TEST_CASE("Ellipse grips move the centre and both axes", "[core][model]") {
    const auto grips = computeGripPoints(kEllipse);
    REQUIRE(grips.size() == 5);
    const auto wider = std::get<Ellipse>(applyGripMove(kEllipse, 1, {18.0, 0.0}));
    CHECK(isClose(wider.majorRadius(), 8.0));
    CHECK(isClose(wider.minorRadius(), 3.0));
    // Pulling the minor axis past the major one swaps them.
    const auto tall = std::get<Ellipse>(applyGripMove(kEllipse, 2, {10.0, 9.0}));
    CHECK(isClose(tall.majorRadius(), 9.0));
    CHECK(isClose(tall.minorRadius(), 5.0));
    CHECK(tall.ratio <= 1.0);
}

TEST_CASE("Selection windows find point, ellipse and text", "[core][model]") {
    const BoundingBox box{{-1.0, -1.0}, {1.0, 1.0}};
    CHECK(doesGeometryCrossOrInsideBox(Point{{0.5, 0.5}}, box));
    CHECK_FALSE(doesGeometryCrossOrInsideBox(Point{{1.5, 0.5}}, box));
    const Ellipse around{{0.0, 0.0}, {10.0, 0.0}, 0.5, Angle{}, Angle{}};
    CHECK_FALSE(doesGeometryCrossOrInsideBox(around, box));
    CHECK(doesGeometryCrossOrInsideBox(kEllipse, BoundingBox{{4.0, -1.0}, {6.0, 1.0}}));
    CHECK(doesGeometryCrossOrInsideBox(Text{{-20.0, -5.0}, 10.0, Angle{}, "HHHHHHHH"}, box)); // window inside the text
}

TEST_CASE("An ellipse cuts and bounds other objects", "[core][model][edit]") {
    const LineSegment line{{0.0, 0.0}, {20.0, 0.0}};
    const std::vector<EntityGeometry> edges{kEllipse};
    const auto trimmed = trimGeometry(line, edges, {10.0, 0.0});
    REQUIRE(trimmed);
    REQUIRE(trimmed->size() == 2);
    CHECK(areClose(std::get<LineSegment>((*trimmed)[0]).end, Vec2{5.0, 0.0}));

    const auto extended = extendGeometry(LineSegment{{0.0, 0.0}, {1.0, 0.0}}, edges, {1.0, 0.0});
    REQUIRE(extended);
    CHECK(areClose(std::get<LineSegment>(*extended).end, Vec2{5.0, 0.0}));

    CHECK(trimGeometry(kEllipse, std::vector<EntityGeometry>{LineSegment{{0.0, 0.0}, {20.0, 0.0}}}, {10.0, 3.0}));
    CHECK_FALSE(extendGeometry(Text{{0.0, 0.0}, 1.0, Angle{}, "A"}, edges, {0.0, 0.0}));
    CHECK_FALSE(breakGeometry(Point{{0.0, 0.0}}, {0.0, 0.0}, {1.0, 0.0}));
    CHECK_FALSE(offsetGeometry(kEllipse, 1.0, {30.0, 0.0}));
}

TEST_CASE("OSNAP finds nodes, insertion points and ellipse points", "[core][snap]") {
    Document doc;
    doc.addEntity(Point{{100.0, 100.0}});
    doc.addEntity(Text{{200.0, 0.0}, 5.0, Angle{}, "Opis"});
    doc.addEntity(kEllipse);
    doc.addEntity(LineSegment{{10.0, -20.0}, {10.0, 20.0}});
    SnapEngine snap;
    auto settings = snap.settings();
    settings.insertion = true;
    settings.quadrant = true;
    settings.nearest = true;
    snap.setSettings(settings);

    const auto node = snap.findBestSnap(doc, {100.4, 100.2}, 1.0);
    CHECK(node.type == SnapType::Node);
    CHECK(areClose(node.point, Vec2{100.0, 100.0}));
    CHECK(snap.findBestSnap(doc, {200.3, 0.2}, 1.0).type == SnapType::Insertion);
    // The inside of a text is no place to land on.
    CHECK_FALSE(snap.findBestSnap(doc, {206.0, 2.0}, 1.0).isValid());

    CHECK(snap.findBestSnap(doc, {15.1, 0.1}, 1.0).type == SnapType::Quadrant);
    settings.quadrant = false;
    snap.setSettings(settings);
    const auto crossing = snap.findBestSnap(doc, {10.1, 3.1}, 0.5);
    CHECK(crossing.type == SnapType::Intersection);
    CHECK(areClose(crossing.point, Vec2{10.0, 3.0}));
}
