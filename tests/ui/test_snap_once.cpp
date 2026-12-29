// Snapping chosen for one point only, typed or from the menu.

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/snap/SnapEngine.hpp>
#include <pongocad/ui/CanvasWidget.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QContextMenuEvent>
#include <QMouseEvent>

namespace geo = pongocad::core::geometry;
using pongocad::core::model::Document;
using pongocad::core::snap::SnapSettings;
using pongocad::tools::ToolKind;
using pongocad::ui::CanvasWidget;

namespace {

/// One line from (0,0) to (100,0) and nothing switched on.
struct Desk {
    Document doc;
    pongocad::core::commands::UndoStack undo;
    CanvasWidget canvas;
    QString said;

    Desk() {
        doc.addEntity(geo::LineSegment{{0.0, 0.0}, {100.0, 0.0}}, pongocad::core::model::LayerId{1});
        canvas.setDocumentAndUndoStack(&doc, &undo);
        canvas.resize(1000, 700);
        canvas.setPolarTrackingEnabled(false);
        canvas.setObjectTrackingEnabled(false);
        canvas.setOsnapEnabled(false);
        QObject::connect(&canvas, &CanvasWidget::consoleMessageRequested, &canvas, [this](const QString& text) { said = text; });
    }
    void click(const geo::Vec2& world, const QPointF& beside = {}) {
        const QPointF at = canvas.worldToScreen(world) + beside;
        for (const auto type : {QEvent::MouseMove, QEvent::MouseButtonPress}) {
            QMouseEvent event{type, at, canvas.mapToGlobal(at), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, Qt::NoButton, Qt::NoModifier};
            QApplication::sendEvent(&canvas, &event);
        }
    }
    [[nodiscard]] geo::LineSegment last() const { return std::get<geo::LineSegment>(doc.entities().back().geometry); }
};

} // namespace

TEST_CASE("A typed short name snaps one point", "[ui][snap][once]") {
    Desk desk;
    desk.canvas.startDrawTool(ToolKind::Line);
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("sym")));
    CHECK(desk.canvas.activeDrawTool() == ToolKind::Line);
    desk.click({20.0, 60.0}); // nothing there: not taken
    CHECK(desk.said.contains(QStringLiteral("Nie ma tu takiego punktu")));
    desk.click({50.0, 0.0}, {4.0, -3.0});
    const QPointF beside{4.0, -3.0};
    desk.click({100.0, 0.0}, beside); // the choice is over
    REQUIRE(desk.doc.entityCount() == 2);
    CHECK(geo::areClose(desk.last().start, {50.0, 0.0}));
    CHECK_FALSE(geo::areClose(desk.last().end, {100.0, 0.0}));
    CHECK_FALSE(desk.canvas.snapSettings().osnapEnabled); // the usual ones stay
}

TEST_CASE("One point can be free of snapping, or typed", "[ui][snap][once]") {
    Desk desk;
    desk.canvas.setOsnapEnabled(true);
    desk.canvas.startDrawTool(ToolKind::Line);
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("BRA")));
    desk.click({100.0, 0.0}, {5.0, 0.0});
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("SYM")));
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("10,20")));
    REQUIRE(desk.doc.entityCount() == 2);
    CHECK_FALSE(geo::areClose(desk.last().start, {100.0, 0.0}));
    desk.click({0.0, 0.0}, {5.0, 0.0});
    CHECK(geo::areClose(desk.last().end, {0.0, 0.0})); // as usual again
}

TEST_CASE("Perpendicular needs a point to go from", "[ui][snap][once]") {
    Desk desk;
    desk.canvas.startDrawTool(ToolKind::Polyline);
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("PRO"))); // not a rectangle
    CHECK(desk.canvas.activeDrawTool() == ToolKind::Polyline);
    CHECK(desk.said.contains(QStringLiteral("od drugiego punktu")));
    desk.canvas.startDrawTool(ToolKind::Line);
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("30,40")));
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("PRO")));
    desk.click({30.0, 0.0}, {3.0, 2.0});
    REQUIRE(desk.doc.entityCount() == 2);
    CHECK(geo::areClose(desk.last().end, {30.0, 0.0}, 1e-9));
}

TEST_CASE("Shift and the right button ask for the menu of points", "[ui][snap][once]") {
    Desk desk;
    int asked = 0;
    QObject::connect(&desk.canvas, &CanvasWidget::snapMenuRequested, &desk.canvas, [&] { ++asked; });
    const auto rightClick = [&](Qt::KeyboardModifiers keys) {
        const QPoint at{300, 300};
        QContextMenuEvent event{QContextMenuEvent::Mouse, at, desk.canvas.mapToGlobal(at), keys};
        QApplication::sendEvent(&desk.canvas, &event);
    };
    rightClick(Qt::ShiftModifier);
    CHECK(asked == 0); // no point is asked for
    desk.canvas.startDrawTool(ToolKind::Line);
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("0,50")));
    rightClick(Qt::ShiftModifier);
    CHECK(asked == 1);
    CHECK(desk.canvas.activeDrawTool() == ToolKind::Line);
    desk.canvas.snapOnce(&SnapSettings::endpoint);
    desk.click({100.0, 0.0}, {4.0, 4.0});
    CHECK(geo::areClose(desk.last().end, {100.0, 0.0}));
    rightClick(Qt::NoModifier); // ends the line as before
    CHECK(asked == 1);
    CHECK(desk.canvas.activeDrawTool() == ToolKind::None);
}

