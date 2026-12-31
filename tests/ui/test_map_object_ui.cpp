// Objects of maps from the internet (WFS), and plots found by their numbers, with a server on this computer.

#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/MapObjectStore.hpp>
#include <pongocad/ui/Plot.hpp>

#include "../../src/ui/src/PlotSearchDialog.hpp"
#include "../../src/ui/src/QgisProject.hpp"

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDeadlineTimer>
#include <QDockWidget>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QUrlQuery>

#include <algorithm>

using namespace pongocad;
using namespace pongocad::ui;
namespace geo = core::geometry;
namespace model = core::model;

namespace {

constexpr double kWest = 637000.0;
constexpr double kSouth = 486000.0;
constexpr int kSide = 100; ///< plots of 10 by 10 metres in a row, and rows

template <typename Condition>
bool eventually(Condition condition) {
    const QDeadlineTimer deadline{8000};
    while (!condition() && !deadline.hasExpired()) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return condition();
}

struct PlotServer {
    QTcpServer server;
    QStringList asked;

    PlotServer() {
        QSettings{}.remove(QStringLiteral("map/allowedServers"));
        REQUIRE(server.listen(QHostAddress::LocalHost));
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
            while (auto* socket = server.nextPendingConnection()) {
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    const auto path = QString::fromLatin1(socket->readAll().split(' ').value(1));
                    asked.append(path);
                    const auto body = answerTo(path);
                    socket->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                    socket->disconnectFromHost();
                });
                QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }
    [[nodiscard]] QString address() const { return QStringLiteral("http://127.0.0.1:%1/wfs").arg(server.serverPort()); }
    [[nodiscard]] qsizetype questions() const { return asked.filter(QStringLiteral("GetFeature")).size(); }

    [[nodiscard]] QByteArray answerTo(const QString& path) const {
        const QUrlQuery query{QUrl{path}};
        const auto value = [&](const char* name) { return query.queryItemValue(QLatin1String{name}); };
        if (value("request") == QLatin1String{"GetParcelByIdOrNr"}) {
            return query.queryItemValue(QStringLiteral("id"), QUrl::FullyDecoded) == QString::fromUtf8("Łąki 7")
                ? "1\nSRID=2180;POLYGON((637000 486000,637010 486000,637010 486010,637000 486010,637000 486000))|0001.7|7|Łąki|Gmina|powiat|śląskie\n"
                : "-1 brak wyników\n";
        }
        if (value("REQUEST") != QLatin1String{"GetFeature"}) {
            return QStringLiteral(R"(<WFS_Capabilities version="2.0.0"><ServiceIdentification><Title>Test</Title></ServiceIdentification><OperationsMetadata>
                <Operation name="GetFeature"><DCP><HTTP><Get xlink:href="%1"/></HTTP></DCP></Operation>
                <Constraint name="ImplementsResultPaging"><DefaultValue>TRUE</DefaultValue></Constraint></OperationsMetadata>
                <FeatureTypeList><FeatureType><Name>ms:dzialki</Name><Title>Plan</Title><DefaultCRS>urn:ogc:def:crs:EPSG::2180</DefaultCRS></FeatureType></FeatureTypeList></WFS_Capabilities>)")
                .arg(address()).toUtf8();
        }
        const auto box = value("BBOX").split(QLatin1Char{','}); // the north first
        const auto within = [&](double low, int i, double south, double north) { return low + 10.0 * i <= north && low + 10.0 * (i + 1) >= south; };
        QByteArray out{"<FeatureCollection>"};
        int skipped = value("STARTINDEX").toInt();
        int left = value("COUNT").toInt();
        for (int row = 0; row < kSide; ++row) {
            for (int column = 0; column < kSide; ++column) {
                if (!within(kSouth, row, box.value(0).toDouble(), box.value(2).toDouble()) || !within(kWest, column, box.value(1).toDouble(), box.value(3).toDouble()) || skipped-- > 0
                    || left-- <= 0) {
                    continue;
                }
                const double x = kWest + 10.0 * column;
                const double y = kSouth + 10.0 * row;
                out += QStringLiteral(R"(<member><dzialki><geom><Polygon srsName="urn:ogc:def:crs:EPSG::2180"><exterior><LinearRing><posList>%1 %2 %1 %4 %3 %4 %3 %2 %1 %2</posList></LinearRing></exterior></Polygon></geom><numer>%5/%6</numer></dzialki></member>)")
                           .arg(y, 0, 'f', 1).arg(x, 0, 'f', 1).arg(y + 10.0, 0, 'f', 1).arg(x + 10.0, 0, 'f', 1).arg(row).arg(column).toUtf8();
            }
        }
        return out + "</FeatureCollection>";
    }
};

model::Document drawing(const PlotServer& server) {
    model::Document out;
    out.setCoordinateSystem({"EPSG:2180", "PL-1992"});
    auto units = out.units();
    units.insertUnit = 6; // metres
    out.setUnits(units);
    model::MapLayer map{.name = "Plan", .file = server.address().toStdString(), .table = "ms:dzialki"};
    map.source = model::MapLayer::Source::Wfs;
    out.setMapContents({{map}, {}});
    return out;
}

