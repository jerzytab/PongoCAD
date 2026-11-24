#include <catch2/catch_test_macros.hpp>

#include <opencad2d/core/commands/Command.hpp>
#include <opencad2d/core/geometry/Angle.hpp>
#include <opencad2d/core/geometry/BoundingBox.hpp>
#include <opencad2d/core/geometry/Intersections.hpp>
#include <opencad2d/core/geometry/Primitives.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/core/geometry/Vec2.hpp>
#include <opencad2d/core/model/Document.hpp>
#include <opencad2d/core/snap/SnapEngine.hpp>

namespace {

class RenameDocumentCommand final : public opencad2d::core::commands::Command {
public:
    explicit RenameDocumentCommand(std::string newName)
        : newName_{std::move(newName)} {}

    [[nodiscard]] std::string_view description() const noexcept override {
        return "Rename Document";
    }

    void execute(opencad2d::core::model::Document& document) override {
        previousName_ = document.name();
        document.setName(newName_);
    }

    void undo(opencad2d::core::model::Document& document) override {
        document.setName(previousName_);
    }

private:
    std::string newName_;
    std::string previousName_;
};

} // namespace

TEST_CASE("Tolerance isClose compares floating point numbers within EPS", "[core][geometry]") {
    using opencad2d::core::geometry::isClose;
    using opencad2d::core::geometry::isZero;

    CHECK(isClose(1.0, 1.0 + 1e-10));
    CHECK_FALSE(isClose(1.0, 1.0 + 1e-6));
    CHECK(isZero(1e-12));
}

TEST_CASE("Angle normalization and CCW sweep checks", "[core][geometry]") {
    using opencad2d::core::geometry::Angle;
    using opencad2d::core::geometry::isAngleOnCcwSweep;
    using opencad2d::core::geometry::isClose;

    const auto a = Angle::fromDegrees(450.0).normalizedTwoPi();
    CHECK(isClose(a.degrees(), 90.0));

    const auto neg = Angle::fromDegrees(-45.0).normalizedTwoPi();
    CHECK(isClose(neg.degrees(), 315.0));

    const auto sym = Angle::fromDegrees(270.0).normalizedSymmetric();
    CHECK(isClose(sym.degrees(), -90.0));

    // Arc crossing 0 degrees: from 315 deg to 45 deg CCW
    const auto start = Angle::fromDegrees(315.0);
    const auto end = Angle::fromDegrees(45.0);
    CHECK(isAngleOnCcwSweep(Angle::fromDegrees(0.0), start, end));
    CHECK(isAngleOnCcwSweep(Angle::fromDegrees(350.0), start, end));
    CHECK_FALSE(isAngleOnCcwSweep(Angle::fromDegrees(180.0), start, end));
}

TEST_CASE("Vec2 computes vector operations, rotation, and distance", "[core][geometry]") {
    using opencad2d::core::geometry::Angle;
    using opencad2d::core::geometry::areClose;
    using opencad2d::core::geometry::isClose;
    using opencad2d::core::geometry::Vec2;

    constexpr Vec2 a{3.0, 4.0};
    constexpr Vec2 b{1.0, -2.0};

    CHECK(areClose(a + b, Vec2{4.0, 2.0}));
    CHECK(areClose(a - b, Vec2{2.0, 6.0}));
    CHECK(isClose(a.length(), 5.0));
    CHECK(areClose(a.normalized(), Vec2{0.6, 0.8}));

    const Vec2 rot90 = Vec2{2.0, 0.0}.rotated(Angle::fromDegrees(90.0));
    CHECK(areClose(rot90, Vec2{0.0, 2.0}));

    const Vec2 rotAround = Vec2{3.0, 1.0}.rotatedAround(Vec2{1.0, 1.0}, Angle::fromDegrees(90.0));
    CHECK(areClose(rotAround, Vec2{1.0, 3.0}));
}

TEST_CASE("BoundingBox containment and intersection", "[core][geometry]") {
    using opencad2d::core::geometry::BoundingBox;
    using opencad2d::core::geometry::Vec2;

    const auto boxA = BoundingBox::fromTwoPoints(Vec2{10.0, 20.0}, Vec2{0.0, 0.0});
    CHECK(boxA.isValid());
    CHECK(boxA.contains(Vec2{5.0, 10.0}));
    CHECK_FALSE(boxA.contains(Vec2{15.0, 10.0}));

    const auto boxB = BoundingBox::fromTwoPoints(Vec2{5.0, 5.0}, Vec2{15.0, 15.0});
    CHECK(boxA.intersects(boxB));
    CHECK_FALSE(boxA.containsBox(boxB));
}