TEST_CASE("Extension and a dragged grip take one kind of points too", "[ui][snap][once]") {
    Desk desk;
    desk.canvas.startDrawTool(ToolKind::Line);
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("0,50")));
    desk.canvas.snapOnce(&SnapSettings::extension);
    desk.canvas.acquireTrackingPoint({100.0, 0.0}); // as after resting on it
    desk.click({130.0, 0.0}, {0.0, 5.0});
    REQUIRE(desk.doc.entityCount() == 2);
    CHECK(geo::isClose(desk.last().end.y, 0.0, 1e-9));
    CHECK(desk.last().end.x > 120.0);
    desk.canvas.cancelActiveTool();

    const auto drawn = desk.doc.entities().back().id;
    desk.canvas.setSelection(std::vector{drawn});
    desk.click({0.0, 50.0}); // its grip
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("SYM")));
    desk.click({50.0, 0.0}, {4.0, 4.0});
    CHECK(geo::areClose(desk.last().start, {50.0, 0.0}));
    CHECK_FALSE(desk.canvas.submitToolInput(QStringLiteral("SYM"))); // no point is asked for
}

TEST_CASE("A line is drawn tangent to two circles", "[ui][snap][once]") {
    Desk desk;
    const auto layer = desk.doc.activeLayerId();
    desk.doc.addEntity(geo::Circle{{0.0, 60.0}, 20.0}, layer);
    desk.doc.addEntity(geo::Circle{{100.0, 60.0}, 20.0}, layer);
    desk.canvas.startDrawTool(ToolKind::Line);
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("STY")));
    desk.click({50.0, 0.0}); // a straight line cannot be touched so
    CHECK(desk.said.contains(QStringLiteral("Nie ma tu takiego punktu")));
    desk.click({10.0, 60.0 + 17.32});
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("STY")));
    desk.click({90.0, 60.0 + 17.32});
    REQUIRE(desk.doc.entityCount() == 4);
    CHECK(geo::areClose(desk.last().start, {0.0, 80.0}, 1e-9));
    CHECK(geo::areClose(desk.last().end, {100.0, 80.0}, 1e-9));
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("100,120"))); // goes on as usual
    CHECK(geo::areClose(desk.last().start, {100.0, 80.0}, 1e-9));

    // Taken back before the second end is known, and typed ends.
    desk.canvas.startDrawTool(ToolKind::Line);
    desk.canvas.snapOnce(&SnapSettings::perpendicular);
    desk.click({40.0, 0.0});
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("C")));
    desk.canvas.snapOnce(&SnapSettings::perpendicular);
    desk.click({40.0, 0.0});
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("70,30")));
    CHECK(geo::areClose(desk.last().start, {70.0, 0.0}, 1e-9));
    CHECK(geo::areClose(desk.last().end, {70.0, 30.0}, 1e-9));
}

TEST_CASE("A circle tangent to objects takes only objects", "[ui][snap][once]") {
    Desk desk;
    desk.doc.addEntity(geo::LineSegment{{0.0, 0.0}, {0.0, 75.0}}, desk.doc.activeLayerId());
    desk.canvas.startDrawTool(ToolKind::Circle);
    desk.canvas.toolSettings().circleWay = pongocad::tools::CircleWay::TwoTangents;
    desk.canvas.startDrawTool(ToolKind::Circle);
    desk.click({60.0, 60.0});
    CHECK(desk.said.contains(QStringLiteral("Nie ma tu linii")));
    desk.click({30.0, 0.0});
    desk.click({0.0, 30.0});
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("20")));
    REQUIRE(desk.doc.entityCount() == 3);
    CHECK(geo::areClose(std::get<geo::Circle>(desk.doc.entities().back().geometry).center, {20.0, 20.0}, 1e-9));
}

TEST_CASE("Undo in the middle of a line goes back by one point", "[ui][undo]") {
    Desk desk;
    desk.canvas.startDrawTool(ToolKind::Line);
    CHECK_FALSE(desk.canvas.undoInCommand()); // no point yet: the drawing is undone
    for (const geo::Vec2 at : {geo::Vec2{0.0, 50.0}, geo::Vec2{40.0, 50.0}, geo::Vec2{40.0, 90.0}}) {
        desk.click(at);
    }
    REQUIRE(desk.doc.entityCount() == 3);
    CHECK(desk.canvas.undoInCommand());
    CHECK(desk.doc.entityCount() == 2);
    CHECK(desk.canvas.activeDrawTool() == ToolKind::Line);
    desk.click({80.0, 50.0});
    REQUIRE(desk.doc.entityCount() == 3);
    CHECK(desk.last().start.distanceTo({40.0, 50.0}) < 1.0);
    CHECK(desk.last().end.distanceTo({80.0, 50.0}) < 1.0);
}

