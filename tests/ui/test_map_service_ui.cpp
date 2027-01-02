// Maps from the internet under the drawing, with a server on this computer in place of a real one.

#include <pongocad/geodesy/CoordinateSystems.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/AttachPdfDialog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/ImageStore.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/MapServiceStore.hpp>
#include <pongocad/ui/Plot.hpp>
#include <pongocad/ui/ReadPdf.hpp>

#include "../../src/ui/src/MapServiceDialog.hpp"
#include "../../src/ui/src/QgisProject.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string_view>

#include <random>

#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QComboBox>
#include <QDeadlineTimer>
#include <QDockWidget>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPdfWriter>
#include <QPointer>
#include <QPushButton>
#include <QSet>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QUrlQuery>

#include <algorithm>
#include <cmath>
#include <functional>

using namespace pongocad;
using namespace pongocad::ui;
namespace geo = core::geometry;
namespace model = core::model;
using Kind = MapServiceStore::State::Kind;

namespace {

constexpr double kBorder = 7500000.0;   ///< of PL-2000: red to the west of it, blue to the east
constexpr double kBorder1992 = 640000.0; ///< the same in PL-1992, on another map

template <typename Condition>
bool eventually(Condition condition) {
    const QDeadlineTimer deadline{8000};
    while (!condition() && !deadline.hasExpired()) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return condition();
}

QByteArray png(const QImage& image) {
    QByteArray out;
    QBuffer buffer{&out};
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return out;
}

struct MapServer {
    QTcpServer server;
    QStringList asked;
    bool broken{false}; ///< tells of a trouble in place of a picture
    bool isSlow{false}; ///< the first tile asked for waits for answerRest()
    std::function<void()> answerRest{};

    MapServer() {
        REQUIRE(server.listen(QHostAddress::LocalHost));
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
            while (auto* socket = server.nextPendingConnection()) {
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    const auto path = QString::fromLatin1(socket->readAll().split(' ').value(1));
                    asked.append(path);
                    const auto answer = [this, path, to = QPointer{socket}] {
                        if (!to) {
                            return;
                        }
                        const auto body = answerTo(path);
                        to->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                        to->disconnectFromHost();
                    };
                    if (isSlow && !answerRest) {
                        answerRest = answer;
                    } else {
                        answer();
                    }
                });
                QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }
    [[nodiscard]] QString address() const { return QStringLiteral("http://127.0.0.1:%1/wms?map=a").arg(server.serverPort()); }
    [[nodiscard]] qsizetype pictures() const { return asked.filter(QStringLiteral("GetMap")).size(); }