TEST_CASE("LineSegment, Circle, Arc, and Polyline geometry queries", "[core][geometry]") {
    using opencad2d::core::geometry::Angle;
    using opencad2d::core::geometry::Arc;
    using opencad2d::core::geometry::areClose;
    using opencad2d::core::geometry::bulgeToArc;
    using opencad2d::core::geometry::Circle;
    using opencad2d::core::geometry::isClose;
    using opencad2d::core::geometry::LineSegment;
    using opencad2d::core::geometry::Polyline;
    using opencad2d::core::geometry::Vec2;

    const LineSegment seg{Vec2{0.0, 0.0}, Vec2{10.0, 0.0}};
    CHECK(areClose(seg.midpoint(), Vec2{5.0, 0.0}));
    CHECK(areClose(seg.closestPoint(Vec2{4.0, 3.0}), Vec2{4.0, 0.0}));
    CHECK(isClose(seg.distanceToPoint(Vec2{4.0, 3.0}), 3.0));
    CHECK(areClose(seg.closestPoint(Vec2{-5.0, 2.0}), Vec2{0.0, 0.0}));

    const Circle circle{Vec2{0.0, 0.0}, 10.0};
    CHECK(areClose(circle.closestPoint(Vec2{20.0, 0.0}), Vec2{10.0, 0.0}));
    CHECK(isClose(circle.distanceToPoint(Vec2{0.0, 15.0}), 5.0));

    // Quarter circle arc in first quadrant (0 to 90 deg)
    const Arc arc{Vec2{0.0, 0.0}, 10.0, Angle::fromDegrees(0.0), Angle::fromDegrees(90.0)};
    CHECK(areClose(arc.startPoint(), Vec2{10.0, 0.0}));
    CHECK(areClose(arc.endPoint(), Vec2{0.0, 10.0}));
    CHECK(isClose(arc.sweepAngle().degrees(), 90.0));
    CHECK(areClose(arc.closestPoint(Vec2{-10.0, 0.0}), Vec2{0.0, 10.0}));

    // 3-point arc through (10, 0), (0, 10), (-10, 0)
    const auto arc3Opt = Arc::fromThreePoints(Vec2{10.0, 0.0}, Vec2{0.0, 10.0}, Vec2{-10.0, 0.0});
    REQUIRE(arc3Opt.has_value());
    CHECK(areClose(arc3Opt->center, Vec2{0.0, 0.0}));
    CHECK(isClose(arc3Opt->radius, 10.0));
    CHECK(isClose(arc3Opt->sweepAngle().degrees(), 180.0));

    // Bulge = 1.0 corresponds to a 180-degree CCW semicircle
    const auto semiOpt = bulgeToArc(Vec2{0.0, 0.0}, Vec2{10.0, 0.0}, 1.0);
    REQUIRE(semiOpt.has_value());
    CHECK(areClose(semiOpt->center, Vec2{5.0, 0.0}));
    CHECK(isClose(semiOpt->radius, 5.0));

    // Rectangle polyline
    const Polyline rect = Polyline::makeRectangle(Vec2{0.0, 0.0}, Vec2{10.0, 20.0});
    CHECK(rect.closed);
    CHECK(rect.segmentCount() == 4);
    CHECK(isClose(rect.distanceToPoint(Vec2{5.0, 2.0}), 2.0));
}

TEST_CASE("2D Intersections: Line-Line, Segment-Circle, Circle-Circle, Arc-Arc", "[core][geometry]") {
    using opencad2d::core::geometry::Angle;
    using opencad2d::core::geometry::Arc;
    using opencad2d::core::geometry::areClose;
    using opencad2d::core::geometry::Circle;
    using opencad2d::core::geometry::intersectCircleCircle;
    using opencad2d::core::geometry::intersectSegmentArc;
    using opencad2d::core::geometry::intersectSegmentCircle;
    using opencad2d::core::geometry::intersectSegments;
    using opencad2d::core::geometry::LineSegment;
    using opencad2d::core::geometry::Vec2;

    // 1. Segment-Segment intersection
    const LineSegment s1{Vec2{0.0, 0.0}, Vec2{10.0, 10.0}};
    const LineSegment s2{Vec2{0.0, 10.0}, Vec2{10.0, 0.0}};
    const auto segHits = intersectSegments(s1, s2);
    REQUIRE(segHits.size() == 1);
    CHECK(areClose(segHits[0], Vec2{5.0, 5.0}));

    // 2. Segment-Circle intersection
    const Circle circle{Vec2{0.0, 0.0}, 5.0};
    const LineSegment horiz{Vec2{-10.0, 3.0}, Vec2{10.0, 3.0}};
    const auto scHits = intersectSegmentCircle(horiz, circle);
    REQUIRE(scHits.size() == 2);
    CHECK(areClose(scHits[0], Vec2{-4.0, 3.0}));
    CHECK(areClose(scHits[1], Vec2{4.0, 3.0}));

    // 3. Segment-Arc intersection (first quadrant arc only)
    const Arc firstQuadArc{Vec2{0.0, 0.0}, 5.0, Angle::fromDegrees(0.0), Angle::fromDegrees(90.0)};
    const auto saHits = intersectSegmentArc(horiz, firstQuadArc);
    REQUIRE(saHits.size() == 1);
    CHECK(areClose(saHits[0], Vec2{4.0, 3.0}));

    // 4. Circle-Circle intersection (two circles of radius 5 centered at (0,0) and (8,0))
    const Circle c1{Vec2{0.0, 0.0}, 5.0};
    const Circle c2{Vec2{8.0, 0.0}, 5.0};
    const auto ccHits = intersectCircleCircle(c1, c2);
    REQUIRE(ccHits.size() == 2);
    CHECK(areClose(ccHits[0], Vec2{4.0, 3.0}));
    CHECK(areClose(ccHits[1], Vec2{4.0, -3.0}));
}

