#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/ui/CanvasWidget.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>

#include <cmath>

namespace geo = microcad::core::geometry;
using microcad::core::model::Document;
using microcad::tools::ToolKind;
using microcad::ui::CanvasWidget;

namespace {

struct Desk {
    Document doc;
    microcad::core::commands::UndoStack undo;
    CanvasWidget canvas;

    Desk() {
        canvas.setDocumentAndUndoStack(&doc, &undo);
        canvas.resize(1000, 700);
        canvas.setPolarTrackingEnabled(false);
    }
    void move(double x, double y) {
        const QPointF at{x, y};
        QMouseEvent event{QEvent::MouseMove, at, canvas.mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier};
        QApplication::sendEvent(&canvas, &event);
    }
    /// '\t' is Tab, '\n' Enter, '\b' Backspace.
    void type(const QString& letters) {
        for (const QChar c : letters) {
            const int key = c == QLatin1Char{'\t'} ? static_cast<int>(Qt::Key_Tab)
                : c == QLatin1Char{'\n'}           ? static_cast<int>(Qt::Key_Return)
                : c == QLatin1Char{'\b'}           ? static_cast<int>(Qt::Key_Backspace)
                                                   : static_cast<int>(c.toUpper().unicode());
            QKeyEvent event{QEvent::KeyPress, key, Qt::NoModifier, QString{c}};
            QApplication::sendEvent(&canvas, &event);
        }
    }
    [[nodiscard]] geo::Vec2 lastEnd() const {
        REQUIRE(doc.entityCount() > 0);
        return std::get<geo::LineSegment>(doc.entities().back().geometry).end;
    }
};

} // namespace

TEST_CASE("Length and angle of a line are typed with Tab between them", "[ui][pointfields]") {
    Desk desk;
    desk.canvas.startDrawTool(ToolKind::Line);
    desk.type(QStringLiteral("0,0\n"));
    desk.move(900.0, 100.0);
    desk.type(QStringLiteral("\t100\t30\n"));
    REQUIRE(desk.doc.entityCount() == 1);
    CHECK(geo::areClose(desk.lastEnd(), geo::Vec2::fromPolar(100.0, geo::Angle::fromDegrees(30.0)), 1e-9));

    // The next line starts anew. First the angle, then the length over a wrong one.
    desk.type(QStringLiteral("\t\t90\t7\b50\n"));
    CHECK(geo::areClose(desk.lastEnd() - geo::Vec2::fromPolar(100.0, geo::Angle::fromDegrees(30.0)), {0.0, 50.0}, 1e-9));

    // Back in a field, the next letter replaces its value.
    const auto from = desk.lastEnd();
    desk.type(QStringLiteral("\t20\t0\t30\n"));
    CHECK(geo::areClose(desk.lastEnd() - from, {30.0, 0.0}, 1e-9));
}

