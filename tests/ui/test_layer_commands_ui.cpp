// The layer commands in the main window, with real clicks.

#include <microcad/core/commands/Command.hpp>
#include <microcad/io/native/NativeSerializer.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/LayerCombo.hpp>
#include <microcad/ui/LayerWalkDialog.hpp>
#include <microcad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QListWidget>
#include <QMouseEvent>
#include <QSettings>
#include <QEventLoop>
#include <QTemporaryDir>
#include <QTimer>

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
namespace native = microcad::io::native;

namespace {

/// Circles on the layers "0", "A" and "B" (locked) at x = 0, 100 and 200.
struct Session {
    QTemporaryDir folder;
    std::filesystem::path path;
    microcad::ui::MainWindow window;
    microcad::ui::CanvasWidget* canvas{nullptr};

    Session() {
        QSettings{}.remove(QStringLiteral("files/recent"));
        path = std::filesystem::path{folder.path().toStdU16String()} / "warstwy.mcad";
        model::Document doc;
        const auto zero = doc.layers().front();
        doc.setLayers({zero}, zero.id);
        const auto a = doc.addLayer("A", {255, 0, 0});
        const auto b = doc.addLayer("B", {0, 255, 0});
        double x = 0.0;
        for (const auto layer : {zero.id, a, b}) {
            doc.addEntity(geo::Circle{{x, 0}, 20}, layer);
            x += 100.0;
        }
        auto locked = *doc.findLayer(b);
        locked.locked = true;
        doc.updateLayer(locked);
        doc.setActiveLayerId(zero.id);
        REQUIRE(native::saveFile(doc, path));
        REQUIRE(window.openDrawingFile(QString::fromStdU16String(path.u16string())));
        canvas = window.findChild<microcad::ui::CanvasWidget*>();
        REQUIRE(canvas != nullptr);
        canvas->resize(600, 400);
        canvas->zoomExtents();
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(
            &window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command))
        );
    }
    void click(const geo::Vec2& world) {
        const QPointF at = canvas->worldToScreen(world);
        for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event{type, at, at, Qt::LeftButton,
                              type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier};
            QApplication::sendEvent(canvas, &event);
        }
    }
    /// The current layer, then the visible ones, '#' after a locked one.
    [[nodiscard]] std::string state() {
        run("ZAPISZ");
        const auto doc = native::loadFile(path);
        REQUIRE(doc);
        std::string out = doc->findLayer(doc->activeLayerId())->name + ":";
        for (const auto& layer : doc->layers()) {
            out += layer.visible && !layer.frozen ? layer.name + (layer.locked ? "#" : "") : "";
        }
        return out;
    }
};

} // namespace

TEST_CASE("Layer commands work with clicks and go back one by one", "[ui][layers]") {
    Session s;
    REQUIRE(s.state() == "0:0AB#");
    s.run("LAYULK");
    s.click({220, 0}); // on a locked layer
    CHECK(s.state() == "0:0AB");
    s.run("LAYMCUR");
    s.click({120, 0});
    CHECK(s.state() == "A:0AB");
    s.click({220, 0});
    REQUIRE(s.canvas->selectedEntityIds().size() == 1);
    s.run("LAYISO");
    CHECK(s.state() == "B:B");

    s.run("WARSTWAPOPRZ");
    CHECK(s.state() == "A:0AB");
    s.run("WARSTWAPOPRZ");
    CHECK(s.state() == "0:0AB");
    s.run("COFNIJ"); // the going back is a step like any other
    CHECK(s.state() == "A:0AB");
}