TEST_CASE("UndoStack executes command and restores initial state on undo", "[core][commands]") {
    opencad2d::core::model::Document doc;
    opencad2d::core::commands::UndoStack undoStack;

    REQUIRE(doc.name() == "Rysunek1");
    REQUIRE_FALSE(undoStack.canUndo());

    undoStack.executeAndPush(std::make_unique<RenameDocumentCommand>("Projekt_Uczelnia"), doc);
    CHECK(doc.name() == "Projekt_Uczelnia");
    CHECK(undoStack.canUndo());
    CHECK_FALSE(undoStack.canRedo());

    undoStack.undo(doc);
    CHECK(doc.name() == "Rysunek1");
    CHECK_FALSE(undoStack.canUndo());
    CHECK(undoStack.canRedo());

    undoStack.redo(doc);
    CHECK(doc.name() == "Projekt_Uczelnia");
}

TEST_CASE("Document entities and AddEntityCommand / RemoveEntitiesCommand undo-redo", "[core][model][commands]") {
    using opencad2d::core::commands::AddEntityCommand;
    using opencad2d::core::commands::RemoveEntitiesCommand;
    using opencad2d::core::commands::UndoStack;
    using opencad2d::core::geometry::Circle;
    using opencad2d::core::geometry::isClose;
    using opencad2d::core::geometry::LineSegment;
    using opencad2d::core::geometry::Vec2;
    using opencad2d::core::model::Document;

    Document doc;
    UndoStack stack;

    REQUIRE(doc.entityCount() == 0);
    stack.executeAndPush(
        std::make_unique<AddEntityCommand>(LineSegment{Vec2{0.0, 0.0}, Vec2{100.0, 50.0}}, "LINIA"),
        doc
    );
    stack.executeAndPush(
        std::make_unique<AddEntityCommand>(Circle{Vec2{50.0, 25.0}, 20.0}, "OKRĄG"),
        doc
    );

    REQUIRE(doc.entityCount() == 2);
    const auto extents = doc.computeExtents();
    CHECK(extents.isValid());
    CHECK(isClose(extents.min.x, 0.0));
    CHECK(isClose(extents.max.x, 100.0));

    // Undo circle
    stack.undo(doc);
    CHECK(doc.entityCount() == 1);

    // Redo circle
    stack.redo(doc);
    REQUIRE(doc.entityCount() == 2);

    // Remove first entity via RemoveEntitiesCommand
    const auto firstId = doc.entities().front().id;
    stack.executeAndPush(
        std::make_unique<RemoveEntitiesCommand>(std::vector{firstId}, "WYMAŻ"),
        doc
    );
    CHECK(doc.entityCount() == 1);

    stack.undo(doc);
    CHECK(doc.entityCount() == 2);
}

