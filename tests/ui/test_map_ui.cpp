// The coordinate system of the drawing: choosing it, and moving the drawing to another one.

#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CoordinateSystemDialog.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/MapStore.hpp>
#include <pongocad/ui/Plot.hpp>
#include <pongocad/ui/Transmit.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>

#include <algorithm>

using namespace pongocad;
using namespace pongocad::ui;
namespace geo = core::geometry;
namespace model = core::model;
using Purpose = CoordinateSystemDialog::Purpose;

namespace {

constexpr int kMillimetres = 4;
constexpr int kMetres = 6;
const model::CoordinateSystem k2000{"EPSG:2178", ""};
const geo::Vec2 kWarsaw{7500683.2023, 5788489.8425};

void search(const CoordinateSystemDialog& dialog, const char* text) {
    dialog.findChild<QLineEdit*>(QStringLiteral("systemSearch"))->setText(QString::fromUtf8(text));
}

int shownRows(const CoordinateSystemDialog& dialog) {
    const auto* list = dialog.findChild<QTreeWidget*>(QStringLiteral("systems"));
    int out = 0;
    for (int i = 0; i < list->topLevelItemCount(); ++i) {
        out += list->topLevelItem(i)->isHidden() ? 0 : 1;
    }
    return out;
}

QString note(const CoordinateSystemDialog& dialog) {
    return dialog.findChild<QLabel*>(QStringLiteral("systemNote"))->text();
}

/// Chooses in the next window that opens.
void choose(const char* text) {
    QTimer::singleShot(0, [text] {
        auto* dialog = qobject_cast<CoordinateSystemDialog*>(QApplication::activeModalWidget());
        REQUIRE(dialog != nullptr);
        search(*dialog, text);
        dialog->accept();
    });
}

} // namespace

TEST_CASE("A coordinate system is found by its name, number and country", "[ui][map]") {
    CoordinateSystemDialog dialog{Purpose::Tell, {}, kMetres, kWarsaw};
    CHECK_FALSE(dialog.system().isSet());
    search(dialog, "2180");
    CHECK(dialog.system().code == "EPSG:2180");
    search(dialog, "pl-2000 7");
    CHECK(dialog.system().code == "EPSG:2178");
    CHECK(dialog.system().name == "ETRS89-POL [PL-ETRF2000] / CS2000/21");
    search(dialog, "germany utm");
    CHECK(shownRows(dialog) > 1);
    search(dialog, "no such thing");
    CHECK(shownRows(dialog) == 0);
    CHECK_FALSE(dialog.system().isSet());
}

TEST_CASE("The window warns of a wrong unit or zone", "[ui][map]") {
    CoordinateSystemDialog dialog{Purpose::Tell, k2000, kMetres, kWarsaw};
    CHECK(dialog.system().code == "EPSG:2178"); // the present one is chosen
    const auto good = note(dialog);
    auto* unit = dialog.findChild<QComboBox*>(QStringLiteral("mapUnit"));
    unit->setCurrentIndex(unit->findData(kMillimetres));
    CHECK(note(dialog) != good);
    unit->setCurrentIndex(unit->findData(kMetres));
    CHECK(note(dialog) == good);
    search(dialog, "2177");
    CHECK(note(dialog) != good);
}

TEST_CASE("The drawing is told its system and moved to another", "[ui][map]") {
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("map.pongo"));
    model::Document doc;
    const auto line = doc.addEntity(geo::LineSegment{kWarsaw, kWarsaw + geo::Vec2{100, 0}});
    REQUIRE(io::native::saveFile(doc, toPath(path)));
    MainWindow window;
    REQUIRE(window.openDrawingFile(path));
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QCoreApplication::processEvents();
    };
    const auto saved = [&] {
        run("_QSAVE");
        auto read = io::native::loadFile(toPath(path));
        REQUIRE(read);
        return *std::move(read);
    };
    const auto start = [&](const model::Document& now) { return std::get<geo::LineSegment>(now.findEntity(line)->geometry).start; };

    choose("2178");
    run("_MAPSYSTEM");
    auto now = saved();
    CHECK(now.coordinateSystem().code == "EPSG:2178");
    CHECK(now.units().insertUnit == kMetres);
    CHECK(start(now).distanceTo(kWarsaw) == 0.0);

    choose("2180");
    run("_MAPCONVERT");
    now = saved();
    CHECK(now.coordinateSystem().code == "EPSG:2180");
    CHECK(start(now).distanceTo({637231.0903, 486786.3937}) < 0.001);

    run("_U");
    now = saved();
    CHECK(now.coordinateSystem().code == "EPSG:2178");
    CHECK(start(now).distanceTo(kWarsaw) == 0.0);
    run("_U"); // the system and the unit together
    now = saved();
    CHECK_FALSE(now.coordinateSystem().isSet());
    CHECK(now.units().insertUnit == kMillimetres);
}