geo::BoundingBox part(double from, double size) {
    return {{kWest + from, kSouth + from}, {kWest + from + size, kSouth + from + size}};
}

void rest() {
    const QDeadlineTimer end{600};
    while (!end.hasExpired()) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
}

} // namespace

TEST_CASE("Objects of a service are asked for where they are looked at", "[ui][map][service][wfs]") {
    PlotServer server;
    const auto doc = drawing(server);
    const ObjectSource source{doc, doc.mapContents().layers.front()};
    auto& store = MapObjectStore::instance();
    CHECK_FALSE(store.show(source, part(100, 95)).map);
    rest();
    CHECK(server.asked.isEmpty()); // nobody has allowed it

    MapServiceStore::instance().allow(server.address());
    REQUIRE(eventually([&] { return store.show(source, part(100, 95)).map != nullptr; }));
    const auto reading = store.show(source, part(100, 95));
    CHECK_FALSE(reading.isPart);
    CHECK_FALSE(reading.isLoading);
    CHECK(reading.map->features().size() == 196); // 14 by 14, with some room around
    CHECK(server.questions() == 1);
    CHECK(store.show(source, part(110, 90)).map == reading.map); // a small move needs nothing
    rest();
    CHECK(server.questions() == 1);
    const auto point = part(152, 1).center();
    REQUIRE(objectsAt(doc, doc.mapContents().layers.front(), {point, point}));
    CHECK(objectsAt(doc, doc.mapContents().layers.front(), {point, point})->at(point, 0.1).size() == 1);

    // More than 3000 come in four parts, with a question after the first one whether there are too many.
    REQUIRE(eventually([&] { return store.show(source, part(505, 400)).map != nullptr && !store.show(source, part(505, 400)).isLoading; }));
    CHECK(store.show(source, part(505, 400)).map->features().size() > 2000);
    CHECK_FALSE(store.show(source, part(505, 400)).isPart);
    const auto before = server.questions();
    CHECK(before == 6);

    REQUIRE(eventually([&] { return store.show(source, part(0, 1000)).isPart; }));
    CHECK(server.questions() == before + 2); // the rest of so many is not even asked for
    rest();
    CHECK(server.questions() == before + 2);
    CHECK_FALSE(store.show(source, part(100, 95)).isPart); // what was whole stays

    auto limited = doc;
    auto contents = limited.mapContents();
    contents.area = part(0, 5);
    limited.setMapContents(contents);
    const ObjectSource small{limited, contents.layers.front()};
    REQUIRE(eventually([&] { return store.show(small, part(0, 1000)).map != nullptr; }));
    CHECK(store.show(small, part(0, 1000)).map->features().size() == 1);
}

TEST_CASE("Objects of a service are drawn, taken into the drawing and printed", "[ui][map][service][wfs]") {
    PlotServer server;
    MapServiceStore::instance().allow(server.address());
    auto doc = drawing(server);
    doc.addEntity(geo::LineSegment{{kWest + 100, kSouth + 100}, {kWest + 200, kSouth + 200}});
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("plan.pongo"));
    REQUIRE(io::native::saveFile(doc, toPath(path)));
    const auto saved = io::native::loadFile(toPath(path));
    REQUIRE(saved);
    CHECK(saved->mapContents().layers == doc.mapContents().layers);

    MainWindow window;
    window.resize(1200, 800);
    window.show();
    REQUIRE(window.openDrawingFile(path));
    window.findChild<QDockWidget*>(QStringLiteral("MapPanel"))->show();
    auto* canvas = window.findChild<CanvasWidget*>();
    canvas->zoomTo(part(100, 100));
    auto* rows = window.findChild<QTreeWidget*>(QStringLiteral("mapLayers"));
    const auto& layer = doc.mapContents().layers.front();
    REQUIRE(eventually([&] {
        canvas->grab();
        return rows->topLevelItem(0)->text(1).toInt() > 100;
    }));
    CHECK(objectsAt(doc, layer, part(120, 5)));

    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("_MAPTAKE")));
    for (const auto& corner : {geo::Vec2{kWest + 132, kSouth + 132}, geo::Vec2{kWest + 138, kSouth + 138}}) {
        const auto at = canvas->worldToScreen(corner);
        QMouseEvent move{QEvent::MouseMove, at, canvas->mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier};
        QMouseEvent press{QEvent::MouseButtonPress, at, canvas->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
        QMouseEvent release{QEvent::MouseButtonRelease, at, canvas->mapToGlobal(at), Qt::LeftButton, Qt::NoButton, Qt::NoModifier};
        for (auto* event : {&move, &press, &release}) {
            QApplication::sendEvent(canvas, event);
        }
    }
    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("_QSAVE")));
    const auto taken = io::native::loadFile(toPath(path));
    REQUIRE(taken);
    REQUIRE(taken->entities().size() == 2);
    const auto& plot = *std::ranges::find_if(taken->entities(), [](const auto& one) { return one.data != nullptr; });
    REQUIRE(plot.data);
    CHECK(plot.data->sets.at("Plan").at("numer") == "13/13");

    MapObjectStore::instance().forget(layer.file);
    CHECK(MapObjectStore::instance().showNow({doc, layer}, part(300, 50)));
    CHECK(MapServiceStore::instance().takePrintTroubles().isEmpty());
    server.server.close();
    CHECK_FALSE(MapObjectStore::instance().showNow({doc, layer}, part(700, 50)));
    CHECK(MapServiceStore::instance().takePrintTroubles().size() == 1);
}

