// The layer commands in the main window, with real clicks.

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/LayerCombo.hpp>
#include <pongocad/ui/LayerManagerDialog.hpp>
#include <pongocad/ui/LayerStateDialog.hpp>
#include <pongocad/ui/LayerWalkDialog.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QMenu>
#include <QTableWidget>
#include <QEventLoop>
#include <QTemporaryDir>
#include <QTimer>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace native = pongocad::io::native;

namespace {

/// Circles on the layers "0", "A" and "B" (locked) at x = 0, 100 and 200.
struct Session {
    QTemporaryDir folder;
    std::filesystem::path path;
    pongocad::ui::MainWindow window;
    pongocad::ui::CanvasWidget* canvas{nullptr};

    Session() {
        QSettings{}.remove(QStringLiteral("files/recent"));
        path = std::filesystem::path{folder.path().toStdU16String()} / "warstwy.pongo";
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
        canvas = window.findChild<pongocad::ui::CanvasWidget*>();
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
    s.run("_LAYULK");
    s.click({220, 0}); // on a locked layer
    CHECK(s.state() == "0:0AB");
    s.run("_LAYMCUR");
    s.click({120, 0});
    CHECK(s.state() == "A:0AB");
    s.click({220, 0});
    REQUIRE(s.canvas->selectedEntityIds().size() == 1);
    s.run("_LAYISO");
    CHECK(s.state() == "B:B");

    s.run("WARSTWAPOPRZ");
    CHECK(s.state() == "A:0AB");
    s.run("WARSTWAPOPRZ");
    CHECK(s.state() == "0:0AB");
    s.run("COFNIJ"); // the going back is a step like any other
    CHECK(s.state() == "A:0AB");
}

TEST_CASE("The layer menu has its commands", "[ui][layers]") {
    pongocad::ui::MainWindow window;
    // Without a drawing they are greyed out.
    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("NOWY")));
    for (const char* name : {"LAYMCUR", "LAYERP", "LAYOFF", "LAYON", "LAYFRZ",
                             "LAYTHW", "LAYLCK", "LAYULK", "LAYISO",
                             "LAYUNISO", "LAYCUR", "LAYMCH", "LAYMRG", "LAYDEL",
                             "COPYTOLAYER", "LAYVPI", "LAYWALK", "LAYERSTATE", "LAYLOCKFADECTL"}) {
        CAPTURE(name);
        bool found = false;
        for (const auto* action : window.findChildren<QAction*>()) {
            found = found || (action->property("pongoCommand").toString() == QString::fromUtf8(name) && action->isEnabled());
        }
        CHECK(found);
    }
}