TEST_CASE("Nothing in the Map menu is greyed out", "[ui][map][menu]") {
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("menu.pongo"));
    REQUIRE(io::native::saveFile({}, toPath(path)));
    MainWindow window;
    REQUIRE(window.openDrawingFile(path));
    const auto bars = window.findChildren<QMenuBar*>();
    REQUIRE(bars.size() == 1);
    const auto menus = bars.front()->actions();
    const auto map = std::ranges::find(menus, QStringLiteral("M&apa"), &QAction::text);
    const bool found = map != menus.end();
    REQUIRE(found);
    int items = 0;
    for (const auto* action : (*map)->menu()->actions()) {
        items += action->isSeparator() ? 0 : 1;
        CHECK((action->isSeparator() || action->isEnabled()));
    }
    CHECK(items == 9);
}

namespace {

/// Two plots beside one another in PL-2000, zone 7.
constexpr const char* kPlots = R"({"type":"FeatureCollection","crs":{"type":"name","properties":{"name":"urn:ogc:def:crs:EPSG::2178"}},"features":[
{"type":"Feature","properties":{"numer":"24/7","pow":100},"geometry":{"type":"Polygon","coordinates":[[[7500000,5788000],[7500010,5788000],[7500010,5788010],[7500000,5788010],[7500000,5788000]]]}},
{"type":"Feature","properties":{"numer":"24/8","pow":200},"geometry":{"type":"Polygon","coordinates":[[[7500010,5788000],[7500030,5788000],[7500030,5788010],[7500010,5788010],[7500010,5788000]]]}}]})";

struct MapWindow {
    QTemporaryDir folder{};
    QString path{folder.filePath(QStringLiteral("plan.pongo"))};
    QString map{folder.filePath(QString::fromUtf8("działki.geojson"))};
    MainWindow window{};
    CanvasWidget* canvas{nullptr};

    explicit MapWindow(const char* contents = kPlots) {
        QFile file{map};
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write(contents);
        file.close();
        REQUIRE(io::native::saveFile({}, toPath(path)));
        window.resize(1200, 800);
        window.show();
        REQUIRE(window.openDrawingFile(path));
        canvas = window.findChild<CanvasWidget*>();
        QCoreApplication::processEvents();
    }
    void add() {
        QMetaObject::invokeMethod(&window, "addMaps", Qt::DirectConnection, Q_ARG(QStringList, QStringList{map}));
        wait();
    }
    static void wait() {
        MapStore::instance().waitForAll();
        QCoreApplication::processEvents();
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QCoreApplication::processEvents();
    }
    void click(const geo::Vec2& world) {
        const QPointF at = canvas->worldToScreen(world);
        for (const auto type : {QEvent::MouseMove, QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event{type, at, canvas->mapToGlobal(at), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                              type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier};
            QCoreApplication::sendEvent(canvas, &event);
        }
    }
    void type(const QString& text) {
        for (const auto letter : text) {
            const int key = letter == QLatin1Char{'\n'} ? static_cast<int>(Qt::Key_Return) : letter.toUpper().unicode();
            QKeyEvent event{QEvent::KeyPress, key, Qt::NoModifier, QString{letter}};
            QCoreApplication::sendEvent(canvas, &event);
        }
        QCoreApplication::processEvents();
    }
    model::Document saved() {
        run("_QSAVE");
        auto read = io::native::loadFile(toPath(path));
        REQUIRE(read);
        return *std::move(read);
    }
};

} // namespace

TEST_CASE("A map is put under an empty drawing, asked and taken over", "[ui][map]") {
    MapWindow it;
    it.add();
    auto now = it.saved();
    CHECK(now.coordinateSystem().code == "EPSG:2178"); // that of the map
    CHECK(now.units().insertUnit == kMetres);
    REQUIRE(now.mapContents().layers.size() == 1);
    CHECK(now.mapContents().layers[0].name == "działki");
    CHECK(now.entities().empty()); // it is no object

    auto* layers = it.window.findChild<QTreeWidget*>(QStringLiteral("mapLayers"));
    REQUIRE(layers->topLevelItemCount() == 1);
    CHECK(layers->topLevelItem(0)->text(1) == QStringLiteral("2"));
    const auto seen = it.canvas->viewport().visibleWorldBounds();
    CHECK(seen.contains({7500000, 5788000}));
    CHECK(seen.width() < 200.0);

    it.run("_MAPIDENTIFY");
    it.click({7500005, 5788005});
    const auto* found = it.window.findChild<QTreeWidget*>(QStringLiteral("mapFound"));
    REQUIRE(found->topLevelItemCount() == 1);
    CHECK(found->topLevelItem(0)->child(0)->text(1) == QStringLiteral("24/7"));
    it.click({7500020, 5788005}); // it goes on
    REQUIRE(found->topLevelItemCount() == 1);
    CHECK(found->topLevelItem(0)->child(0)->text(1) == QStringLiteral("24/8"));
    it.type(QStringLiteral("\n"));
    it.click({7500005, 5788005}); // no longer
    CHECK(found->topLevelItem(0)->child(0)->text(1) == QStringLiteral("24/8"));

    it.run("_MAPTAKE");
    it.click({7500002, 5788002});
    it.click({7500007, 5788007});
    now = it.saved();
    REQUIRE(now.entities().size() == 1);
    const auto& plot = now.entities().front();
    CHECK(std::get<geo::Polyline>(plot.geometry).closed);
    CHECK(std::get<geo::Polyline>(plot.geometry).vertices[0].position.distanceTo({7500000, 5788000}) < 0.001);
    CHECK(now.findLayer(plot.layerId)->name == "działki");
    REQUIRE(plot.data);
    CHECK(plot.data->value("działki", "numer") == "24/7");
    CHECK(model::findDataSet(now.dataSets(), "działki")->find("pow")->kind == model::DataKind::Number);
    it.run("_U");
    CHECK(it.saved().entities().empty());

    // Snaps to a corner of a plot.
    it.run("_LINE");
    it.click({7500010.02, 5788010.02});
    it.click({7500029.98, 5788009.98});
    it.run("");
    now = it.saved();
    REQUIRE(now.entities().size() == 1);
    CHECK(std::get<geo::LineSegment>(now.entities().front().geometry).start.distanceTo({7500010, 5788010}) < 1e-3);

    it.run("_MAPFIELDS");
    CHECK(it.saved().dataSets().size() == 1);

    choose("2180"); // the map follows the drawing
    it.run("_MAPCONVERT");
    MapWindow::wait();
    now = it.saved();
    const auto reading = MapStore::instance().map({now, now.mapContents().layers[0]});
    REQUIRE(reading.map);
    const auto start = std::get<geo::LineSegment>(now.entities().front().geometry).start;
    CHECK(reading.map->features()[0].parts[0][2].distanceTo(start) < 0.001);
}

