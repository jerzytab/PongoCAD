#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/GradientDialog.hpp>
#include <pongocad/ui/HatchDialog.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QCheckBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QImage>
#include <QKeyEvent>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QResizeEvent>
#include <QString>

#include <vector>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
using pongocad::tools::ToolKind;

namespace {

struct View {
    model::Document doc;
    pongocad::core::commands::UndoStack undo;
    pongocad::ui::CanvasWidget canvas;

    View() {
        canvas.setDocumentAndUndoStack(&doc, &undo);
        canvas.resize(400, 300);
        QResizeEvent resize{QSize{400, 300}, QSize{}};
        QCoreApplication::sendEvent(&canvas, &resize);
    }
    QColor pixelAt(const geo::Vec2& world) {
        QImage image{400, 300, QImage::Format_ARGB32_Premultiplied};
        canvas.render(&image);
        return image.pixelColor(canvas.worldToScreen(world).toPoint());
    }
    bool submit(const char* input) { return canvas.submitToolInput(QString::fromUtf8(input)); }
    /// What a click in the drawing selects.
    std::vector<model::EntityId> clicked(const geo::Vec2& world) {
        canvas.clearSelection();
        const QPointF at = canvas.worldToScreen(world);
        QMouseEvent press{QEvent::MouseButtonPress, at, at, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
        QMouseEvent release{QEvent::MouseButtonRelease, at, at, Qt::LeftButton, Qt::NoButton, Qt::NoModifier};
        QCoreApplication::sendEvent(&canvas, &press);
        QCoreApplication::sendEvent(&canvas, &release);
        const auto ids = canvas.selectedEntityIds();
        return {ids.begin(), ids.end()};
    }
};

} // namespace

TEST_CASE("Hatch command and dialog", "[ui][hatch]") {
    const pongocad::ui::MainWindow window;
    CHECK(window.isCommandAvailable(QStringLiteral("KRESKUJ")));
    CHECK(window.isCommandAvailable(QStringLiteral("KRE")));
    CHECK(window.isCommandAvailable(QStringLiteral("GRADIENT")));

    pongocad::tools::ToolSettings settings;
    settings.hatchPattern = "ANSI37";
    settings.offsetDistance = 7.0;
    pongocad::ui::HatchDialog dialog{settings};
    CHECK(dialog.settings().hatchPattern == "ANSI37");
    dialog.findChild<QListWidget*>()->setCurrentRow(0);
    dialog.findChild<QDoubleSpinBox*>(QStringLiteral("hatchScale"))->setValue(2.5);
    CHECK(dialog.settings().hatchPattern == "ANSI31");
    CHECK(dialog.settings().hatchScale == 2.5);
    CHECK(dialog.settings().offsetDistance == 7.0);
}

TEST_CASE("Hatching through the real canvas", "[ui][hatch]") {
    View v;
    v.doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {100, 60}));
    v.doc.addEntity(geo::Circle{{50, 30}, 15});
    v.canvas.zoomExtents();
    const QColor empty = v.pixelAt({52, 31});

    v.canvas.toolSettings().hatchPattern = "SOLID";
    v.canvas.startDrawTool(ToolKind::Hatch);
    CHECK(v.submit("10,10"));
    REQUIRE(v.doc.entityCount() == 3);
    QKeyEvent enter{QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier};
    v.canvas.handleDynamicKeyPress(&enter);
    CHECK(v.canvas.activeDrawTool() == ToolKind::None);
    CHECK(v.pixelAt({10, 13}) != empty);
    CHECK(v.pixelAt({52, 31}) == empty); // the hole stays empty

    // The outline can be picked through a solid hatch, the hatch elsewhere.
    CHECK(v.clicked({30, 0}) == std::vector{v.doc.entities()[0].id});
    CHECK(v.clicked({20, 30}) == std::vector{v.doc.entities()[2].id});
    CHECK(v.clicked({52, 31}).empty());

    v.canvas.selectAll();
    v.canvas.startDrawTool(ToolKind::Hatch); // the outlines of the selection
    CHECK(v.doc.entityCount() == 4);
}

TEST_CASE("Gradient dialog", "[ui][hatch][gradient]") {
    pongocad::tools::ToolSettings settings;
    settings.gradient = {geo::GradientShape::Spherical, {1, 2, 3}, {4, 5, 6}, false};
    settings.gradientRotation = 30.0;
    settings.hatchRotation = 5.0;
    pongocad::ui::GradientDialog dialog{settings};
    CHECK(dialog.settings().gradient == settings.gradient);
    CHECK(dialog.settings().gradientRotation == 30.0);
    dialog.findChild<QListWidget*>()->setCurrentRow(1);
    dialog.findChild<QCheckBox*>()->setChecked(true);
    dialog.findChild<QPushButton*>(QStringLiteral("gradientSwap"))->click();
    CHECK(dialog.settings().gradient == geo::HatchGradient{geo::GradientShape::Cylinder, {4, 5, 6}, {1, 2, 3}, true});
    CHECK(dialog.settings().hatchRotation == 5.0);
}

TEST_CASE("A gradient on the real canvas", "[ui][hatch][gradient]") {
    View v;
    v.doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {100, 60}));
    v.doc.addEntity(geo::Circle{{50, 30}, 15});
    v.canvas.zoomExtents();
    const QColor empty = v.pixelAt({52, 31});
    v.canvas.toolSettings().gradient = {geo::GradientShape::Linear, {250, 0, 0}, {0, 0, 250}, true};
    v.canvas.startDrawTool(ToolKind::Gradient);
    CHECK(v.submit("10,10"));
    QKeyEvent enter{QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier};
    v.canvas.handleDynamicKeyPress(&enter);
    REQUIRE(v.doc.entityCount() == 3);
    const QColor left = v.pixelAt({6, 13});
    const QColor right = v.pixelAt({94, 13});
    CHECK(left.red() > 200);
    CHECK(left.blue() < 50);
    CHECK(right.blue() > 200);
    CHECK(right.red() < 50);
    CHECK(v.pixelAt({52, 31}) == empty); // the hole stays empty
    CHECK(v.clicked({20, 30}) == std::vector{v.doc.entities()[2].id});
}