    [[nodiscard]] QByteArray answerTo(const QString& path) const {
        if (path.startsWith(QLatin1String{"/tiles/"})) {
            QImage tile{256, 256, QImage::Format_RGB32};
            tile.fill(Qt::red);
            return png(tile);
        }
        const QUrlQuery query{QUrl{path}};
        if (query.queryItemValue(QStringLiteral("REQUEST")) != QLatin1String{"GetMap"}) {
            return QStringLiteral(R"(<WMS_Capabilities version="1.3.0"><Service><Title>Test</Title><Fees>Za darmo</Fees></Service><Capability>
                <Request><GetMap><Format>image/png</Format><DCPType><HTTP><Get><OnlineResource xlink:href="%1"/></Get></HTTP></DCPType></GetMap></Request>
                <Layer><Title>Mapy</Title><Attribution><Title>Urząd</Title></Attribution>
                  <EX_GeographicBoundingBox><westBoundLongitude>20.9</westBoundLongitude><eastBoundLongitude>21.1</eastBoundLongitude><southBoundLatitude>52.1</southBoundLatitude><northBoundLatitude>52.3</northBoundLatitude></EX_GeographicBoundingBox>
                  <Layer opaque="1"><Name>orto</Name><Title>Ortofotomapa</Title><CRS>EPSG:2178</CRS><CRS>EPSG:2180</CRS></Layer>
                  <Layer opaque="1"><Name>stara</Name><Title>Stara mapa</Title><CRS>EPSG:2180</CRS></Layer>
                  <Layer><Name>foto</Name><Title>Zdjęcie</Title><CRS>EPSG:2178</CRS></Layer>
                  <Layer><Name>plan</Name><Title>Plan</Title><CRS>EPSG:2178</CRS></Layer>
                </Layer></Capability></WMS_Capabilities>)").arg(address().toHtmlEscaped()).toUtf8();
        }
        if (broken) {
            return "<ServiceExceptionReport><ServiceException>Przerwa techniczna</ServiceException></ServiceExceptionReport>";
        }
        const auto box = query.queryItemValue(QStringLiteral("BBOX")).split(QLatin1Char{','}); // the north first
        const bool old = query.queryItemValue(QStringLiteral("CRS")) == QLatin1String{"EPSG:2180"};
        QImage image{query.queryItemValue(QStringLiteral("WIDTH")).toInt(), query.queryItemValue(QStringLiteral("HEIGHT")).toInt(), QImage::Format_RGB32};
        const auto layer = query.queryItemValue(QStringLiteral("LAYERS"));
        if (layer == QLatin1String{"foto"} || layer == QLatin1String{"plan"}) { // dark, and only the first with the noise of a photo
            std::mt19937 random{7};
            for (int y = 0; y < image.height(); ++y) {
                for (int x = 0; x < image.width(); ++x) {
                    const auto part = [&] { return layer == QLatin1String{"foto"} ? static_cast<int>(random() % 60) : 30; };
                    image.setPixelColor(x, y, QColor{part(), part(), part()});
                }
            }
            return png(image);
        }
        image.fill(Qt::blue);
        const double west = box.value(1).toDouble();
        const double east = box.value(3).toDouble();
        const double border = ((old ? kBorder1992 : kBorder) - west) / (east - west) * image.width();
        QPainter{&image}.fillRect(QRectF{0.0, 0.0, std::clamp(border, 0.0, static_cast<double>(image.width())), static_cast<double>(image.height())}, Qt::red);
        return png(image);
    }
};

model::Document drawing(const MapServer& server, const char* layer = "orto") {
    model::Document out;
    out.setCoordinateSystem({"EPSG:2178", "PL-2000"});
    auto units = out.units();
    units.insertUnit = 6; // metres
    out.setUnits(units);
    model::MapLayer map{.name = "Orto", .file = server.address().toStdString(), .table = layer};
    map.source = model::MapLayer::Source::Wms;
    out.setMapContents({{map}, {}});
    return out;
}

/// Forgets what earlier tests have allowed; every server has a port of its own, so nothing else is shared.
void forbidAll() {
    QSettings{}.remove(QStringLiteral("map/allowedServers"));
}

bool isRed(const QColor& c) {
    return c.red() > 180 && c.blue() < 80;
}
bool isBlue(const QColor& c) {
    return c.blue() > 180 && c.red() < 80;
}

QColor colorAt(CanvasWidget& canvas, const geo::Vec2& world) {
    const auto image = canvas.grab().toImage();
    return image.pixelColor((canvas.worldToScreen(world) * image.devicePixelRatio()).toPoint());
}

QTreeWidget* rowsOf(MainWindow& window) {
    return window.findChild<QTreeWidget*>(QStringLiteral("mapLayers"));
}

} // namespace