TEST_CASE("Stage 4: Transformations, Grips, Window/Crossing selection and Modify/Explode commands", "[core][model][commands]") {
    using opencad2d::core::commands::AddEntitiesCommand;
    using opencad2d::core::commands::AddEntityCommand;
    using opencad2d::core::commands::ModifyEntitiesCommand;
    using opencad2d::core::commands::ReplaceEntitiesCommand;
    using opencad2d::core::commands::UndoStack;
    using opencad2d::core::geometry::Angle;
    using opencad2d::core::geometry::areClose;
    using opencad2d::core::geometry::BoundingBox;
    using opencad2d::core::geometry::Circle;
    using opencad2d::core::geometry::isClose;
    using opencad2d::core::geometry::LineSegment;
    using opencad2d::core::geometry::Polyline;
    using opencad2d::core::geometry::Vec2;
    using opencad2d::core::model::applyGripMove;
    using opencad2d::core::model::computeGripPoints;
    using opencad2d::core::model::Document;
    using opencad2d::core::model::doesGeometryCrossOrInsideBox;
    using opencad2d::core::model::EntityGeometry;
    using opencad2d::core::model::explodeGeometry;
    using opencad2d::core::model::isGeometryInsideWindow;
    using opencad2d::core::model::mirrorGeometry;
    using opencad2d::core::model::offsetGeometry;
    using opencad2d::core::model::rotateGeometry;
    using opencad2d::core::model::scaleGeometry;
    using opencad2d::core::model::translateGeometry;

    // 1. Translate, Rotate, Scale, Mirror
    const EntityGeometry lineGeom = LineSegment{Vec2{10.0, 0.0}, Vec2{30.0, 0.0}};
    const auto moved = translateGeometry(lineGeom, Vec2{5.0, 15.0});
    const auto& movedSeg = std::get<LineSegment>(moved);
    CHECK(areClose(movedSeg.start, Vec2{15.0, 15.0}));
    CHECK(areClose(movedSeg.end, Vec2{35.0, 15.0}));

    const auto rotated = rotateGeometry(lineGeom, Vec2{0.0, 0.0}, Angle::fromDegrees(90.0));
    const auto& rotSeg = std::get<LineSegment>(rotated);
    CHECK(areClose(rotSeg.start, Vec2{0.0, 10.0}));
    CHECK(areClose(rotSeg.end, Vec2{0.0, 30.0}));

    const auto scaled = scaleGeometry(lineGeom, Vec2{10.0, 0.0}, 2.5);
    const auto& scaledSeg = std::get<LineSegment>(scaled);
    CHECK(areClose(scaledSeg.start, Vec2{10.0, 0.0}));
    CHECK(areClose(scaledSeg.end, Vec2{60.0, 0.0}));

    const auto mirrored = mirrorGeometry(
        LineSegment{Vec2{10.0, 20.0}, Vec2{30.0, 40.0}},
        Vec2{0.0, 0.0},
        Vec2{100.0, 0.0}
    );
    const auto& mirSeg = std::get<LineSegment>(mirrored);
    CHECK(areClose(mirSeg.start, Vec2{10.0, -20.0}));
    CHECK(areClose(mirSeg.end, Vec2{30.0, -40.0}));

    // 2. Offset Circle & LineSegment
    const auto offsetCircOpt = offsetGeometry(Circle{Vec2{0.0, 0.0}, 20.0}, 5.0, Vec2{50.0, 0.0});
    REQUIRE(offsetCircOpt.has_value());
    CHECK(isClose(std::get<Circle>(*offsetCircOpt).radius, 25.0));

    const auto offsetInOpt = offsetGeometry(Circle{Vec2{0.0, 0.0}, 20.0}, 5.0, Vec2{2.0, 0.0});
    REQUIRE(offsetInOpt.has_value());
    CHECK(isClose(std::get<Circle>(*offsetInOpt).radius, 15.0));

    // 3. Grips and grip move
    const auto grips = computeGripPoints(lineGeom);
    REQUIRE(grips.size() == 3);
    CHECK(areClose(grips[1], Vec2{20.0, 0.0})); // midpoint grip

    const auto stretched = applyGripMove(lineGeom, 2, Vec2{30.0, 25.0});
    CHECK(areClose(std::get<LineSegment>(stretched).end, Vec2{30.0, 25.0}));

    // 4. Window vs Crossing selection box
    const BoundingBox selBox{Vec2{0.0, 0.0}, Vec2{20.0, 20.0}};
    const EntityGeometry crossingLine = LineSegment{Vec2{10.0, 10.0}, Vec2{40.0, 10.0}};
    CHECK_FALSE(isGeometryInsideWindow(crossingLine, selBox));
    CHECK(doesGeometryCrossOrInsideBox(crossingLine, selBox));

    const EntityGeometry insideLine = LineSegment{Vec2{2.0, 2.0}, Vec2{18.0, 18.0}};
    CHECK(isGeometryInsideWindow(insideLine, selBox));
    CHECK(doesGeometryCrossOrInsideBox(insideLine, selBox));

    // 5. Explode rectangle polyline into 4 LineSegments via ReplaceEntitiesCommand
    Document doc;
    UndoStack stack;
    stack.executeAndPush(
        std::make_unique<AddEntityCommand>(Polyline::makeRectangle(Vec2{0.0, 0.0}, Vec2{50.0, 30.0}), "PROSTOKĄT"),
        doc
    );
    REQUIRE(doc.entityCount() == 1);
    const auto rectEntity = doc.entities().front();
    const auto parts = explodeGeometry(rectEntity.geometry);
    REQUIRE(parts.size() == 4);

    std::vector<AddEntitiesCommand::NewEntitySpec> specs;
    for (const auto& p : parts) {
        specs.push_back(AddEntitiesCommand::NewEntitySpec{p, rectEntity.layerId, rectEntity.color});
    }
    stack.executeAndPush(
        std::make_unique<ReplaceEntitiesCommand>(std::vector{rectEntity.id}, std::move(specs), "ROZBIJ"),
        doc
    );
    CHECK(doc.entityCount() == 4);

    stack.undo(doc);
    REQUIRE(doc.entityCount() == 1);
    CHECK(std::holds_alternative<Polyline>(doc.entities().front().geometry));

    // 6. ModifyEntitiesCommand undo/redo
    auto modifiedEntity = doc.entities().front();
    modifiedEntity.geometry = translateGeometry(modifiedEntity.geometry, Vec2{100.0, 0.0});
    stack.executeAndPush(
        std::make_unique<ModifyEntitiesCommand>(
            std::vector{rectEntity},
            std::vector{modifiedEntity},
            "PRZESUŃ"
        ),
        doc
    );
    CHECK(isClose(doc.entities().front().boundingBox().min.x, 100.0));
    stack.undo(doc);
    CHECK(isClose(doc.entities().front().boundingBox().min.x, 0.0));
}