TEST_CASE("One typed value leaves the other to the cursor", "[ui][pointfields]") {
    Desk desk;
    desk.canvas.startDrawTool(ToolKind::Line);
    desk.type(QStringLiteral("0,0\n"));
    desk.move(900.0, 100.0);
    desk.type(QStringLiteral("\t25\n"));
    CHECK(geo::isClose(desk.lastEnd().length(), 25.0));
    desk.type(QStringLiteral("\t\t22,5"));
    const QPointF at{800.0, 300.0};
    desk.move(at.x(), at.y());
    QMouseEvent click{QEvent::MouseButtonPress, at, desk.canvas.mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
    QApplication::sendEvent(&desk.canvas, &click);
    REQUIRE(desk.doc.entityCount() == 2);
    const auto& line = std::get<geo::LineSegment>(desk.doc.entities().back().geometry);
    CHECK(geo::isClose((line.end - line.start).angle().degrees(), 22.5, 1e-9));
}

TEST_CASE("Points, choices and Esc work beside the fields", "[ui][pointfields]") {
    Desk desk;
    desk.canvas.startDrawTool(ToolKind::Line);
    desk.type(QStringLiteral("0,0\n60,20\n@5,0\n10<90\n"));
    REQUIRE(desk.doc.entityCount() == 3);
    CHECK(geo::areClose(desk.lastEnd(), {65.0, 30.0}, 1e-9));
    desk.type(QStringLiteral("c\n"));
    CHECK(desk.doc.entityCount() == 2);
    desk.type(QStringLiteral("\t5x\n")); // no such length
    CHECK(desk.doc.entityCount() == 2);
    QKeyEvent escape{QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier};
    QApplication::sendEvent(&desk.canvas, &escape);
    CHECK(desk.canvas.activeDrawTool() == ToolKind::Line);
    desk.type(QStringLiteral("\n"));
    CHECK(desk.canvas.activeDrawTool() == ToolKind::None);
}

TEST_CASE("Sides of a rectangle are typed too", "[ui][pointfields]") {
    Desk desk;
    desk.canvas.startDrawTool(ToolKind::Rectangle);
    desk.type(QStringLiteral("0,0\n"));
    desk.move(900.0, 10.0);
    desk.type(QStringLiteral("\t40\t20\n"));
    REQUIRE(desk.doc.entityCount() == 1);
    const auto box = std::get<geo::Polyline>(desk.doc.entities().back().geometry).boundingBox();
    CHECK(geo::isClose(box.width(), 40.0));
    CHECK(geo::isClose(box.height(), 20.0));
}

TEST_CASE("The fields open only with Tab", "[ui][pointfields]") {
    Desk desk;
    QString shown;
    QObject::connect(&desk.canvas, &CanvasWidget::typedInputChanged, [&](const QString& text) { shown = text; });
    desk.canvas.startDrawTool(ToolKind::Line);
    desk.type(QStringLiteral("0,0\n"));
    desk.move(900.0, 100.0);
    desk.type(QStringLiteral("25"));
    CHECK(shown == QStringLiteral("25")); // for the command line
    desk.type(QStringLiteral("\n"));
    CHECK(shown.isEmpty());
    CHECK(geo::isClose(desk.lastEnd().length(), 25.0));
    // A number typed before Tab is the length.
    const auto from = desk.lastEnd();
    desk.type(QStringLiteral("12\t"));
    CHECK(shown.isEmpty());
    desk.type(QStringLiteral("90\n"));
    CHECK(geo::areClose(desk.lastEnd() - from, {0.0, 12.0}, 1e-9));
}

TEST_CASE("The radius of a circle is a field alone", "[ui][pointfields]") {
    Desk desk;
    desk.canvas.startDrawTool(ToolKind::Circle);
    desk.type(QStringLiteral("0,0\n"));
    desk.move(900.0, 100.0);
    desk.type(QStringLiteral("\t1\t2,5\n")); // Tab has nowhere to go
    REQUIRE(desk.doc.entityCount() == 1);
    CHECK(geo::isClose(std::get<geo::Circle>(desk.doc.entities().back().geometry).radius, 12.5));

    desk.canvas.startDrawTool(ToolKind::Circle);
    desk.type(QStringLiteral("0,0\n_d\n30\t\n")); // the diameter, typed before Tab
    REQUIRE(desk.doc.entityCount() == 2);
    CHECK(geo::isClose(std::get<geo::Circle>(desk.doc.entities().back().geometry).radius, 15.0));
}

TEST_CASE("A polygon gets its radius and its turn", "[ui][pointfields]") {
    Desk desk;
    desk.canvas.startDrawTool(ToolKind::Polygon);
    desk.type(QStringLiteral("4\n0,0\n_i\n"));
    desk.move(900.0, 100.0);
    desk.type(QStringLiteral("\t10\t30\n"));
    REQUIRE(desk.doc.entityCount() == 1);
    const auto& square = std::get<geo::Polyline>(desk.doc.entities().back().geometry);
    CHECK(geo::areClose(square.vertices.front().position, geo::Vec2::fromPolar(10.0, geo::Angle::fromDegrees(30.0)), 1e-9));
}

TEST_CASE("The angle of a rotation is a field", "[ui][pointfields]") {
    Desk desk;
    const auto id = desk.doc.addEntity(geo::LineSegment{{0.0, 0.0}, {10.0, 0.0}});
    desk.canvas.setSelection(std::vector{id});
    desk.canvas.startDrawTool(ToolKind::Rotate);
    desk.type(QStringLiteral("0,0\n"));
    // The cursor stands across from the angle.
    const auto at = desk.canvas.worldToScreen({0.0, -20.0});
    desk.move(at.x(), at.y());
    desk.type(QStringLiteral("\t-90\n"));
    CHECK(geo::areClose(desk.lastEnd(), {0.0, -10.0}, 1e-9));
    CHECK(desk.canvas.activeDrawTool() == ToolKind::None);
}

TEST_CASE("A dragged grip has fields as well", "[ui][pointfields]") {
    Desk desk;
    const auto grab = [&](microcad::core::model::EntityId id, geo::Vec2 grip) {
        desk.canvas.setSelection(std::vector{id});
        const auto at = desk.canvas.worldToScreen(grip);
        desk.move(at.x(), at.y());
        QMouseEvent click{QEvent::MouseButtonPress, at, desk.canvas.mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
        QApplication::sendEvent(&desk.canvas, &click);
        desk.move(at.x() + 40.0, at.y() - 25.0);
    };
    SECTION("of a line: from its other end") {
        const auto id = desk.doc.addEntity(geo::LineSegment{{10.0, 10.0}, {60.0, 10.0}});
        grab(id, {60.0, 10.0});
        desk.type(QStringLiteral("\t80\t90\n"));
        CHECK(geo::areClose(desk.lastEnd(), {10.0, 90.0}, 1e-9));
        desk.undo.undo(desk.doc);
        CHECK(geo::areClose(desk.lastEnd(), {60.0, 10.0}, 1e-9));
    }
    SECTION("of a polyline: from the vertex before") {
        geo::Polyline line;
        line.vertices = {{{0.0, 0.0}}, {{50.0, 0.0}}, {{50.0, 40.0}}};
        const auto id = desk.doc.addEntity(line);
        grab(id, {50.0, 40.0});
        desk.type(QStringLiteral("\t25\t0\n"));
        const auto& moved = std::get<geo::Polyline>(desk.doc.findEntity(id)->geometry);
        CHECK(geo::areClose(moved.vertices[2].position, {75.0, 0.0}, 1e-9));
    }
    SECTION("of a circle: its radius") {
        const auto id = desk.doc.addEntity(geo::Circle{{0.0, 0.0}, 30.0});
        grab(id, {30.0, 0.0});
        desk.type(QStringLiteral("\t45\n"));
        CHECK(geo::isClose(std::get<geo::Circle>(desk.doc.findEntity(id)->geometry).radius, 45.0));
    }
    SECTION("otherwise by how much it goes; Esc closes the fields first") {
        const auto id = desk.doc.addEntity(geo::LineSegment{{10.0, 10.0}, {60.0, 10.0}});
        grab(id, {35.0, 10.0});
        desk.type(QStringLiteral("\t5"));
        QKeyEvent escape{QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier};
        QApplication::sendEvent(&desk.canvas, &escape);
        desk.type(QStringLiteral("\t20\t90\n"));
        CHECK(geo::areClose(desk.lastEnd(), {60.0, 30.0}, 1e-9));
    }
}

TEST_CASE("The factor of a scaling is a field", "[ui][pointfields]") {
    Desk desk;
    const auto id = desk.doc.addEntity(geo::LineSegment{{0.0, 0.0}, {10.0, 0.0}});
    desk.canvas.setSelection(std::vector{id});
    desk.canvas.startDrawTool(ToolKind::Scale);
    desk.type(QStringLiteral("0,0\n"));
    const auto at = desk.canvas.worldToScreen({30.0, 20.0});
    desk.move(at.x(), at.y());
    desk.type(QStringLiteral("\t0,001\n"));
    CHECK(geo::areClose(desk.lastEnd(), {0.01, 0.0}, 1e-12));
    CHECK(desk.canvas.activeDrawTool() == ToolKind::None);
}