TEST_CASE("A map from the internet is added and drawn in its place", "[ui][map][service]") {
    forbidAll();
    MapServer server;
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("plan.pongo"));
    REQUIRE(io::native::saveFile({}, toPath(path)));
    MainWindow window;
    window.resize(1200, 800);
    window.show();
    REQUIRE(window.openDrawingFile(path));
    CHECK(server.asked.isEmpty());

    QTimer::singleShot(0, [&] {
        auto* dialog = qobject_cast<MapServiceDialog*>(QApplication::activeModalWidget());
        REQUIRE(dialog != nullptr);
        dialog->findChild<QComboBox*>(QStringLiteral("serviceAddress"))->setEditText(server.address() + QStringLiteral("&REQUEST=GetCapabilities"));
        dialog->findChild<QPushButton*>(QStringLiteral("serviceConnect"))->click();
        auto* layers = dialog->findChild<QTreeWidget*>(QStringLiteral("serviceLayers"));
        REQUIRE(eventually([&] { return layers->topLevelItemCount() == 1; }));
        CHECK(dialog->findChild<QLabel*>(QStringLiteral("serviceAbout"))->text().contains(QStringLiteral("Za darmo")));
        CHECK(dialog->chosen().empty());
        REQUIRE(layers->topLevelItem(0)->childCount() == 4);
        layers->topLevelItem(0)->child(0)->setCheckState(0, Qt::Checked);
        dialog->accept();
    });
    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("_MAPSERVICE")));

    auto* canvas = window.findChild<CanvasWidget*>();
    REQUIRE(eventually([&] { return canvas->viewport().visibleWorldBounds().width() < 40000.0; })); // it shows the whole map
    REQUIRE(eventually([&] {
        const auto middle = canvas->viewport().visibleWorldBounds().center();
        return isRed(colorAt(*canvas, {kBorder1992 - 500.0, middle.y})) && isBlue(colorAt(*canvas, {kBorder1992 + 500.0, middle.y}));
    }));
    CHECK(rowsOf(window)->topLevelItem(0)->text(1) == QStringLiteral("obraz"));
    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("_QSAVE")));
    const auto saved = io::native::loadFile(toPath(path));
    REQUIRE(saved);
    CHECK(saved->coordinateSystem().code == "EPSG:2180"); // an empty drawing goes where the map is
    REQUIRE(saved->mapContents().layers.size() == 1);
    const auto& layer = saved->mapContents().layers.front();
    CHECK(layer.name == "Ortofotomapa");
    CHECK(layer.file == server.address().toStdString());
    CHECK(layer.table == "orto");
    CHECK(layer.source == model::MapLayer::Source::Wms);
}

TEST_CASE("A drawing from somebody else connects only when it is allowed", "[ui][map][service]") {
    forbidAll();
    MapServer server;
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("obcy.pongo"));
    REQUIRE(io::native::saveFile(drawing(server), toPath(path)));
    MainWindow window;
    window.resize(1200, 800);
    window.show();
    QString told;
    const auto answer = [&](QMessageBox::StandardButton button) {
        QTimer::singleShot(50, [&, button] {
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                told = box->text();
                box->button(button)->click();
            }
        });
    };
    answer(QMessageBox::No);
    REQUIRE(window.openDrawingFile(path));
    REQUIRE(eventually([&] { return !told.isEmpty(); }));
    CHECK(told.contains(QStringLiteral("127.0.0.1:%1").arg(server.server.serverPort())));
    window.findChild<QDockWidget*>(QStringLiteral("MapPanel"))->show();
    QApplication::processEvents();
    CHECK(rowsOf(window)->topLevelItem(0)->text(1) == QString::fromUtf8("brak połączenia"));
    window.grab();
    QDeadlineTimer rest{600};
    while (!rest.hasExpired()) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    CHECK(server.asked.isEmpty());

    rowsOf(window)->setCurrentItem(rowsOf(window)->topLevelItem(0));
    window.findChild<QAction*>(QStringLiteral("mapAgain"))->trigger(); // it says to what it connects
    CHECK(eventually([&] { return server.pictures() > 0; }));
    CHECK(MapServiceStore::isAllowed(server.address()));
}