TEST_CASE("Stage 6: SnapEngine OSNAP modes (Endpoint, Midpoint, Center, Intersection, Grid)", "[core][snap]") {
    using opencad2d::core::geometry::areClose;
    using opencad2d::core::geometry::Circle;
    using opencad2d::core::geometry::LineSegment;
    using opencad2d::core::geometry::Vec2;
    using opencad2d::core::model::Document;
    using opencad2d::core::snap::SnapEngine;
    using opencad2d::core::snap::SnapType;

    Document doc;
    doc.addEntity(LineSegment{Vec2{0.0, 0.0}, Vec2{100.0, 0.0}});
    doc.addEntity(LineSegment{Vec2{50.0, -40.0}, Vec2{50.0, 40.0}});
    doc.addEntity(Circle{Vec2{200.0, 100.0}, 30.0});

    SnapEngine snap;

    // 1. Endpoint snap near (100, 0)
    const auto epRes = snap.findBestSnap(doc, Vec2{98.5, 1.2}, 5.0);
    REQUIRE(epRes.isValid());
    CHECK(epRes.type == SnapType::Endpoint);
    CHECK(areClose(epRes.point, Vec2{100.0, 0.0}));

    // 2. Intersection snap near (50, 0) where the two lines cross
    const auto intRes = snap.findBestSnap(doc, Vec2{50.8, 0.7}, 5.0);
    REQUIRE(intRes.isValid());
    CHECK(intRes.type == SnapType::Intersection);
    CHECK(areClose(intRes.point, Vec2{50.0, 0.0}));

    // 3. Midpoint snap near (50, 20) on vertical segment or on a standalone segment
    doc.addEntity(LineSegment{Vec2{0.0, 60.0}, Vec2{40.0, 60.0}});
    const auto midRes = snap.findBestSnap(doc, Vec2{21.0, 59.2}, 5.0);
    REQUIRE(midRes.isValid());
    CHECK(midRes.type == SnapType::Midpoint);
    CHECK(areClose(midRes.point, Vec2{20.0, 60.0}));

    // 4. Circle Center snap triggered when hovering near circle rim
    const auto ctrRes = snap.findBestSnap(doc, Vec2{230.5, 100.0}, 5.0);
    REQUIRE(ctrRes.isValid());
    CHECK(ctrRes.type == SnapType::Center);
    CHECK(areClose(ctrRes.point, Vec2{200.0, 100.0}));

    // 5. Grid snap fallback when no entity is within aperture
    auto settings = snap.settings();
    settings.gridSnapEnabled = true;
    snap.setSettings(settings);
    const auto gridRes = snap.findBestSnap(doc, Vec2{-73.2, -18.6}, 5.0, std::nullopt, 10.0);
    REQUIRE(gridRes.isValid());
    CHECK(gridRes.type == SnapType::Grid);
    CHECK(areClose(gridRes.point, Vec2{-70.0, -20.0}));
}
