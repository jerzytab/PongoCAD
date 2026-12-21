#include <opencad2d/core/commands/Command.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/core/model/Block.hpp>
#include <opencad2d/ui/CanvasWidget.hpp>
#include <opencad2d/ui/InsertBlockDialog.hpp>
#include <opencad2d/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QCheckBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QImage>
#include <QKeyEvent>
#include <QListWidget>
#include <QMouseEvent>
#include <QPixmap>
#include <QResizeEvent>
#include <QString>

#include <array>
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

TEST_CASE("Block commands and the insert dialog", "[ui][block]") {
    const opencad2d::ui::MainWindow window;
    CHECK(window.isCommandAvailable(QStringLiteral("BLOK")));
    CHECK(window.isCommandAvailable(QStringLiteral("I")));

    const std::array blocks{model::makeBlock("Zawór", {}, {}), model::makeBlock("*U1", {}, {}), model::makeBlock("Drzwi", {}, {})};
    opencad2d::tools::ToolSettings settings;
    settings.insertBlock = "Zawór";
    settings.offsetDistance = 7.0;
    const auto preview = [](const model::BlockPtr&, const QSize& size) { return QPixmap{size}; };
    opencad2d::ui::InsertBlockDialog dialog{blocks, settings, preview};
    auto* list = dialog.findChild<QListWidget*>();
    CHECK(list->count() == 2);
    CHECK(dialog.settings().insertBlock == "Zawór");
    list->setCurrentRow(0);
    dialog.findChild<QDoubleSpinBox*>(QStringLiteral("insertScaleX"))->setValue(2.0);
    CHECK(dialog.settings().insertBlock == "Drzwi");
    CHECK(dialog.settings().insertScaleY == 2.0); // uniform
    dialog.findChild<QCheckBox*>()->setChecked(false);
    dialog.findChild<QDoubleSpinBox*>(QStringLiteral("insertScaleY"))->setValue(-1.0);
    CHECK(dialog.settings().insertScaleX == 2.0);
    CHECK(dialog.settings().insertScaleY == -1.0);
    CHECK(dialog.settings().offsetDistance == 7.0);
}

TEST_CASE("Making, inserting and exploding a block through the real canvas", "[ui][block]") {
    View v;
    const auto red = v.doc.addLayer("Czerwona", model::ColorRgb{255, 0, 0});
    const auto plate = v.doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {40, 40}));
    geo::Hatch fill;
    fill.pattern = *geo::findHatchPattern("SOLID");
    fill.loops = {geo::Polyline::makeRectangle({5, 5}, {35, 35})};
    const auto filled = v.doc.addEntity(fill);
    v.canvas.setSelection(std::array{plate, filled});
    v.canvas.startDrawTool(ToolKind::MakeBlock);
    CHECK(v.submit("Płytka"));
    CHECK(v.submit("0,0"));
    REQUIRE(v.doc.entityCount() == 1);

    v.doc.setActiveLayerId(red);
    v.canvas.startDrawTool(ToolKind::InsertBlock);
    CHECK(v.submit("100,0"));
    REQUIRE(v.doc.entityCount() == 2);
    v.canvas.zoomExtents();
    // The contents lie on layer "0", so the second copy is red.
    const QColor first = v.pixelAt({20, 20});
    const QColor second = v.pixelAt({120, 20});
    CHECK(first.red() <= first.green() + 10);
    CHECK(second.red() > second.green() + 40);

    // Picked by any of its parts, as a whole.
    const auto picked = v.clicked({100, 20});
    REQUIRE(picked.size() == 1);
    CHECK(picked[0] == v.doc.entities()[1].id);
    v.canvas.explodeSelection();
    REQUIRE(v.doc.entityCount() == 3);
    CHECK(geo::isClose(v.doc.entities()[1].boundingBox().max.x, 140.0));
    CHECK(v.doc.entities()[1].layerId == model::LayerId{1}); // its own layer again

    // The picture in the insert dialog shows the filled plate.
    const auto image = v.canvas.blockPreview(v.doc.findBlock("Płytka"), QSize{80, 60}, 1.0).toImage();
    CHECK(image.pixelColor(40, 30) != image.pixelColor(2, 2));
}

TEST_CASE("Parts of a block on a hidden layer are not drawn", "[ui][block]") {
    View v;
    const auto notes = v.doc.addLayer("Uwagi", model::ColorRgb{0, 255, 0});
    std::vector<model::Entity> parts(2);
    parts[0].geometry = geo::Polyline::makeRectangle({0, 0}, {40, 40});
    geo::Hatch fill;
    fill.pattern = *geo::findHatchPattern("SOLID");
    fill.loops = {geo::Polyline::makeRectangle({5, 5}, {35, 35})};
    parts[1].geometry = fill;
    parts[1].layerId = notes;
    v.doc.addEntity(model::Insert{model::makeBlock("B", {}, parts), {}, 1.0, 1.0, {}});
    v.canvas.zoomExtents();
    const QColor drawn = v.pixelAt({20, 22});
    auto layer = *v.doc.findLayer(notes);
    layer.frozen = true;
    REQUIRE(v.doc.updateLayer(layer));
    CHECK(v.pixelAt({20, 22}) != drawn);
}
