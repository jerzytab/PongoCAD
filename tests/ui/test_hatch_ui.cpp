#include <opencad2d/core/commands/Command.hpp>
#include <opencad2d/core/geometry/Hatch.hpp>
#include <opencad2d/ui/CanvasWidget.hpp>
#include <opencad2d/ui/HatchDialog.hpp>
#include <opencad2d/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QImage>
#include <QKeyEvent>
#include <QListWidget>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QString>

#include <vector>

namespace geo = opencad2d::core::geometry;
namespace model = opencad2d::core::model;
using opencad2d::tools::ToolKind;

namespace {

struct View {
    model::Document doc;
    opencad2d::core::commands::UndoStack undo;
    opencad2d::ui::CanvasWidget canvas;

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
    const opencad2d::ui::MainWindow window;
    CHECK(window.isCommandAvailable(QStringLiteral("KRESKUJ")));
    CHECK(window.isCommandAvailable(QStringLiteral("H")));
    CHECK_FALSE(window.isCommandAvailable(QStringLiteral("GRADIENT")));

    opencad2d::tools::ToolSettings settings;
    settings.hatchPattern = "ANSI37";
    settings.offsetDistance = 7.0;
    opencad2d::ui::HatchDialog dialog{settings};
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
