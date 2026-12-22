#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Region.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/InsertBlockDialog.hpp>
#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/MakeBlockDialog.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QResizeEvent>
#include <QString>
#include <QTimer>

#include <array>
#include <vector>

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
using microcad::tools::ToolKind;

namespace {

struct View {
    model::Document doc;
    microcad::core::commands::UndoStack undo;
    microcad::ui::CanvasWidget canvas;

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
    const microcad::ui::MainWindow window;
    CHECK(window.isCommandAvailable(QStringLiteral("BLOK")));
    CHECK(window.isCommandAvailable(QStringLiteral("I")));

    const std::array blocks{model::makeBlock("Zawór", {}, {}), model::makeBlock("*U1", {}, {}), model::makeBlock("Drzwi", {}, {})};
    microcad::tools::ToolSettings settings;
    settings.insertBlock = "Zawór";
    settings.offsetDistance = 7.0;
    const auto preview = [](const model::BlockPtr&, const QSize& size) { return QPixmap{size}; };
    microcad::ui::InsertBlockDialog dialog{blocks, settings, preview};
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
    microcad::core::commands::BlockRequest request;
    request.name = "Płytka";
    request.objects = {plate, filled};
    auto change = microcad::core::commands::makeBlockCommand(v.doc, request);
    REQUIRE(change);
    v.undo.executeAndPush(std::move(*change), v.doc);
    v.canvas.toolSettings().insertBlock = "Płytka";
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
    // The hatch comes first: it is drawn under the plate.
    CHECK(geo::isClose(v.doc.entities()[1].boundingBox().max.x, 135.0));
    CHECK(geo::isClose(v.doc.entities()[2].boundingBox().max.x, 140.0));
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

TEST_CASE("Attributes from the definition to a changed value", "[ui][block][attribute]") {
    { // it takes the keys of the whole program while it exists
        const microcad::ui::MainWindow window;
        CHECK(window.isCommandAvailable(QStringLiteral("DEFATR")));
        CHECK(window.isCommandAvailable(QStringLiteral("ATT")));
    }

    View view;
    const auto type = [&](const char* text) {
        for (const QChar c : QString::fromUtf8(text)) {
            QKeyEvent key{QEvent::KeyPress, c == u'\n' ? Qt::Key_Return : 0, Qt::NoModifier, c == u'\n' ? QString{} : QString{c}};
            QCoreApplication::sendEvent(&view.canvas, &key);
        }
    };
    view.canvas.startDrawTool(ToolKind::DefineAttribute);
    type("NUMER\nNumer pokoju\n\n");
    REQUIRE(view.submit("0,0"));
    REQUIRE(view.submit("10"));
    REQUIRE(view.submit("0"));
    REQUIRE(view.doc.entityCount() == 1);
    CHECK(std::get<geo::Text>(view.doc.entities()[0].geometry).attribute->prompt == "Numer pokoju");

    REQUIRE(view.doc.defineBlock(model::makeBlock("Pokój", {}, {view.doc.entities()[0]})));
    view.canvas.toolSettings().insertBlock = "Pokój";
    view.canvas.startDrawTool(ToolKind::InsertBlock);
    REQUIRE(view.submit("50,0"));
    CHECK(view.doc.entityCount() == 1); // waits for the value
    type("12 ł\n");
    REQUIRE(view.doc.entityCount() == 2);
    const auto parts = model::partsOf(view.doc.entities()[1]);
    REQUIRE(parts.size() == 1);
    CHECK(std::get<geo::Text>(parts[0].geometry).content == "12 ł");
}

TEST_CASE("What to take away from a region is chosen with a window", "[ui][region]") {
    View view;
    const auto plate = view.doc.addEntity(geo::Polyline::makeRectangle({-40, -20}, {40, 20}));
    view.doc.addEntity(geo::Circle{{-15, 0}, 5});
    view.doc.addEntity(geo::Circle{{15, 0}, 5});
    view.canvas.startDrawTool(ToolKind::SubtractRegions);
    REQUIRE(view.clicked({-40, 5}).size() == 1);
    view.canvas.finishActiveTool();
    CHECK(view.canvas.selectedEntityIds().empty());
    (void)view.clicked({-30, -10}); // from corner to corner of a window
    const QPointF at = view.canvas.worldToScreen({30, 10});
    QMouseEvent press{QEvent::MouseButtonPress, at, at, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
    QCoreApplication::sendEvent(&view.canvas, &press);
    CHECK(view.canvas.selectedEntityIds().size() == 2);
    view.canvas.finishActiveTool();
    REQUIRE(view.doc.entityCount() == 1);
    const auto* region = std::get_if<geo::Region>(&view.doc.findEntity(plate)->geometry);
    REQUIRE(region != nullptr);
    CHECK(region->loops.size() == 3);

}

namespace {

QPixmap noPicture(const model::BlockPtr&, const QSize& size) {
    return QPixmap{size};
}

} // namespace

TEST_CASE("Definicja bloku takes everything that BLOK needs", "[ui][block]") {
    using microcad::ui::MakeBlockDialog;
    model::Document doc;
    REQUIRE(doc.defineBlock(model::makeBlock("Drzwi", {}, {}, {.description = "Lewe", .insertUnit = 5, .explodable = false})));
    microcad::ui::BlockForm start;
    start.request.objects = {doc.addEntity(geo::Circle{{0, 0}, 1.0}), doc.addEntity(model::SheetView{})};
    start.request.base = {1.0 / 3.0, 2.0};
    start.request.traits.insertUnit = 4;
    MakeBlockDialog dialog{doc, start, noPicture, false};
    auto* name = dialog.findChild<QComboBox*>(QStringLiteral("blockName"));
    auto* problem = dialog.findChild<QLabel*>(QStringLiteral("blockProblem"));
    const auto check = [&](const char* which) { return dialog.findChild<QCheckBox*>(QString::fromLatin1(which)); };

    CHECK(dialog.form().request.objects.size() == 1); // without the view
    CHECK_FALSE(problem->text().isEmpty());
    name->setEditText(QStringLiteral("a/b"));
    CHECK_FALSE(problem->text().isEmpty());
    name->setEditText(QStringLiteral("  Okno "));
    CHECK(problem->text().isEmpty());

    dialog.findChild<QRadioButton*>(QStringLiteral("blockKeep"))->setChecked(true);
    check("blockUniform")->setChecked(true);
    dialog.findChild<QPlainTextEdit*>(QStringLiteral("blockDescription"))->setPlainText(QStringLiteral("Dwa\nwiersze"));
    dialog.findChild<QDoubleSpinBox*>(QStringLiteral("blockBaseY"))->setValue(7.0);
    const auto request = dialog.form().request;
    CHECK(request.name == "Okno");
    CHECK(request.base.x == 1.0 / 3.0); // more digits than shown
    CHECK(request.base.y == 7.0);
    CHECK(request.afterwards == microcad::core::commands::BlockRequest::Objects::Keep);
    CHECK(request.traits == model::BlockTraits{"Dwa\nwiersze", 4, true, true});

    // What is left to the drawing is not asked for here.
    check("blockPickBase")->setChecked(true);
    CHECK_FALSE(dialog.findChild<QDoubleSpinBox*>(QStringLiteral("blockBaseX"))->isEnabled());
    CHECK(dialog.form().pickBase);

    // Changing a block starts from what it is and asks first.
    name->setCurrentIndex(name->findText(QStringLiteral("Drzwi")));
    emit name->textActivated(QStringLiteral("Drzwi"));
    CHECK(dialog.form().request.traits == model::BlockTraits{"Lewe", 5, false, false});
    const auto answer = [&](QMessageBox::StandardButton which) {
        QTimer::singleShot(0, &dialog, [which] {
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                box->button(which)->click();
            }
        });
        dialog.accept();
    };
    answer(QMessageBox::No);
    CHECK(dialog.result() == QDialog::Rejected);
    answer(QMessageBox::Yes);
    CHECK(dialog.result() == QDialog::Accepted);
}

TEST_CASE("BLOK goes from its window to the drawing and back", "[ui][block]") {
    using microcad::ui::MakeBlockDialog;
    microcad::ui::MainWindow window;
    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, QStringLiteral("NOWY")));
    auto* canvas = window.findChild<microcad::ui::CanvasWidget*>();
    REQUIRE(canvas != nullptr);
    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, QStringLiteral("LINIA")));
    canvas->submitToolInput(QStringLiteral("0,0"));
    canvas->submitToolInput(QStringLiteral("100,0"));
    canvas->cancelActiveTool();
    REQUIRE(canvas->activeDrawTool() == ToolKind::None);
    canvas->selectAll();
    REQUIRE(canvas->selectedEntityIds().size() == 1);

    // Does `act` in the dialog that opens next.
    int shown = 0;
    const auto inDialog = [&](auto act) {
        QTimer::singleShot(0, canvas, [&shown, act] {
            auto* dialog = qobject_cast<MakeBlockDialog*>(QApplication::activeModalWidget());
            REQUIRE(dialog != nullptr);
            ++shown;
            act(*dialog);
        });
    };
    inDialog([](MakeBlockDialog& dialog) {
        dialog.findChild<QComboBox*>(QStringLiteral("blockName"))->setEditText(QStringLiteral("Kreska"));
        dialog.findChild<QPushButton*>(QStringLiteral("blockPickPoint"))->click();
    });
    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, QStringLiteral("BLOK")));
    REQUIRE(shown == 1);
    CHECK(canvas->activeDrawTool() == ToolKind::PickPoint);
    CHECK(canvas->submitToolInput(QStringLiteral("100,0")));

    inDialog([](MakeBlockDialog& dialog) {
        CHECK(dialog.form().request.name == "Kreska");
        CHECK(geo::areClose(dialog.form().request.base, {100.0, 0.0}));
        dialog.findChild<QCheckBox*>(QStringLiteral("blockPickBase"))->setChecked(true);
        dialog.accept();
    });
    for (int i = 0; i < 20 && shown < 2; ++i) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    REQUIRE(shown == 2);
    // The point is asked for after OK this time.
    CHECK(canvas->activeDrawTool() == ToolKind::PickPoint);
    CHECK(canvas->submitToolInput(QStringLiteral("50,0")));
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    canvas->selectAll();
    REQUIRE(canvas->selectedEntityIds().size() == 1);
    CHECK(canvas->toolSettings().insertBlock == "Kreska");
}
