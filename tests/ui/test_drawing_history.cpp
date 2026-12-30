// SAVEVERSION: versions of a drawing in a file beside it.

#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CompareDialog.hpp>
#include <pongocad/ui/DrawingHistory.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QCborArray>
#include <QCborMap>
#include <QCborValue>
#include <QDir>
#include <QFile>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTreeWidget>

#include <algorithm>
#include <variant>

using namespace pongocad;
namespace geo = core::geometry;
namespace model = core::model;

namespace {

model::Document lines(int count) {
    model::Document document;
    for (int i = 0; i < count; ++i) {
        document.addEntity(geo::LineSegment{{0, i * 10.0}, {100, i * 10.0}});
    }
    return document;
}

void write(const QString& path, const QByteArray& contents) {
    QFile file{path};
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(contents);
}

QByteArray contentsOf(const QString& path) {
    QFile file{path};
    REQUIRE(file.open(QIODevice::ReadOnly));
    return file.readAll();
}

} // namespace

TEST_CASE("Versions are kept beside the drawing", "[ui][compare][history]") {
    const QTemporaryDir folder;
    const ui::DrawingHistory history{folder.filePath(QStringLiteral("rzut 1.pongo"))};
    CHECK(history.file() == folder.filePath(QStringLiteral("rzut 1.pongohistory")));
    REQUIRE(history.versions());
    CHECK(history.versions()->empty());
    CHECK_FALSE(QFile::exists(history.file())); // looking makes nothing

    REQUIRE(history.add(lines(1), QStringLiteral("Ściany")));
    REQUIRE(history.add(lines(3), QStringLiteral("Okna")));
    const auto versions = history.versions();
    REQUIRE(versions);
    REQUIRE(versions->size() == 2);
    CHECK(versions->front().description == QStringLiteral("Okna"));
    CHECK(versions->back().description == QStringLiteral("Ściany"));
    CHECK(qAbs(versions->front().date.secsTo(QDateTime::currentDateTime())) < 60);
    const auto first = history.load(versions->back());
    REQUIRE(first);
    CHECK(first->document.entities().size() == 1);

    REQUIRE(history.remove(versions->front()));
    REQUIRE(history.versions()->size() == 1);
    CHECK(history.versions()->front().description == QStringLiteral("Ściany"));
    CHECK_FALSE(history.load(versions->front()));
    REQUIRE(history.remove(versions->back()));
    CHECK_FALSE(QFile::exists(history.file()));
}

TEST_CASE("A DXF drawing has a history of its own", "[ui][compare][history]") {
    const QTemporaryDir folder;
    CHECK(ui::DrawingHistory{folder.filePath(QStringLiteral("plan.dxf"))}.file() == folder.filePath(QStringLiteral("plan.dxf.pongohistory")));
}

TEST_CASE("A history that cannot be read is not written over", "[ui][compare][history]") {
    const QTemporaryDir folder;
    const ui::DrawingHistory history{folder.filePath(QStringLiteral("plan.pongo"))};
    const auto newer = QCborMap{{QStringLiteral("pongocad-history"), 2}, {QStringLiteral("versions"), QCborArray{}}}.toCborValue().toCbor();
    for (const auto& contents : {QByteArray{"not a history"}, QByteArray{}, newer}) {
        write(history.file(), contents);
        CHECK_FALSE(history.versions());
        CHECK_FALSE(history.add(lines(1), {}));
        CHECK_FALSE(history.remove({}));
        CHECK(contentsOf(history.file()) == contents);
    }
}

TEST_CASE("A version finds images after the folder has moved", "[ui][compare][history]") {
    const QTemporaryDir folder;
    QDir{folder.path()}.mkpath(QStringLiteral("old"));
    const auto old = folder.filePath(QStringLiteral("old"));
    write(old + QStringLiteral("/map.png"), "picture");
    auto drawing = lines(1);
    model::RasterImage image;
    image.file = (old + QStringLiteral("/map.png")).toStdString();
    image.u = {10, 0};
    image.v = {0, 10};
    drawing.addEntity(image);
    REQUIRE(ui::DrawingHistory{old + QStringLiteral("/plan.pongo")}.add(drawing, {}));

    const auto now = folder.filePath(QStringLiteral("new"));
    REQUIRE(QDir{}.rename(old, now));
    const ui::DrawingHistory history{now + QStringLiteral("/plan.pongo")};
    const auto loaded = history.load(history.versions()->front());
    REQUIRE(loaded);
    const auto& entities = loaded->document.entities();
    const auto read = std::ranges::find_if(entities, [](const auto& entity) { return std::holds_alternative<model::RasterImage>(entity.geometry); });
    REQUIRE(read != entities.end());
    CHECK(QDir::cleanPath(QString::fromStdString(std::get<model::RasterImage>(read->geometry).file)) == now + QStringLiteral("/map.png"));
}

TEST_CASE("SAVEVERSION keeps the drawing on the screen and COMPARE restores it", "[ui][compare][history]") {
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("plan.pongo"));
    REQUIRE(io::native::saveFile(lines(3), ui::toPath(path)));
    const auto saved = contentsOf(path);
    ui::MainWindow window;
    CHECK_FALSE(window.saveVersion(QStringLiteral("nowhere"))); // no file yet
    REQUIRE(window.openDrawingFile(path));
    window.show();
    auto* canvas = window.findChild<ui::CanvasWidget*>();
    REQUIRE(window.saveVersion(QStringLiteral("Trzy linie")));
    CHECK(contentsOf(path) == saved);

    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    };
    const auto objects = [&] {
        canvas->selectAll();
        const auto count = canvas->selectedEntityIds().size();
        canvas->clearSelection();
        return count;
    };
    canvas->selectAll();
    run("_ERASE");
    REQUIRE(objects() == 0);
    const ui::DrawingHistory history{path};
    REQUIRE(window.compareWithVersion(history.versions()->front()));
    const auto* dialog = window.findChild<ui::CompareDialog*>();
    CHECK(dialog->findChild<QTreeWidget*>()->topLevelItem(0)->text(0) == QStringLiteral("Usunięte (3)"));
    dialog->findChild<QPushButton*>(QStringLiteral("takeAll"))->click();
    CHECK(objects() == 3);
}