TEST_CASE("The view asks for a map once it rests, and not again for the same", "[ui][map][service]") {
    forbidAll();
    MapServer server;
    auto& store = MapServiceStore::instance();
    store.allow(server.address());
    const auto doc = drawing(server);
    const ServiceSource source{doc, doc.mapContents().layers.front()};
    const geo::BoundingBox seen{{kBorder - 100.0, 5788000.0}, {kBorder + 100.0, 5788100.0}};
    REQUIRE(eventually([&] { return store.state(source).service != nullptr; }));
    for (int i = 5; i >= 0; --i) { // it is being moved
        CHECK_FALSE(store.picture(source, {seen.min + geo::Vec2{100.0 * i, 0}, seen.max + geo::Vec2{100.0 * i, 0}}, 4.0));
        QApplication::processEvents();
    }
    REQUIRE(eventually([&] { return store.picture(source, seen, 4.0) != nullptr; }));
    CHECK(server.pictures() == 1);
    CHECK(store.picture(source, seen.inflated(2.0), 4.0) != nullptr); // it has some room around
    CHECK(server.pictures() == 1);
    const auto finer = seen.inflated(-40.0);
    CHECK(store.picture(source, finer, 16.0) != nullptr); // the old one until the new one is here
    CHECK(eventually([&] { return server.pictures() == 2; }));
    CHECK(store.state(source).trouble.isEmpty());
}

TEST_CASE("A photo moved a little asks only for what is missing beside it", "[ui][map][service]") {
    forbidAll();
    MapServer server;
    auto& store = MapServiceStore::instance();
    store.allow(server.address());
    const bool isTurned = GENERATE(false, true); // the service has another system than the drawing
    const auto doc = drawing(server, isTurned ? "stara" : "orto");
    const ServiceSource source{doc, doc.mapContents().layers.front()};
    const geo::BoundingBox seen{{kBorder - 100.0, 5788000.0}, {kBorder + 100.0, 5788100.0}};
    REQUIRE(eventually([&] { return store.state(source).service != nullptr; }));
    REQUIRE(eventually([&] { return store.picture(source, seen, 4.0) != nullptr; }));
    REQUIRE(server.pictures() == 1);
    const auto isOver = [&](const geo::BoundingBox& box) {
        const auto picture = store.picture(source, box, 4.0);
        return picture && picture->box.min.x <= box.min.x && picture->box.max.x >= box.max.x && picture->box.min.y <= box.min.y && picture->box.max.y >= box.max.y;
    };
    const auto pixelsOf = [](const QString& path) {
        const QUrlQuery query{QUrl{path}};
        return query.queryItemValue(QStringLiteral("WIDTH")).toInt() * query.queryItemValue(QStringLiteral("HEIGHT")).toInt();
    };
    const auto whole = pixelsOf(server.asked.last());

    const geo::Vec2 by{60.0, 20.0};
    const geo::BoundingBox moved{seen.min + by, seen.max + by};
    REQUIRE(eventually([&] { return isOver(moved); }));
    REQUIRE(server.pictures() > 1);
    int added = 0;
    for (qsizetype i = server.asked.size() - server.pictures() + 1; i < server.asked.size(); ++i) {
        added += pixelsOf(server.asked[i]);
    }
    CHECK(added < whole * 6 / 10);
    const auto picture = store.picture(source, moved, 4.0);
    const auto color = [&](double x, double y) {
        return picture->image.pixelColor(static_cast<int>((x - picture->box.min.x) / picture->box.width() * picture->image.width()),
                                         static_cast<int>((picture->box.max.y - y) / picture->box.height() * picture->image.height()));
    };
    for (double y = moved.min.y + 1.0; y < moved.max.y; y += 1.0) { // no gap between the old and the new
        for (double x = moved.min.x + 1.0; x < moved.max.x; x += 1.0) {
            const bool isRight = isTurned ? isRed(color(x, y)) || isBlue(color(x, y)) // the border of the other map is elsewhere
                                          : std::abs(x - kBorder) <= 1.0 || (x < kBorder ? isRed(color(x, y)) : isBlue(color(x, y)));
            if (!isRight) {
                FAIL("a wrong colour at " << x - kBorder << ", " << y);
            }
        }
    }
}