TEST_CASE("A plot is found by its number", "[ui][map][service][plots]") {
    PlotServer server;
    PlotSearchDialog dialog{nullptr, server.address()};
    dialog.show();
    auto* words = dialog.findChild<QLineEdit*>(QStringLiteral("plotWords"));
    auto* find = dialog.findChild<QPushButton*>(QStringLiteral("plotFind"));
    auto* list = dialog.findChild<QTreeWidget*>(QStringLiteral("plotList"));
    auto* about = dialog.findChild<QLabel*>(QStringLiteral("plotAbout"));
    CHECK_FALSE(find->isEnabled());
    words->setText(QStringLiteral("Nic 1"));
    CHECK(server.asked.isEmpty());
    find->click();
    REQUIRE(eventually([&] { return about->text().contains(QString::fromUtf8("Nie ma takiej działki")); }));
    CHECK_FALSE(dialog.findChild<QPushButton*>(QStringLiteral("plotDraw"))->isEnabled());

    words->setText(QString::fromUtf8("Łąki 7"));
    find->click();
    REQUIRE(eventually([&] { return list->topLevelItemCount() == 1; }));
    CHECK(list->topLevelItem(0)->text(5) == QString::fromUtf8("śląskie"));
    dialog.findChild<QPushButton*>(QStringLiteral("plotDraw"))->click();
    CHECK(dialog.result() == QDialog::Accepted);
    CHECK(dialog.isToBeDrawn());
    const auto chosen = dialog.chosen();
    CHECK(chosen.system == "EPSG:2180");
    REQUIRE(chosen.features.size() == 1);
    CHECK(chosen.features[0].parts[0].size() == 4);
}

TEST_CASE("A found plot becomes an object with data in the system of the drawing", "[ui][map][service][plots]") {
    io::geo::FeatureSet plots;
    plots.system = "EPSG:2180";
    plots.fields = {{"Identifier", model::DataKind::Text, {}}};
    plots.features.push_back({.kind = io::geo::Feature::Kind::Areas, .parts = {{{637000, 486000}, {637010, 486000}, {637010, 486010}, {637000, 486010}}}, .values = {"0001.7"}});
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("plan.pongo"));
    REQUIRE(io::native::saveFile({}, toPath(path)));
    MainWindow window;
    window.resize(1200, 800);
    window.show();
    REQUIRE(window.openDrawingFile(path));
    window.showPlots(plots, true);
    auto* canvas = window.findChild<CanvasWidget*>();
    CHECK(canvas->viewport().visibleWorldBounds().center().distanceTo({637005, 486005}) < 1.0);
    CHECK(canvas->viewport().visibleWorldBounds().width() < 100.0);
    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("_QSAVE")));
    const auto saved = io::native::loadFile(toPath(path));
    REQUIRE(saved);
    CHECK(saved->coordinateSystem().code == "EPSG:2180");
    REQUIRE(saved->entities().size() == 1);
    REQUIRE(saved->entities().front().data);
    CHECK(saved->entities().front().data->sets.begin()->second.at("Identifier") == "0001.7");

    window.showPlots(plots, false); // only the place
    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("_QSAVE")));
    CHECK(io::native::loadFile(toPath(path))->entities().size() == 1);
}

TEST_CASE("Services with objects come from projects of QGIS", "[ui][map][service][wfs]") {
    const QTemporaryDir folder;
    QFile file{folder.filePath(QStringLiteral("a.qgs"))};
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(R"(<qgis><projectlayers>
      <maplayer><id>1</id><datasource> pagingEnabled='default' srsname='EPSG:2180' typename='ms:dzialki' url='https://a.pl/wfs?map=x&amp;SERVICE=WFS' version='auto'</datasource><layername>Plan</layername><provider encoding="">WFS</provider></maplayer>
      <maplayer><id>2</id><datasource> typename='x' url='https://a:b@a.pl/wfs'</datasource><layername>Tajna</layername><provider>WFS</provider></maplayer>
    </projectlayers></qgis>)");
    file.close();
    const auto project = readQgisProject(file.fileName());
    REQUIRE(project);
    REQUIRE(project->layers.size() == 1);
    CHECK(project->layers[0].file == QStringLiteral("https://a.pl/wfs?map=x"));
    CHECK(project->layers[0].table == "ms:dzialki");
    CHECK(project->layers[0].source == model::MapLayer::Source::Wfs);
    CHECK(project->leftOut == QStringList{QStringLiteral("Tajna")});
}