TEST_CASE("The layer menu has its commands", "[ui][layers]") {
    const microcad::ui::MainWindow window;
    for (const char* name : {"WARSTWABIEŻ", "WARSTWAPOPRZ", "WYŁĄCZWARSTWĘ", "WŁĄCZWSZYSTKIE", "ZAMROŹWARSTWĘ",
                             "ROZMROŹWSZYSTKIE", "ZABLOKUJWARSTWĘ", "ODBLOKUJWARSTWĘ", "IZOLUJWARSTWĘ",
                             "ODIZOLUJWARSTWĘ", "ZMIEŃNAWARSTWĘBIEŻ", "DOPASUJWARSTWĘ", "SCALWARSTWY", "USUŃWARSTWĘ",
                             "KOPIUJNAWARSTWĘ", "IZOLUJWRZUTNI", "SPACERWARSTW"}) {
        CAPTURE(name);
        bool found = false;
        for (const auto* action : window.findChildren<QAction*>()) {
            found = found || (action->property("mcadCommand").toString() == QString::fromUtf8(name) && action->isEnabled());
        }
        CHECK(found);
    }
}

namespace {

using microcad::ui::LayerCombo;

void waitFor(int milliseconds) {
    QEventLoop loop;
    QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
    loop.exec();
}

/// The open list of layers: "0", "A" and "B" (locked).
struct OpenList {
    Session s;
    LayerCombo* combo{nullptr};