TEST_CASE("Tiles are shown as they come, and not when the last one is here", "[ui][map][service]") {
    forbidAll();
    MapServer server;
    server.isSlow = true;
    auto& store = MapServiceStore::instance();
    store.allow(server.address());
    model::Document doc;
    doc.setCoordinateSystem({"EPSG:3857", "Web"});
    auto units = doc.units();
    units.insertUnit = 6; // metres
    doc.setUnits(units);
    model::MapLayer map{.name = "Kafelki", .file = QStringLiteral("http://127.0.0.1:%1/tiles/{z}/{x}/{y}.png").arg(server.server.serverPort()).toStdString()};
    map.source = model::MapLayer::Source::Tiles;
    const ServiceSource described{doc, map};
    REQUIRE(eventually([&] { return store.state(described).service != nullptr; }));
    map.table = store.state(described).service->layers.front().name;
    const ServiceSource source{doc, map};
    const geo::BoundingBox seen{{2338000.0, 6840000.0}, {2340000.0, 6841500.0}};
    REQUIRE(eventually([&] { return store.picture(source, seen, 0.4) == nullptr && store.soFar(source, seen, 0.4) != nullptr; }));
    REQUIRE(server.asked.size() > 2);
    const auto part = store.soFar(source, seen, 0.4);
    CHECK_FALSE(part->whole);
    CHECK(part->came.size() == static_cast<std::size_t>(server.asked.size()) - 1);
    REQUIRE(server.answerRest);
    server.answerRest();
    REQUIRE(eventually([&] { return store.picture(source, seen, 0.4) != nullptr; }));
    CHECK(store.soFar(source, seen, 0.4) == nullptr);
    CHECK(store.picture(source, seen, 0.4)->whole);

    const auto asked = server.asked.size();
    const geo::BoundingBox moved{seen.min + geo::Vec2{600.0, 0.0}, seen.max + geo::Vec2{600.0, 0.0}};
    REQUIRE(eventually([&] { const auto picture = store.picture(source, moved, 0.4); return picture && picture->box.max.x >= moved.max.x; }));
    const auto tiles = server.asked;
    CHECK(QSet<QString>{tiles.begin(), tiles.end()}.size() == tiles.size()); // none is asked for twice
    CHECK(tiles.size() - asked < asked);
}

TEST_CASE("A map of another system is turned to that of the drawing", "[ui][map][service]") {
    forbidAll();
    MapServer server;
    auto& store = MapServiceStore::instance();
    store.allow(server.address());
    const auto doc = drawing(server, "stara");
    const ServiceSource source{doc, doc.mapContents().layers.front()};
    const auto way = geodesy::Conversion::between("EPSG:2180", "EPSG:2178", 1.0);
    REQUIRE(way);
    const auto low = (*way)({kBorder1992, 485000.0});
    const auto high = (*way)({kBorder1992, 487000.0});
    REQUIRE((low && high));
    CHECK(std::abs(low->x - high->x) > 5.0); // the border is askew here
    const geo::BoundingBox seen{{low->x - 1500.0, low->y}, {low->x + 1500.0, high->y}};
    const auto picture = store.pictureNow(source, seen, 0.5);
    REQUIRE(picture);
    CHECK(store.takePrintTroubles().isEmpty());
    const auto color = [&](const geo::Vec2& at) {
        return picture->image.pixelColor(static_cast<int>((at.x - picture->box.min.x) / picture->box.width() * picture->image.width()),
                                         static_cast<int>((picture->box.max.y - at.y) / picture->box.height() * picture->image.height()));
    };
    for (const auto& at : {*low + geo::Vec2{0, 10}, *high - geo::Vec2{0, 10}}) {
        CHECK(isRed(color(at - geo::Vec2{6, 0})));
        CHECK(isBlue(color(at + geo::Vec2{6, 0})));
    }
}