TEST_CASE("Tangent switched on works for both ends of a line", "[ui][snap][tangent]") {
    Desk desk;
    desk.doc.addEntity(geo::Circle{{0.0, 150.0}, 40.0}, pongocad::core::model::LayerId{1});
    desk.doc.addEntity(geo::Circle{{200.0, 150.0}, 40.0}, pongocad::core::model::LayerId{1});
    SnapSettings only{};
    only.endpoint = only.midpoint = only.center = only.intersection = false;
    only.tangent = only.osnapEnabled = true;
    desk.canvas.setSnapSettings(only);
    desk.canvas.startDrawTool(ToolKind::Line);
    desk.click({28.284, 178.284});
    desk.click({171.716, 178.284});
    REQUIRE(desk.doc.entityCount() == 4);
    CHECK(geo::areClose(desk.last().start, {0.0, 190.0}, 1e-6));
    CHECK(geo::areClose(desk.last().end, {200.0, 190.0}, 1e-6));
}

TEST_CASE("Dragging in TRIM removes what it crosses, a click one part", "[ui][trim]") {
    Desk desk;
    const pongocad::core::model::LayerId layer{1};
    desk.doc.addEntity(geo::LineSegment{{0.0, 20.0}, {100.0, 20.0}}, layer);
    desk.doc.addEntity(geo::LineSegment{{50.0, -40.0}, {50.0, 60.0}}, layer);
    const auto mouse = [&](QEvent::Type type, const geo::Vec2& world) {
        const QPointF at = desk.canvas.worldToScreen(world);
        const auto button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const auto held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event{type, at, desk.canvas.mapToGlobal(at), button, held, Qt::NoModifier};
        QApplication::sendEvent(&desk.canvas, &event);
    };
    const auto end = [&](std::size_t i) { return std::get<geo::LineSegment>(desk.doc.entities()[i].geometry).end.x; };
    desk.canvas.startDrawTool(ToolKind::Trim);

    mouse(QEvent::MouseButtonPress, {80.0, 40.0});
    mouse(QEvent::MouseMove, {80.0, 10.0});
    mouse(QEvent::MouseMove, {80.0, -20.0});
    (void)desk.canvas.grab();
    CHECK(end(0) == 100.0); // not before the button is let go
    SECTION("let go") {
        mouse(QEvent::MouseButtonRelease, {80.0, -20.0});
        CHECK(geo::isClose(end(0), 50.0));
        CHECK(geo::isClose(end(1), 50.0));
        CHECK(desk.canvas.activeDrawTool() == ToolKind::Trim);
        desk.undo.undo(desk.doc);
        CHECK(end(1) == 100.0);
    }
    SECTION("given up") {
        desk.canvas.cancelActiveTool();
        mouse(QEvent::MouseButtonRelease, {80.0, -20.0});
        CHECK(end(0) == 100.0);
        CHECK(desk.canvas.activeDrawTool() == ToolKind::Trim);
        mouse(QEvent::MouseButtonPress, {80.0, 0.0});
        mouse(QEvent::MouseButtonRelease, {80.0, 0.0});
        CHECK(geo::isClose(end(0), 50.0));
        CHECK(end(1) == 100.0);
    }
}

TEST_CASE("TRIM fades the part that a click takes away", "[ui][trim]") {
    Desk desk;
    desk.doc.addEntity(geo::LineSegment{{50.0, -40.0}, {50.0, 40.0}}, pongocad::core::model::LayerId{1});
    desk.canvas.setGridVisible(false);
    (void)desk.canvas.grab(); // a widget that is not shown gets its size only now
    desk.canvas.startDrawTool(ToolKind::Trim);
    const auto strength = [&](const QImage& picture, const geo::Vec2& at) { // how far the line is from the background
        const QPoint p = desk.canvas.worldToScreen(at).toPoint();
        int out = 0;
        for (int y = -2; y <= 2; ++y) {
            out = std::max(out, std::abs(qGray(picture.pixel(p + QPoint{0, y})) - qGray(picture.pixel(p + QPoint{0, 12}))));
        }
        return out;
    };
    const QPointF at = desk.canvas.worldToScreen({80.0, 0.0}) + QPointF{0.0, 4.0}; // the crosshair is beside the line
    QMouseEvent move{QEvent::MouseMove, at, desk.canvas.mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier};
    QApplication::sendEvent(&desk.canvas, &move);
    const auto shown = desk.canvas.grab().toImage();
    CHECK(strength(shown, {60.0, 0.0}) * 2 < strength(shown, {30.0, 0.0}));
    CHECK(desk.doc.entityCount() == 2);
}