TEST_CASE("The project area limits what is read", "[ui][map]") {
    MapWindow it;
    it.add();
    it.run("_MAPAREA");
    it.click({7500015, 5788002});
    it.click({7500025, 5788008});
    MapWindow::wait();
    const auto* layers = it.window.findChild<QTreeWidget*>(QStringLiteral("mapLayers"));
    const bool area = it.saved().mapContents().area.has_value();
    CHECK(area);
    CHECK(layers->topLevelItem(0)->text(1) == QStringLiteral("1"));
    it.run("_MAPAREA");
    it.type(QStringLiteral("c\n")); // the whole maps
    MapWindow::wait();
    const bool still = it.saved().mapContents().area.has_value();
    CHECK_FALSE(still);
    CHECK(layers->topLevelItem(0)->text(1) == QStringLiteral("2"));

    // Hidden, renamed and removed in the panel; the changes can be undone.
    layers->topLevelItem(0)->setCheckState(0, Qt::Unchecked);
    QCoreApplication::processEvents();
    CHECK_FALSE(it.saved().mapContents().layers[0].visible);
    layers->topLevelItem(0)->setText(0, QStringLiteral("Plan"));
    QCoreApplication::processEvents();
    CHECK(it.saved().mapContents().layers[0].name == "Plan");
    it.window.findChild<QAction*>(QStringLiteral("mapRemove"))->trigger();
    CHECK(it.saved().mapContents().layers.empty());
    it.run("_U");
    CHECK(it.saved().mapContents().layers.size() == 1);
}

TEST_CASE("Maps are drawn, printed and sent with the drawing", "[ui][map]") {
    MapWindow it;
    it.add();
    const auto now = it.saved();
    const auto inked = [](const model::Document& document) {
        model::Layout sheet;
        QImage image{400, 300, QImage::Format_RGB32};
        image.fill(Qt::white);
        QPainter painter{&image};
        auto page = modelPage(document, sheet, 5.0);
        page.model->viewCenter = {7500015, 5788005};
        paintPage(painter, document, page, 400.0 / sheet.width);
        painter.end();
        int out = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                out += image.pixel(x, y) != qRgb(255, 255, 255) ? 1 : 0;
            }
        }
        return out;
    };
    CHECK(inked(now) > 50);
    auto without = now;
    without.setMapContents({});
    CHECK(inked(without) == 0);

    const auto files = filesToTransmit({now, QStringLiteral("plan"), it.path});
    REQUIRE(files.size() == 1);
    CHECK(files[0].kind == TransmitFile::Kind::Map);
}

TEST_CASE("A map without a coordinate system is asked about", "[ui][map]") {
    MapWindow it{R"({"type":"Point","crs":{"properties":{"name":"local"}},"coordinates":[19.0,52.0]})"};
    // Longitude and latitude: the drawing has to be told its own system.
    choose("2180");
    it.add();
    const auto now = it.saved();
    CHECK(now.coordinateSystem().code == "EPSG:2180");
    const auto reading = MapStore::instance().map({now, now.mapContents().layers[0]});
    REQUIRE(reading.map);
    CHECK(reading.map->features()[0].parts[0][0].distanceTo({500000, 460000}) < 20000);

    CoordinateSystemDialog dialog{Purpose::File, {}, kMetres, std::nullopt};
    search(dialog, "4326");
    CHECK(dialog.system().code == "EPSG:4326");
}