TEST_CASE("Maps from the internet are printed, or it is told why not", "[ui][map][service][plot]") {
    forbidAll();
    MapServer server;
    auto& store = MapServiceStore::instance();
    auto doc = drawing(server);
    doc.addEntity(geo::LineSegment{{kBorder - 100, 5788000}, {kBorder + 100, 5788100}});
    model::Layout sheet;
    const auto page = modelPage(doc, sheet, std::nullopt);
    const auto print = [&] {
        QImage paper{qRound(sheet.width * 4), qRound(sheet.height * 4), QImage::Format_RGB32};
        paper.fill(Qt::white);
        QPainter painter{&paper};
        paintPage(painter, doc, page, 4.0);
        return paper;
    };
    const auto left = [](const QImage& paper) { return paper.pixelColor(paper.width() / 4, paper.height() / 2 - 40); };
    const auto right = [](const QImage& paper) { return paper.pixelColor(paper.width() * 3 / 4, paper.height() / 2 + 40); };
    auto paper = print();
    CHECK(left(paper) == QColor{Qt::white});
    CHECK(store.takePrintTroubles().size() == 1); // not allowed
    CHECK(server.asked.isEmpty());

    store.allow(server.address());
    server.broken = true;
    print();
    CHECK(store.takePrintTroubles().join(QLatin1Char{' '}).contains(QStringLiteral("Przerwa techniczna")));
    server.broken = false;
    store.forget(server.address().toStdString());
    paper = print();
    CHECK(isRed(left(paper)));
    CHECK(isBlue(right(paper)));
    CHECK(store.takePrintTroubles().isEmpty());
}

TEST_CASE("A scanned page of a PDF lets the photo under it be seen", "[ui][map][service][pdf]") {
    if (!canReadPdf()) {
        SKIP("built without reading PDF files");
    }
    forbidAll();
    MapServer server;
    MapServiceStore::instance().allow(server.address());
    const QTemporaryDir folder;
    const auto file = folder.filePath(QStringLiteral("szkic.pdf"));
    {
        QPdfWriter writer{file};
        writer.setPageSize(QPageSize{QPageSize::A4});
        writer.setPageMargins({});
        QPainter painter{&writer};
        const auto page = painter.viewport();
        painter.fillRect(page, Qt::white); // the paper of a scan
        painter.fillRect(QRect{0, 0, page.width(), page.height() / 4}, Qt::black);
        painter.drawText(page, Qt::AlignCenter, QStringLiteral("Skala 1:500"));
    }
    auto doc = drawing(server);
    const auto pages = pdfPages(file);
    REQUIRE(pages);
    const AttachPdfDialog dialog{file, *pages, doc.units(), 400.0};
    auto sketch = dialog.image();
    CHECK(std::abs(sketch.width() - 105.0) < 1.0); // the scale was read
    sketch.position = {kBorder - 150, 5788000};
    sketch.fade = 0;
    doc.addEntity(sketch);

    core::commands::UndoStack undo;
    CanvasWidget canvas;
    canvas.setDocumentAndUndoStack(&doc, &undo);
    canvas.resize(800, 600);
    canvas.show();
    canvas.zoomTo({{kBorder - 200, 5787950}, {kBorder + 100, 5788170}});
    CHECK(eventually([&] { return isRed(colorAt(canvas, {kBorder - 20, 5788080})); }));
    const geo::Vec2 band{kBorder - 100, 5788135};
    CHECK(eventually([&] { return colorAt(canvas, band).red() < 40; }));
    const auto paper = colorAt(canvas, {kBorder - 100, 5788030});
    CHECK(paper.red() > 180);
    CHECK(paper.blue() > 90); // lighter than the photo alone, as under tracing paper
    CHECK(paper.blue() < 180);
}