namespace {

using pongocad::ui::LayerCombo;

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

TEST_CASE("Clicks on the bulb, sun and padlock wait for the list to close", "[ui][popup][layers]") {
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

TEST_CASE("A layer chosen after the clicks joins them in one step", "[ui][popup][layers]") {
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

TEST_CASE("Objects of a layer turned off are no longer selected", "[ui][popup][layers]") {
    OpenList list;
    list.combo->hidePopup();
    list.s.click({120, 0});
    REQUIRE(list.s.canvas->selectedEntityIds().size() == 1);
    list.combo->showPopup();
    list.click(1, LayerCombo::Cell::On);
    list.close();
    CHECK(list.s.canvas->selectedEntityIds().empty());
}

TEST_CASE("The fourth icon freezes a layer in one sheet view only", "[ui][popup][layers][layout]") {
    using Cell = LayerCombo::Cell;
    QTemporaryDir folder;
    const auto path = std::filesystem::path{folder.path().toStdU16String()} / "arkusz.pongo";
    model::Document doc;
    const auto a = doc.addLayer("A", {255, 0, 0});
    doc.addEntity(geo::Circle{{0, 0}, 20}, a);
    const auto layout = doc.makeLayout();
    pongocad::core::commands::addLayout(doc, layout)->execute(doc);
    doc.setCurrentSpace(layout.id);
    const auto left = doc.addEntity(model::SheetView{{60, 100}, 80, 80, {0, 0}, 1.0});
    const auto right = doc.addEntity(model::SheetView{{200, 100}, 80, 80, {0, 0}, 1.0});
    doc.setCurrentSpace(model::SpaceId::model());
    REQUIRE(native::saveFile(doc, path));

    pongocad::ui::MainWindow window;
    REQUIRE(window.openDrawingFile(QString::fromStdU16String(path.u16string())));
    window.show();
    auto* canvas = window.findChild<pongocad::ui::CanvasWidget*>();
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
    pongocad::core::commands::UndoStack undo;
    const auto a = doc.addLayer("A", {255, 0, 0});
    const auto b = doc.addLayer("B", {0, 255, 0});
    doc.addEntity(geo::Circle{{0, 0}, 1000}, a);
    doc.addEntity(geo::Circle{{0, 0}, 500}, b);
    const auto layout = doc.makeLayout();
    pongocad::core::commands::addLayout(doc, layout)->execute(doc);
    const auto whole = doc.entities().back().id;
    doc.setCurrentSpace(layout.id);
    const auto left = doc.addEntity(model::SheetView{{60, 100}, 80, 80, {0, 0}, 0.02});
    const auto right = doc.addEntity(model::SheetView{{200, 100}, 80, 80, {0, 0}, 0.02, {b}});
    pongocad::ui::CanvasWidget canvas;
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
    canvas.startDrawTool(pongocad::tools::ToolKind::LayerIsolateInView);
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
    pongocad::core::commands::UndoStack undo;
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
    pongocad::ui::CanvasWidget canvas;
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
        pongocad::ui::LayerWalkDialog dialog{doc, [&](const auto& layers) { canvas.walkLayers(layers); }};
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

namespace {

/// Runs `act` on the dialog that `command` opens.
template <typename Dialog, typename Act>
void inDialog(Session& s, const char* command, Act act) {
    bool met = false;
    QTimer::singleShot(0, &s.window, [&] {
        if (auto* dialog = qobject_cast<Dialog*>(QApplication::activeModalWidget())) {
            met = true;
            act(*dialog);
            dialog->close();
        }
    });
    s.run(command);
    CHECK(met);
}

void press(QWidget& dialog, const char* button) {
    auto* found = dialog.findChild<QPushButton*>(QString::fromLatin1(button));
    REQUIRE(found != nullptr);
    REQUIRE(found->isEnabled());
    found->click();
}

} // namespace

TEST_CASE("Closing the layer walk can leave the chosen layers", "[ui][layers]") {
    Session s;
    const bool restore = GENERATE(true, false);
    inDialog<pongocad::ui::LayerWalkDialog>(s, "SPACERWARSTW", [&](auto& dialog) {
        auto* list = dialog.template findChild<QListWidget*>(QStringLiteral("walkLayers"));
        list->clearSelection();
        list->item(1)->setSelected(true);
        dialog.template findChild<QCheckBox*>(QStringLiteral("walkRestore"))->setChecked(restore);
    });
    CHECK(s.state() == (restore ? "0:0AB#" : "0:A"));
    if (!restore) {
        s.run("COFNIJ");
        CHECK(s.state() == "0:0AB#");
    }
}

TEST_CASE("Layer states are saved, restored and undone", "[ui][layers]") {
    using pongocad::ui::LayerStateDialog;
    Session s;
    inDialog<LayerStateDialog>(s, "STANWARSTW", [](auto& dialog) {
        CHECK_FALSE(dialog.template findChild<QPushButton*>(QStringLiteral("stateRestore"))->isEnabled());
        press(dialog, "stateNew");
        press(dialog, "stateNew");
        auto* table = dialog.template findChild<QTableWidget*>(QStringLiteral("layerStates"));
        REQUIRE(table->rowCount() == 2);
        CHECK(table->item(0, 2)->text() == QStringLiteral("Tak"));
        table->item(0, 0)->setText(QStringLiteral("Całość"));
        table->item(0, 1)->setText(QStringLiteral("wszystko widać"));
        table->item(1, 0)->setText(QStringLiteral("CAŁOŚĆ")); // taken
        CHECK(table->item(1, 0)->text() == QStringLiteral("Stan 2"));
        press(dialog, "stateRemove");
    });
    s.run("ZAPISZ");
    const auto doc = native::loadFile(s.path);
    REQUIRE(doc);
    REQUIRE(doc->layerStates().size() == 1);
    CHECK(doc->layerStates().front().name == "Całość");
    CHECK(doc->layerStates().front().description == "wszystko widać");

    s.run("_LAYOFF");
    s.click({120, 0});
    s.run("_LAYULK");
    s.click({220, 0});
    REQUIRE(s.state() == "0:0B");
    inDialog<LayerStateDialog>(s, "_LAYERSTATE", [](auto& dialog) {
        CHECK(dialog.template findChild<QTableWidget*>()->item(0, 2)->text() == QStringLiteral("Nie"));
        dialog.template findChild<QCheckBox*>(QStringLiteral("partLocked"))->setChecked(false);
        press(dialog, "stateRestore");
    });
    CHECK(s.state() == "0:0AB");
    s.run("COFNIJ");
    CHECK(s.state() == "0:0B");
}

TEST_CASE("Objects on locked layers are paler on the screen", "[ui][layers]") {
    model::Document doc;
    pongocad::core::commands::UndoStack undo;
    const auto a = doc.addLayer("A", {255, 0, 0});
    geo::Hatch fill;
    fill.loops.push_back(geo::Polyline::makeRectangle({0, 0}, {50, 50}));
    doc.addEntity(fill, a);
    std::vector<model::Entity> parts(1);
    fill.loops.front() = geo::Polyline::makeRectangle({100, 0}, {150, 50});
    fill.gradient = geo::HatchGradient{};
    fill.gradient->first = fill.gradient->second = {255, 0, 0};
    parts[0].geometry = fill;
    parts[0].layerId = a;
    doc.addEntity(model::Insert{model::makeBlock("W", {}, parts), {}, 1.0, 1.0, {}}, model::LayerId{1});
    pongocad::ui::CanvasWidget canvas;
    canvas.setDocumentAndUndoStack(&doc, &undo);
    canvas.resize(600, 300);
    canvas.show();
    canvas.setViewport([&] { auto v = canvas.viewport(); v.showAt({75, 25}, {300, 150}, 3.0); return v; }());
    const auto redAt = [&](const geo::Vec2& world) {
        const auto image = canvas.grab().toImage();
        return image.pixelColor((canvas.worldToScreen(world) * image.devicePixelRatio()).toPoint()).red();
    };
    const auto isPale = [](int red) { return red > 110 && red < 190; };
    CHECK(redAt({30, 33}) == 255);
    CHECK(redAt({130, 33}) > 250);
    auto locked = *doc.findLayer(a);
    locked.locked = true;
    doc.updateLayer(locked);
    CHECK(isPale(redAt({30, 33})));
    CHECK(isPale(redAt({130, 33})));
    canvas.setLockedFaded(false);
    CHECK(redAt({30, 33}) == 255);
}

TEST_CASE("The layer manager changes a layer in one sheet view", "[ui][layers]") {
    model::Document doc;
    const auto a = doc.addLayer("A", {255, 0, 0});
    const auto columnOf = [](const QTableWidget* table, const char* name) {
        for (int i = 0; i < table->columnCount(); ++i) {
            if (table->horizontalHeaderItem(i)->text() == QString::fromUtf8(name)) {
                return i;
            }
        }
        return -1;
    };
    {
        pongocad::ui::LayerManagerDialog plain{doc, {}};
        const auto* table = plain.findChild<QTableWidget*>(QStringLiteral("layers"));
        CHECK(table->isColumnHidden(columnOf(table, "W rzutni: kolor")));
        CHECK_FALSE(plain.view());
    }
    model::SheetView view;
    view.setLook({a, model::ColorRgb{0, 0, 255}, {}, {}});
    int applied = 0;
    pongocad::ui::LayerManagerDialog dialog{doc, [&](const auto&, auto) { ++applied; }, nullptr, view};
    auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("layers"));
    int row = 0;
    while (table->item(row, 1)->text() != QStringLiteral("A")) {
        ++row;
    }
    // Chooses from the menu that opens after a click on the cell.
    const auto choose = [&](int column, const QString& text) {
        QTimer::singleShot(0, &dialog, [text] {
            auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            REQUIRE(menu != nullptr);
            for (auto* action : menu->actions()) {
                if (action->text().contains(text) && action->isEnabled()) {
                    action->trigger();
                    break;
                }
            }
            menu->close();
        });
        emit table->cellClicked(row, column);
    };
    const int color = columnOf(table, "W rzutni: kolor");
    const int weight = columnOf(table, "W rzutni: grubość");
    CHECK_FALSE(table->isColumnHidden(color));
    CHECK(table->item(row, color)->text() != table->item(row, 5)->text());
    choose(color, QStringLiteral("Jak w warstwie"));
    CHECK(dialog.view()->looks.empty());
    CHECK(table->item(row, color)->text() == table->item(row, 5)->text());
    choose(color, QStringLiteral("8  "));
    choose(weight, QStringLiteral("0.50"));
    REQUIRE(dialog.view()->looks.size() == 1);
    CHECK(dialog.view()->looks[0] == model::LayerLook{a, model::ColorRgb{128, 128, 128}, {}, model::Lineweight{50}});
    emit table->cellClicked(row, columnOf(table, "W rzutni: zamróź"));
    CHECK(dialog.view()->frozenLayers == std::vector{a});
    CHECK(doc.findLayer(a)->color == model::ColorRgb{255, 0, 0});
    for (auto* button : dialog.findChildren<QPushButton*>()) {
        if (button->text() == QStringLiteral("OK")) {
            button->click();
        }
    }
    CHECK(applied == 1);
}

TEST_CASE("The printer in the layer manager turns printing off", "[ui][layers]") {
    model::Document doc;
    const auto a = doc.addLayer("A", {255, 0, 0});
    std::vector<model::Layer> given;
    pongocad::ui::LayerManagerDialog dialog{doc, [&](const auto& layers, auto) { given = layers; }};
    auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("layers"));
    REQUIRE(table != nullptr);
    int column = 0;
    while (column < table->columnCount() && table->horizontalHeaderItem(column)->text() != QStringLiteral("Drukuj")) {
        ++column;
    }
    REQUIRE(column < table->columnCount());
    int row = 0;
    while (table->item(row, 1)->text() != QStringLiteral("A")) {
        ++row;
    }
    emit table->cellClicked(row, column);
    for (auto* button : dialog.findChildren<QPushButton*>()) {
        if (button->text() == QStringLiteral("OK")) {
            button->click();
        }
    }
    REQUIRE(given.size() == doc.layers().size());
    for (const auto& layer : given) {
        CHECK(layer.printed == (layer.id != a));
    }
}
