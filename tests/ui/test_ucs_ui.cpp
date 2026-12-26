// UCS on the canvas: Ortho, polar tracking, the fields of Tab, typing and files.

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/NamedUcsDialog.hpp>
#include <pongocad/ui/PropertiesPanel.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QComboBox>
#include <QImage>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QTableWidget>
#include <QToolBar>

#include <filesystem>
#include <cmath>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
using pongocad::tools::ToolKind;
using pongocad::ui::CanvasWidget;

namespace {

struct Desk {
    model::Document doc;
    pongocad::core::commands::UndoStack undo;
    CanvasWidget canvas;

    explicit Desk(double degrees) {
        doc.setUcsState({{{20, 10}, geo::Angle::fromDegrees(degrees)}, {}, {}});
        canvas.setDocumentAndUndoStack(&doc, &undo);
        canvas.resize(1000, 700);
        canvas.setPolarTrackingEnabled(false);
    }
    void mouse(QEvent::Type type, const QPointF& at, Qt::MouseButton button) {
        QMouseEvent event{type, at, canvas.mapToGlobal(at), button, button, Qt::NoModifier};
        QApplication::sendEvent(&canvas, &event);
    }
    void move(double x, double y) { mouse(QEvent::MouseMove, {x, y}, Qt::NoButton); }
    void click(double x, double y) {
        move(x, y);
        mouse(QEvent::MouseButtonPress, {x, y}, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, {x, y}, Qt::LeftButton);
    }
    void type(const QString& letters) {
        for (const QChar c : letters) {
            const int key = c == QLatin1Char{'\t'} ? static_cast<int>(Qt::Key_Tab)
                : c == QLatin1Char{'\n'}           ? static_cast<int>(Qt::Key_Return)
                                                   : static_cast<int>(c.toUpper().unicode());
            QKeyEvent event{QEvent::KeyPress, key, Qt::NoModifier, QString{c}};
            QApplication::sendEvent(&canvas, &event);
        }
    }
    /// The last line, in the UCS.
    [[nodiscard]] geo::Vec2 lastDelta() const {
        REQUIRE(doc.entityCount() > 0);
        const auto& line = std::get<geo::LineSegment>(doc.entities().back().geometry);
        return doc.ucs().directionFromWorld(line.end - line.start);
    }
};

} // namespace

TEST_CASE("Ortho and polar tracking follow the UCS", "[ui][ucs]") {
    Desk desk{30.0};
    desk.canvas.startDrawTool(ToolKind::Line);
    desk.type(QStringLiteral("0,0\n"));
    SECTION("ortho") {
        desk.canvas.setOrthoEnabled(true);
        desk.click(800.0, 250.0);
        const auto delta = desk.lastDelta();
        CHECK((std::abs(delta.x) < 1e-9) != (std::abs(delta.y) < 1e-9));
    }
    SECTION("polar") {
        desk.canvas.setPolarTrackingEnabled(true);
        desk.canvas.setPolarStepDegrees(90.0);
        const auto target = desk.canvas.worldToScreen(desk.doc.ucs().toWorld({80.0, 0.5}));
        desk.click(target.x(), target.y());
        CHECK(std::abs(desk.lastDelta().y) < 1e-9);
    }
}

TEST_CASE("Fields of Tab and a typed star follow the UCS", "[ui][ucs]") {
    Desk desk{30.0};
    SECTION("length and angle") {
        desk.canvas.startDrawTool(ToolKind::Line);
        desk.type(QStringLiteral("0,0\n"));
        desk.move(900.0, 100.0);
        desk.type(QStringLiteral("\t100\t90\n"));
        CHECK(geo::areClose(desk.lastDelta(), {0.0, 100.0}, 1e-9));
    }
    SECTION("width and height") {
        desk.canvas.startDrawTool(ToolKind::Rectangle);
        desk.type(QStringLiteral("0,0\n"));
        const auto target = desk.canvas.worldToScreen(desk.doc.ucs().toWorld({30.0, 20.0}));
        desk.move(target.x(), target.y());
        desk.type(QStringLiteral("\t100\t50\n"));
        REQUIRE(desk.doc.entityCount() == 1);
        const auto& outline = std::get<geo::Polyline>(desk.doc.entities()[0].geometry);
        CHECK(geo::areClose(desk.doc.ucs().fromWorld(outline.vertices[2].position), {100.0, 50.0}, 1e-9));
    }
    SECTION("world point") {
        desk.canvas.startDrawTool(ToolKind::Line);
        desk.type(QStringLiteral("*3,4\n*5,4\n"));
        CHECK(geo::areClose(std::get<geo::LineSegment>(desk.doc.entities().back().geometry).start, {3.0, 4.0}, 1e-9));
    }
}

TEST_CASE("The grid turns with the UCS", "[ui][ucs]") {
    Desk world{0.0};
    Desk turned{30.0};
    CHECK(world.canvas.grab().toImage() != turned.canvas.grab().toImage());
}