TEST_CASE("A photo keeps its colours on a dark background, also when the service does not say that it is one", "[ui][map][service]") {
    forbidAll();
    MapServer server;
    MapServiceStore::instance().allow(server.address());
    const QTemporaryDir folder;
    for (const auto* layer : {"foto", "plan"}) {
        const auto path = folder.filePath(QStringLiteral("%1.pongo").arg(QLatin1String{layer}));
        auto doc = drawing(server, layer);
        doc.addEntity(geo::LineSegment{{kBorder - 100.0, 5788000.0}, {kBorder + 100.0, 5788100.0}});
        REQUIRE(io::native::saveFile(doc, toPath(path)));
        MainWindow window;
        window.resize(1200, 800);
        window.show();
        REQUIRE(window.openDrawingFile(path));
        auto* canvas = window.findChild<CanvasWidget*>();
        const ServiceSource source{doc, doc.mapContents().layers.front()};
        const geo::Vec2 place{kBorder - 60.0, 5788080.0}; // away from the line
        const auto background = colorAt(*canvas, place);
        REQUIRE(eventually([&] { return colorAt(*canvas, place) != background; }));
        const bool photo = std::string_view{layer} == "foto";
        CHECK(MapServiceStore::instance().isPhoto(source) == photo);
        CHECK((colorAt(*canvas, place).lightness() < 80) == photo); // else dark lines would be lost
    }
}

TEST_CASE("Addresses that cannot be used are told", "[ui][map][service]") {
    CHECK(MapServiceStore::troubleOf(QStringLiteral("https://a.pl/wms")).isEmpty());
    CHECK_FALSE(MapServiceStore::troubleOf(QStringLiteral("https://jan:haslo@a.pl/wms")).isEmpty());
    CHECK_FALSE(MapServiceStore::troubleOf(QStringLiteral("file:///C:/a.xml")).isEmpty());
    CHECK_FALSE(MapServiceStore::troubleOf(QStringLiteral("a.pl/wms")).isEmpty());
    CHECK(MapServiceStore::serverOf(QStringLiteral("https://A.pl:8080/x")) == QStringLiteral("a.pl:8080"));
}

TEST_CASE("Services of a QGIS project are layers too", "[ui][map][service]") {
    const QTemporaryDir folder;
    QFile file{folder.filePath(QStringLiteral("a.qgs"))};
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(R"(<qgis><projectlayers>
      <maplayer><id>1</id><datasource>contextualWMSLegend=0&amp;crs=EPSG:2180&amp;format=image/png&amp;layers=dzialki&amp;layers=numery&amp;styles=&amp;styles=duze&amp;url=https://a.pl/wms?map%3Dx</datasource><layername>KIEG</layername><provider>wms</provider></maplayer>
      <maplayer><id>2</id><datasource>crs=EPSG:2180&amp;layers=ORTO&amp;styles=default&amp;tileMatrixSet=PL&amp;url=https://a.pl/wmts?SERVICE%3DWMTS%26REQUEST%3DGetCapabilities</datasource><layername>Orto</layername><provider>wms</provider></maplayer>
      <maplayer><id>3</id><datasource>type=xyz&amp;url=https://tile.openstreetmap.org/%7Bz%7D/%7Bx%7D/%7By%7D.png&amp;zmax=19</datasource><layername>OSM</layername><provider>wms</provider></maplayer>
      <maplayer><id>4</id><datasource>url=https://a:b@a.pl/wms&amp;layers=x</datasource><layername>Tajna</layername><provider>wms</provider></maplayer>
    </projectlayers></qgis>)");
    file.close();
    const auto project = readQgisProject(file.fileName());
    REQUIRE(project);
    using Source = model::MapLayer::Source;
    const auto& layers = project->layers;
    REQUIRE(layers.size() == 4);
    CHECK(layers[0].table == "numery");
    CHECK(layers[0].style == "duze");
    CHECK(layers[0].source == Source::Wms);
    CHECK(layers[0].file == QStringLiteral("https://a.pl/wms?map=x"));
    CHECK(layers[1].table == "dzialki");
    CHECK(layers[2].source == Source::Wmts);
    CHECK(layers[2].file == QStringLiteral("https://a.pl/wmts"));
    CHECK(layers[3].source == Source::Tiles);
    CHECK(layers[3].file == QStringLiteral("https://tile.openstreetmap.org/{z}/{x}/{y}.png"));
    CHECK(project->leftOut == QStringList{QStringLiteral("Tajna")});
}
