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

#include "../../src/ui/src/ZipFile.hpp"

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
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
    CHECK(items == 12);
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

namespace {

/// Leaves only these layers checked in the next window that opens.
void chooseLayers(const std::vector<int>& kept) {
    QTimer::singleShot(0, [kept] {
        REQUIRE(QApplication::activeModalWidget() != nullptr);
        auto* list = QApplication::activeModalWidget()->findChild<QListWidget*>(QStringLiteral("mapChoice"));
        REQUIRE(list != nullptr);
        for (int i = 0; i < list->count(); ++i) {
            list->item(i)->setCheckState(std::ranges::contains(kept, i) ? Qt::Checked : Qt::Unchecked);
        }
        qobject_cast<QDialog*>(QApplication::activeModalWidget())->accept();
    });
}

/// Answers the next question; its words go to `told`.
void answer(QMessageBox::StandardButton button, QString& told) {
    QTimer::singleShot(0, [button, &told] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        REQUIRE(box != nullptr);
        told = box->text();
        box->button(button)->click();
    });
}

void exportTo(MapWindow& it, const QString& file) {
    QMetaObject::invokeMethod(&it.window, "exportMap", Qt::DirectConnection, Q_ARG(QString, file));
}

void addFile(MapWindow& it, const QString& file) {
    it.map = file;
    it.add();
}

void writeFile(const QString& path, const QByteArray& bytes) {
    QFile file{path};
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(bytes);
}

} // namespace

TEST_CASE("Objects are written to a GeoPackage and its layers are put under the drawing", "[ui][map]") {
    MapWindow it;
    it.add();
    it.run("_MAPTAKE");
    it.click({7500002, 5788002});
    it.click({7500012, 5788007});
    it.run("_LINE");
    it.click({7500000, 5787995});
    it.click({7500030, 5787995});
    it.run("");
    it.canvas->setSelection({}); // only the selected objects would be written
    const auto file = it.folder.filePath(QStringLiteral("eksport.gpkg"));
    exportTo(it, file);
    REQUIRE(QFileInfo::exists(file));

    chooseLayers({1});
    addFile(it, file);
    auto layers = it.saved().mapContents().layers;
    REQUIRE(layers.size() == 2);
    CHECK(layers[0].table == "działki");
    CHECK(layers[0].name == "działki (2)"); // there is one from the first file
    const auto now = it.saved();
    const auto reading = MapStore::instance().map({now, layers[0]});
    REQUIRE(reading.map);
    CHECK(reading.map->features().size() == 2);
    CHECK(reading.map->fields().size() == 2);

    // Only the chosen object, one file for each layer, and in degrees.
    exportTo(it, it.folder.filePath(QStringLiteral("mapa.shp")));
    CHECK(QFileInfo::exists(it.folder.filePath(QString::fromUtf8("mapa_działki.shp"))));
    CHECK(QFileInfo::exists(it.folder.filePath(QStringLiteral("mapa_0.dbf"))));
    const auto line = now.entities().back().id;
    it.canvas->setSelection(std::span{&line, 1});
    exportTo(it, it.folder.filePath(QStringLiteral("linia.shp")));
    CHECK(QFileInfo::exists(it.folder.filePath(QStringLiteral("linia.prj"))));
    exportTo(it, it.folder.filePath(QStringLiteral("linia.geojson")));
    const auto degrees = readMap({now, {.name = "x", .file = it.folder.filePath(QStringLiteral("linia.geojson")).toStdString()}});
    REQUIRE(degrees);
    CHECK((*degrees)->features().size() == 1);
    CHECK((*degrees)->features()[0].parts[0][0].distanceTo({7500000, 5787995}) < 0.2); // where it was clicked
}

TEST_CASE("The program asks about a map that another program has changed", "[ui][map]") {
    MapWindow it;
    it.add();
    const auto ask = [&] { QMetaObject::invokeMethod(&it.window, "askForChangedMaps", Qt::DirectConnection); };
    ask(); // nothing has changed, so no window opens
    const auto objects = [&] {
        MapWindow::wait();
        return it.window.findChild<QTreeWidget*>(QStringLiteral("mapLayers"))->topLevelItem(0)->text(1);
    };
    const QByteArray one{R"({"type":"Point","crs":{"properties":{"name":"EPSG:2178"}},"coordinates":[7500000,5788000]})"};
    writeFile(it.map, one);
    QString told;
    answer(QMessageBox::No, told);
    ask();
    CHECK(told.contains(QString::fromUtf8("działki.geojson")));
    CHECK(objects() == QStringLiteral("2"));
    ask(); // it was answered
    writeFile(it.map, one + " ");
    answer(QMessageBox::Yes, told);
    ask();
    CHECK(objects() == QStringLiteral("1"));
}