    OpenList() {
        combo = s.window.findChild<LayerCombo*>();
        REQUIRE(combo != nullptr);
        s.window.show();
        combo->showPopup();
    }
    void click(const QPoint& at, QEvent::Type down = QEvent::MouseButtonPress) {
        auto* viewport = combo->view()->viewport();
        const QPointF global = viewport->mapToGlobal(QPointF{at});
        QMouseEvent press{down, at, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
        QMouseEvent release{QEvent::MouseButtonRelease, at, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier};
        QApplication::sendEvent(viewport, &press);
        QApplication::sendEvent(viewport, &release);
    }
    void click(int row, LayerCombo::Cell cell) { click(combo->cellRect(row, cell).center()); }
    void close() {
        combo->hidePopup();
        QApplication::processEvents();
    }
};

} // namespace

TEST_CASE("Clicks on the bulb, sun and padlock wait for the list to close", "[ui][layers]") {
    using Cell = LayerCombo::Cell;
    OpenList list;
    auto& s = list.s;
    list.click(1, Cell::On);
    list.click(2, Cell::Lock);
    list.click(2, Cell::Freeze);
    list.click(0, Cell::Freeze); // the current one: refused
    QApplication::processEvents();
    CHECK(list.combo->view()->isVisible());
    CHECK(s.state() == "0:0AB#");
    list.close();
    CHECK(s.state() == "0:0");
    s.run("COFNIJ"); // all of them at once
    CHECK(s.state() == "0:0AB#");

    // Twice quickly is there and back, and nothing to undo.
    list.combo->showPopup();
    list.click(1, Cell::On);
    list.click(list.combo->cellRect(1, Cell::On).center(), QEvent::MouseButtonDblClick);
    list.close();
    CHECK(s.state() == "0:0AB#");
}

TEST_CASE("A layer chosen after the clicks joins them in one step", "[ui][layers]") {
    using Cell = LayerCombo::Cell;
    OpenList list;
    auto& s = list.s;
    waitFor(QApplication::doubleClickInterval() + 20); // the list ignores a release right after opening
    list.click(0, Cell::On);
    list.click(QPoint{list.combo->cellRect(1, Cell::Color).right() + 15, list.combo->cellRect(1, Cell::On).center().y()});
    QApplication::processEvents();
    CHECK_FALSE(list.combo->view()->isVisible());
    CHECK(s.state() == "A:AB#");
    s.run("COFNIJ");
    CHECK(s.state() == "0:0AB#");

    // A frozen layer cannot be made current.
    list.combo->showPopup();
    list.click(1, Cell::Freeze);
    list.combo->setCurrentIndex(1);
    list.close();
    CHECK(s.state() == "0:0B#");
    CHECK(list.combo->currentText() == QStringLiteral("0"));
}

TEST_CASE("Objects of a layer turned off are no longer selected", "[ui][layers]") {
    OpenList list;
    list.combo->hidePopup();
    list.s.click({120, 0});
    REQUIRE(list.s.canvas->selectedEntityIds().size() == 1);
    list.combo->showPopup();
    list.click(1, LayerCombo::Cell::On);
    list.close();
    CHECK(list.s.canvas->selectedEntityIds().empty());
}

TEST_CASE("The fourth icon freezes a layer in one sheet view only", "[ui][layers][layout]") {
    using Cell = LayerCombo::Cell;
    QTemporaryDir folder;
    const auto path = std::filesystem::path{folder.path().toStdU16String()} / "arkusz.mcad";
    model::Document doc;
    const auto a = doc.addLayer("A", {255, 0, 0});
    doc.addEntity(geo::Circle{{0, 0}, 20}, a);
    const auto layout = doc.makeLayout();
    microcad::core::commands::addLayout(doc, layout)->execute(doc);
    doc.setCurrentSpace(layout.id);
    const auto left = doc.addEntity(model::SheetView{{60, 100}, 80, 80, {0, 0}, 1.0});
    const auto right = doc.addEntity(model::SheetView{{200, 100}, 80, 80, {0, 0}, 1.0});
    doc.setCurrentSpace(model::SpaceId::model());
    REQUIRE(native::saveFile(doc, path));

    microcad::ui::MainWindow window;
    REQUIRE(window.openDrawingFile(QString::fromStdU16String(path.u16string())));
    window.show();
    auto* canvas = window.findChild<microcad::ui::CanvasWidget*>();
    auto* combo = window.findChild<LayerCombo*>();
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    };
    const auto frozenIn = [&](model::EntityId id) {
        run("ZAPISZ");
        const auto saved = native::loadFile(path);
        REQUIRE(saved);
        return std::get<model::SheetView>(saved->findEntity(id)->geometry).frozenLayers;
    };
    int row = combo->findText(QStringLiteral("A"));
    const auto toggle = [&] {
        combo->showPopup();
        const QPoint at = combo->cellRect(row, Cell::ViewFreeze).center();
        auto* viewport = combo->view()->viewport();
        for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event{type, at, viewport->mapToGlobal(QPointF{at}), Qt::LeftButton,
                              type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier};
            QApplication::sendEvent(viewport, &event);
        }
        combo->hidePopup();
        QApplication::processEvents();
    };
    CHECK_FALSE(combo->isFrozenInView(a).has_value());
    toggle(); // nothing to freeze it in
    CHECK(frozenIn(left).empty());

    canvas->showSpace(layout.id);
    REQUIRE(canvas->enterSheetView(left));
    canvas->repaint();
    QApplication::processEvents();
    CHECK(combo->isFrozenInView(a) == false);
    toggle();
    CHECK(combo->isFrozenInView(a) == true);
    CHECK(canvas->isInSheetView());
    CHECK(frozenIn(left) == std::vector{a}); // saving leaves the view and keeps it
    CHECK(frozenIn(right).empty());

    canvas->setSelection(std::vector{right});
    canvas->repaint();
    QApplication::processEvents();
    CHECK(combo->isFrozenInView(a) == false);
    run("COFNIJ");
    CHECK(frozenIn(left).empty());
}