TEST_CASE("The UCS is saved in the drawing", "[ui][ucs]") {
    namespace native = pongocad::io::native;
    model::Document doc;
    CHECK_FALSE(QByteArray::fromStdString(native::serialize(doc)).contains("\"ucs\""));
    const model::Ucs ucs{{1.5, -2.0}, geo::Angle::fromDegrees(30.0)};
    doc.setUcsState({ucs, {model::Ucs{}}, {{"Hala", ucs}, {"Plac", {}}}});
    geo::Dimension measured;
    measured.second = {10.0, 5.0};
    measured.linePoint = {0.0, 20.0};
    measured.style = doc.currentDimensionStyle();
    measured.level = ucs.angle;
    doc.addEntity(measured);
    const auto loaded = native::deserialize(native::serialize(doc));
    REQUIRE(loaded);
    CHECK(loaded->ucsState().current == ucs);
    REQUIRE(loaded->entityCount() == 1);
    CHECK(geo::isClose(std::get<geo::Dimension>(loaded->entities()[0].geometry).level.degrees(), 30.0, 1e-9));
    CHECK(loaded->ucsState().previous.empty());
    CHECK(loaded->ucsState().named == doc.ucsState().named);
}

TEST_CASE("The label below the cube asks for the UCS menu", "[ui][ucs]") {
    Desk desk{30.0};
    int asked = 0;
    QObject::connect(&desk.canvas, &CanvasWidget::ucsMenuRequested, [&] { ++asked; });
    desk.click(932.0, 122.0);
    CHECK(asked == 1);
    desk.click(500.0, 350.0);
    CHECK(asked == 1);
}

TEST_CASE("Saved systems are renamed, used and deleted in a window", "[ui][ucs]") {
    const model::Ucs ucs{{5, 6}, geo::Angle::fromDegrees(30.0)};
    pongocad::ui::NamedUcsDialog dialog{{ucs, {}, {{"Hala", {}}}}, {}};
    const auto press = [&](const char* name) { dialog.findChild<QPushButton*>(QLatin1String{name})->click(); };
    auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("namedUcs"));
    REQUIRE(table->rowCount() == 1);
    press("ucsNew");
    REQUIRE(dialog.state().named.size() == 2);
    CHECK(dialog.state().named[1].ucs == ucs);
    table->item(1, 0)->setText(QStringLiteral("hala")); // taken
    CHECK(dialog.state().named[1].name != "hala");
    table->item(1, 0)->setText(QStringLiteral("Plac"));
    CHECK(dialog.state().named[1].name == "Plac");
    table->selectRow(0);
    press("ucsUse");
    CHECK(dialog.state().current.isWorld());
    CHECK(dialog.state().previous.size() == 1);
    press("ucsRemove");
    CHECK(dialog.state().named.size() == 1);
}

TEST_CASE("The toolbar shows and changes the current UCS", "[ui][ucs]") {
    pongocad::ui::MainWindow window;
    const auto run = [&](const QString& command) { QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, command)); };
    run(QStringLiteral("NOWY"));
    REQUIRE(window.findChild<QToolBar*>(QStringLiteral("UcsToolbar")) != nullptr);
    // Beside the layers, not in a row of its own, and whole on a common laptop.
    window.resize(1366, 700);
    window.show();
    QCoreApplication::processEvents();
    const auto* ucs = window.findChild<QToolBar*>(QStringLiteral("UcsToolbar"));
    CHECK(ucs->y() == window.findChild<QToolBar*>(QStringLiteral("LayersToolbar"))->y());
    CHECK(ucs->width() >= ucs->sizeHint().width());
    auto* list = window.findChild<QComboBox*>(QStringLiteral("currentUcs"));
    auto* canvas = window.findChild<CanvasWidget*>();
    REQUIRE(list != nullptr);
    CHECK(list->currentText() == QStringLiteral("Globalny"));
    run(QStringLiteral("LUWOBRÓT"));
    REQUIRE(canvas->submitToolInput(QStringLiteral("30")));
    CHECK(list->currentText() == QStringLiteral("Bez nazwy"));
    emit list->activated(0);
    CHECK(list->currentText() == QStringLiteral("Globalny"));
    run(QStringLiteral("LUWPOPRZEDNI"));
    CHECK(list->currentText() == QStringLiteral("Bez nazwy"));
}