TEST_CASE("Layers come from a QGIS project", "[ui][map]") {
    MapWindow it;
    const QByteArray project = QString::fromUtf8(R"(<!DOCTYPE qgis PUBLIC 'http://mrcc.com/qgis.dtd' 'SYSTEM'>
<qgis version="3.40.1" projectname="">
  <projectCrs><spatialrefsys nativeFormat="Wkt"><wkt>x</wkt><authid>EPSG:2180</authid></spatialrefsys></projectCrs>
  <layer-tree-group>
    <customproperties/>
    <layer-tree-group name="hidden" checked="Qt::Unchecked"><layer-tree-layer id="b" name="B" checked="Qt::Checked"/></layer-tree-group>
    <layer-tree-layer id="photo" name="Photo" checked="Qt::Checked"/>
    <layer-tree-layer id="a" name="A" checked="Qt::Checked"/>
  </layer-tree-group>
  <projectlayers>
    <maplayer type="vector"><id>a</id><datasource>./działki.geojson|geometrytype=Polygon</datasource><layername>Plots</layername>
      <srs><spatialrefsys><authid>EPSG:2178</authid></spatialrefsys></srs><provider encoding="UTF-8">ogr</provider>
      <renderer-v2 type="singleSymbol"><symbols><symbol type="fill"><layer class="SimpleFill"><Option type="Map">
        <Option name="border_width_map_unit_scale" value="3x:0,0"/><Option name="color" value="10,20,30,255,rgb:0.1,0.2,0.3,1"/></Option></layer></symbol></symbols></renderer-v2>
    </maplayer>
    <maplayer type="vector"><id>b</id><datasource>./działki.geojson</datasource><layername>Borders</layername><provider>ogr</provider>
      <renderer-v2><symbols><symbol><layer><prop k="line_color" v="200,100,50,255"/></layer></symbol></symbols></renderer-v2></maplayer>
    <maplayer type="raster"><id>photo</id><datasource>type=xyz</datasource><layername>Photo</layername><provider>wms</provider></maplayer>
  </projectlayers>
</qgis>)").toUtf8();
    SECTION("written as text") {
        it.map = it.folder.filePath(QStringLiteral("mapa.qgs"));
        writeFile(it.map, project);
    }
    SECTION("packed") {
        it.map = it.folder.filePath(QStringLiteral("mapa.qgz"));
        REQUIRE(writeZip(it.map, {{QStringLiteral("mapa.qgd"), "SQLite"}, {QStringLiteral("mapa.qgs"), project}}));
    }
    chooseLayers({0, 1});
    QString told;
    // The second window opens when the first one is closed.
    QTimer::singleShot(200, [&] { answer(QMessageBox::Ok, told); });
    it.add();
    CHECK(told.contains(QStringLiteral("Photo")));
    const auto now = it.saved();
    CHECK(now.coordinateSystem().code == "EPSG:2180"); // that of the project
    const auto& layers = now.mapContents().layers;
    REQUIRE(layers.size() == 2);
    CHECK(layers[0].name == "Borders");
    CHECK_FALSE(layers[0].visible);
    CHECK(layers[0].color == geo::Rgb{200, 100, 50});
    CHECK(layers[1].name == "Plots");
    CHECK(layers[1].visible);
    CHECK(layers[1].color == geo::Rgb{10, 20, 30});
    CHECK(layers[1].system == "EPSG:2178");
    CHECK(layers[1].file == it.folder.filePath(QString::fromUtf8("działki.geojson")).toStdString());
}

TEST_CASE("Plots and buildings come from one GML file", "[ui][map]") {
    MapWindow it;
    it.map = it.folder.filePath(QStringLiteral("egib.gml"));
    const auto object = [](const char* kind, const char* points) {
        return QStringLiteral("<gml:featureMember><egb:%1><egb:numer>24/7</egb:numer><egb:geometria><gml:Polygon srsName=\"urn:ogc:def:crs:EPSG::2178\"><gml:exterior><gml:LinearRing>"
                              "<gml:posList>%2</gml:posList></gml:LinearRing></gml:exterior></gml:Polygon></egb:geometria></egb:%1></gml:featureMember>").arg(QLatin1String{kind}, QLatin1String{points});
    };
    writeFile(it.map, (QStringLiteral("<gml:FeatureCollection>") + object("EGB_Budynek", "5788001 7500001 5788001 7500002 5788002 7500002 5788001 7500001")
                       + object("EGB_DzialkaEwidencyjna", "5788000 7500000 5788000 7500010 5788010 7500010 5788000 7500000") + QStringLiteral("</gml:FeatureCollection>")).toUtf8());
    chooseLayers({0, 1});
    it.add();
    const auto now = it.saved();
    CHECK(now.coordinateSystem().code == "EPSG:2178");
    const auto& layers = now.mapContents().layers;
    REQUIRE(layers.size() == 2);
    CHECK(layers[0].name == "Budynki");
    CHECK(layers[1].name == "Działki");
    CHECK(layers[1].table == "EGB_DzialkaEwidencyjna");
    const auto plots = MapStore::instance().map({now, layers[1]}).map;
    REQUIRE(plots);
    REQUIRE(plots->features().size() == 1);
    CHECK(plots->features()[0].parts[0][1].distanceTo({7500010, 5788000}) < 1e-6);
}