TEST_CASE("A layer is isolated by clicking through a sheet view", "[ui][layers][layout]") {
    model::Document doc;
    microcad::core::commands::UndoStack undo;
    const auto a = doc.addLayer("A", {255, 0, 0});
    const auto b = doc.addLayer("B", {0, 255, 0});
    doc.addEntity(geo::Circle{{0, 0}, 1000}, a);
    doc.addEntity(geo::Circle{{0, 0}, 500}, b);
    const auto layout = doc.makeLayout();
    microcad::core::commands::addLayout(doc, layout)->execute(doc);
    const auto whole = doc.entities().back().id;
    doc.setCurrentSpace(layout.id);
    const auto left = doc.addEntity(model::SheetView{{60, 100}, 80, 80, {0, 0}, 0.02});
    const auto right = doc.addEntity(model::SheetView{{200, 100}, 80, 80, {0, 0}, 0.02, {b}});
    microcad::ui::CanvasWidget canvas;
    canvas.setDocumentAndUndoStack(&doc, &undo);
    canvas.resize(800, 600);
    canvas.show();
    canvas.showSpace(layout.id);
    canvas.zoomExtents();
    const auto click = [&](const geo::Vec2& sheet) {
        const QPointF at = canvas.worldToScreen(sheet);
        for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event{type, at, at, Qt::LeftButton,
                              type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier};
            QApplication::sendEvent(&canvas, &event);
        }
    };
    const auto frozenIn = [&](model::EntityId id) { return std::get<model::SheetView>(doc.findEntity(id)->geometry).frozenLayers; };
    canvas.startDrawTool(microcad::tools::ToolKind::LayerIsolateInView);
    click({200 + 10, 100}); // "B" is frozen in the right view, so there is nothing
    CHECK_FALSE(undo.canUndo());
    click({60 + 10, 100});
    CHECK(frozenIn(left).empty());
    CHECK(frozenIn(right) == std::vector{b});
    CHECK(frozenIn(whole) == std::vector{b});
    click({200 + 20, 100});
    CHECK(frozenIn(left) == std::vector{a});
    CHECK(frozenIn(right) == std::vector{b});
    CHECK(frozenIn(whole) == std::vector{a, b});
    undo.undo(doc);
    CHECK(frozenIn(left).empty());
}

TEST_CASE("The layer walk shows the chosen layers alone", "[ui][layers]") {
    model::Document doc;
    microcad::core::commands::UndoStack undo;
    const auto zero = doc.layers().front();
    doc.setLayers({zero}, zero.id);
    const auto a = doc.addLayer("A", {255, 0, 0});
    const auto b = doc.addLayer("B", {0, 255, 0});
    for (const auto layer : {a, b}) { // filled, to find their pixels easily
        geo::Hatch fill;
        const double x = layer == a ? 0.0 : 100.0;
        fill.loops.push_back(geo::Polyline::makeRectangle({x, 0}, {x + 50, 50}));
        doc.addEntity(fill, layer);
    }
    auto off = *doc.findLayer(b);
    off.frozen = true;
    doc.updateLayer(off);
    microcad::ui::CanvasWidget canvas;
    canvas.setDocumentAndUndoStack(&doc, &undo);
    canvas.resize(600, 300);
    canvas.show();
    canvas.setViewport([&] { auto v = canvas.viewport(); v.showAt({75, 25}, {300, 150}, 3.0); return v; }());
    const auto shown = [&] {
        const auto image = canvas.grab().toImage();
        const auto at = [&](const geo::Vec2& world) {
            return image.pixelColor((canvas.worldToScreen(world) * image.devicePixelRatio()).toPoint());
        };
        return std::string{at({30, 33}).red() > 200 ? "A" : ""} + (at({130, 33}).green() > 200 ? "B" : "");
    };
    REQUIRE(shown() == "A");
    {
        microcad::ui::LayerWalkDialog dialog{doc, [&](const auto& layers) { canvas.walkLayers(layers); }};
        auto* list = dialog.findChild<QListWidget*>(QStringLiteral("walkLayers"));
        CHECK(dialog.selected() == std::vector{zero.id, a});
        CHECK(shown() == "A");
        list->clearSelection();
        list->item(2)->setSelected(true);
        CHECK(dialog.selected() == std::vector{b});
        CHECK(shown() == "B"); // though frozen
        CHECK(dialog.restores());
    }
    canvas.walkLayers(std::nullopt);
    CHECK(shown() == "A");
    CHECK_FALSE(undo.canUndo());
}