TEST_CASE("The view turns to the UCS and windows stay level on the screen", "[ui][ucs]") {
    Desk desk{30.0};
    const auto turn = geo::Angle::fromDegrees(30.0);
    const auto add = [&](geo::Vec2 from, geo::Vec2 to) {
        desk.doc.addEntity(geo::LineSegment{from.rotated(turn), to.rotated(turn)});
    };
    add({0, 0}, {100, 0});
    add({0, 40}, {100, 40});
    desk.canvas.turnView(turn);
    const auto at = [&](double x, double y) { return desk.canvas.worldToScreen(geo::Vec2{x, y}.rotated(turn)); };
    CHECK(std::abs(at(0, 0).y() - at(100, 0).y()) < 1e-6);

    const auto window = [&](const QPointF& from, const QPointF& to) {
        desk.move(from.x(), from.y());
        desk.click(from.x(), from.y());
        desk.move(to.x(), to.y());
        desk.click(to.x(), to.y());
    };
    SECTION("only the line in the window") {
        window(at(-5, 10), at(105, -5));
        CHECK(desk.canvas.selectedEntityIds().size() == 1);
    }
    SECTION("a crossing window") {
        window(at(60, 50), at(50, -5));
        CHECK(desk.canvas.selectedEntityIds().size() == 2);
    }
    SECTION("a click on the cube brings back the world") {
        desk.click(932.0, 68.0);
        CHECK(desk.canvas.viewport().rotation().degrees() == 0.0);
    }
}

TEST_CASE("PLAN turns the view to the current UCS", "[ui][ucs]") {
    pongocad::ui::MainWindow window;
    const auto run = [&](const QString& command) { QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, command)); };
    run(QStringLiteral("NOWY"));
    auto* canvas = window.findChild<CanvasWidget*>();
    run(QStringLiteral("LUWOBRÓT"));
    REQUIRE(canvas->submitToolInput(QStringLiteral("30")));
    CHECK(canvas->viewport().rotation().degrees() == 0.0);
    run(QStringLiteral("PLAN"));
    CHECK(geo::isClose(canvas->viewport().rotation().degrees(), 30.0));
    run(QStringLiteral("ZOOMZAKRES"));
    CHECK(geo::isClose(canvas->viewport().rotation().degrees(), 30.0));
    run(QStringLiteral("PLANGLOBALNY"));
    CHECK(canvas->viewport().rotation().degrees() == 0.0);
}

TEST_CASE("The palette shows and takes angles of the UCS", "[ui][ucs]") {
    model::Document doc;
    doc.setUcsState({{{}, geo::Angle::fromDegrees(30.0)}, {}, {}});
    geo::Text text;
    text.content = "A";
    text.rotation = geo::Angle::fromDegrees(30.0);
    const std::vector ids{doc.addEntity(text)};
    pongocad::ui::PropertiesPanel panel;
    std::vector<double> typed;
    panel.setEditCallback([&](const std::string&, const pongocad::tools::PropertyValue& value) { typed.push_back(std::get<double>(value)); });
    panel.showSheet(doc, pongocad::tools::describeSelection(doc, ids));
    auto* rotation = qobject_cast<QLineEdit*>(panel.editorFor("rotation"));
    REQUIRE(rotation != nullptr);
    CHECK(rotation->text().toStdString() == model::formatDirection(doc.units(), 0.0));
    rotation->setText(QStringLiteral("15"));
    rotation->setModified(true);
    emit rotation->editingFinished();
    REQUIRE(typed.size() == 1);
    CHECK(geo::isClose(typed[0], 45.0, 1e-9));
}

TEST_CASE("The turn of the view is saved in the drawing", "[ui][ucs]") {
    namespace native = pongocad::io::native;
    model::Document doc;
    CHECK_FALSE(QByteArray::fromStdString(native::serialize(doc)).contains("view_rotation"));
    doc.setViewRotation(geo::Angle::fromDegrees(-30.0));
    const auto text = native::serialize(doc);
    const auto loaded = native::deserialize(text);
    REQUIRE(loaded);
    CHECK(geo::isClose(loaded->viewRotation().degrees(), 330.0, 1e-9));
    CHECK(native::serialize(*loaded) == text);
}

TEST_CASE("A drawing opens turned as it was left", "[ui][ucs]") {
    const auto path = std::filesystem::temp_directory_path() / "pongocad_test_view_turn.pongo";
    {
        model::Document doc;
        doc.addEntity(geo::LineSegment{{0.0, 0.0}, {100.0, 0.0}});
        doc.setViewRotation(geo::Angle::fromDegrees(33.3));
        REQUIRE(pongocad::io::native::saveFile(doc, path));
    }
    pongocad::ui::MainWindow window;
    REQUIRE(window.openDrawingFile(QString::fromStdU16String(path.u16string())));
    std::filesystem::remove(path);
    auto* canvas = window.findChild<CanvasWidget*>();
    const auto run = [&](const QString& command) { QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, command)); };
    CHECK(geo::isClose(canvas->viewport().rotation().degrees(), 33.3, 1e-9));
    CHECK_FALSE(window.isWindowModified()); // only opened
    run(QStringLiteral("PLANGLOBALNY"));
    CHECK(window.isWindowModified());
}
