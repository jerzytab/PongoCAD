// Pictures under the drawing: where they lie, how they look, the windows.

#include <pongocad/core/commands/Images.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/ui/AttachImageDialog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/ImageStore.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/Plot.hpp>
#include <pongocad/ui/ReferencesDialog.hpp>
#include <pongocad/ui/WorldFile.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QColor>
#include <QDataStream>
#include <QDoubleSpinBox>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QTemporaryDir>
#include <QTreeWidget>

#include <string>

using namespace pongocad;
namespace geo = core::geometry;
namespace model = core::model;

namespace {

struct Folder {
    QTemporaryDir folder;

    [[nodiscard]] QString file(const char* name) const { return folder.filePath(QString::fromUtf8(name)); }
    /// Red on the left, blue on the right.
    [[nodiscard]] QString picture(const char* name, int wide = 200, int high = 100, const char* format = "PNG") const {
        QImage image{wide, high, QImage::Format_RGB32};
        image.fill(QColor{255, 0, 0});
        QPainter{&image}.fillRect(wide / 2, 0, wide / 2, high, QColor{0, 0, 255});
        REQUIRE(image.save(file(name), format));
        return file(name);
    }
    void write(const char* name, const QByteArray& content) const {
        QFile out{file(name)};
        REQUIRE(out.open(QIODevice::WriteOnly));
        out.write(content);
    }
};

model::RasterImage placed(const QString& file) {
    model::RasterImage image;
    image.file = file.toStdString();
    image.pixelsWide = 200;
    image.pixelsHigh = 100;
    image.u = {200.0, 0.0};
    image.v = {0.0, 100.0};
    return image;
}

bool isNear(const QColor& a, const QColor& b, int by = 12) {
    return std::abs(a.red() - b.red()) <= by && std::abs(a.green() - b.green()) <= by && std::abs(a.blue() - b.blue()) <= by;
}

/// The model on a sheet of 200 by 100 mm, one pixel a millimetre.
QImage printed(const model::Document& document) {
    QImage out{200, 100, QImage::Format_RGB32};
    out.fill(Qt::white);
    QPainter painter{&out};
    model::Layout sheet;
    sheet.width = 200.0;
    sheet.height = 100.0;
    ui::paintPage(painter, document, {sheet, model::SheetView{geo::Vec2{100.0, 50.0}, 200.0, 100.0, geo::Vec2{100.0, 50.0}, 1.0}}, 1.0);
    return out;
}

/// The smallest TIFF header with the tags of coordinates.
QByteArray geoTiff(quint16 rasterType) {
    QByteArray out;
    QDataStream s{&out, QIODevice::WriteOnly};
    s.setByteOrder(QDataStream::LittleEndian);
    out.append("II");
    s.device()->seek(2);
    constexpr quint32 kData = 8 + 2 + 3 * 12 + 4;
    s << quint16{42} << quint32{8} << quint16{3};
    s << quint16{33550} << quint16{12} << quint32{3} << kData;
    s << quint16{33922} << quint16{12} << quint32{6} << quint32{kData + 24};
    s << quint16{34735} << quint16{3} << quint32{8} << quint32{kData + 72} << quint32{0};
    for (const double value : {0.5, 0.5, 0.0, 0.0, 0.0, 0.0, 1000.0, 2000.0, 0.0}) {
        s << value;
    }
    for (const quint16 value : {quint16{1}, quint16{1}, quint16{0}, quint16{1}, quint16{1025}, quint16{0}, quint16{1}, rasterType}) {
        s << value;
    }
    return out;
}

} // namespace

TEST_CASE("Scan is placed by the file with its coordinates", "[ui][images]") {
    const Folder folder;
    const QSize size{200, 100};
    CHECK_FALSE(ui::placeOfPicture(folder.file("skan.tif"), size));
    folder.write("skan.tfw", "0.5\r\n0\r\n0\r\n-0.5\r\n1000.25\r\n1999.75\r\n");
    auto place = ui::placeOfPicture(folder.file("skan.tif"), size);
    REQUIRE(place);
    CHECK(place->source == QStringLiteral("skan.tfw"));
    CHECK(geo::areClose(place->position, {1000.0, 1950.0}));
    CHECK(geo::areClose(place->u, {100.0, 0.0}));
    CHECK(geo::areClose(place->v, {0.0, 50.0}));
    CHECK(ui::placeOfPicture(folder.file("skan.tiff"), size));

    folder.write("plan.jgw", "0,0 0,5 0,5 0,0 10,0 20,0"); // turned, with decimal commas
    place = ui::placeOfPicture(folder.file("plan.jpg"), size);
    REQUIRE(place);
    CHECK(geo::areClose(place->u, {0.0, 100.0}));
    CHECK(geo::areClose(place->v, {-50.0, 0.0}));

    folder.write("zly.pgw", "0.5 0 0 -0.5 1000");
    CHECK_FALSE(ui::placeOfPicture(folder.file("zly.png"), size));
    folder.write("zero.pgw", "0 0 0 0 1000 1000");
    CHECK_FALSE(ui::placeOfPicture(folder.file("zero.png"), size));
}

TEST_CASE("GeoTIFF is placed by its own coordinates", "[ui][images]") {
    const Folder folder;
    folder.write("a.tif", geoTiff(1));
    folder.write("b.tif", geoTiff(2));
    const auto corners = ui::placeOfPicture(folder.file("a.tif"), {200, 100});
    REQUIRE(corners);
    CHECK(geo::areClose(corners->position, {1000.0, 1950.0}));
    CHECK(geo::areClose(corners->u, {100.0, 0.0}));
    const auto middles = ui::placeOfPicture(folder.file("b.tif"), {200, 100});
    REQUIRE(middles);
    CHECK(geo::areClose(middles->position, {999.75, 1950.25}));
    folder.write("c.tif", geoTiff(1).left(60)); // cut short
    CHECK_FALSE(ui::placeOfPicture(folder.file("c.tif"), {200, 100}));
}

TEST_CASE("Kinds of pictures are read", "[ui][images]") {
    const Folder folder;
    for (const auto& [name, format] : {std::pair{"a ąę.png", "PNG"}, std::pair{"a.jpg", "JPG"}, std::pair{"a.bmp", "BMP"}}) {
        CAPTURE(name);
        const auto file = folder.picture(name, 300, 80, format);
        CHECK(ui::pictureSize(file) == QSize{300, 80});
        auto& store = ui::ImageStore::instance();
        (void)store.pieces(file, QRect{0, 0, 300, 80}, 1.0);
        store.waitForAll();
        const auto pieces = store.pieces(file, QRect{0, 0, 300, 80}, 1.0);
        REQUIRE_FALSE(pieces.empty());
        CHECK(isNear(pieces.front().image.pixelColor(2, 2), {255, 0, 0}));
    }
    folder.write("zly.png", "to nie obraz");
    CHECK_FALSE(ui::pictureSize(folder.file("zly.png")));
    CHECK_FALSE(ui::pictureSize(folder.file("nie_ma.png")));
}

TEST_CASE("Picture is printed with its fade and clip, under the lines", "[ui][images]") {
    const Folder folder;
    auto image = placed(folder.picture("skan.png"));
    model::Document document;
    const auto id = document.addEntity(geo::LineSegment{{0.0, 50.0}, {200.0, 50.0}}, model::LayerId{0}, model::ColorRgb{0, 255, 0});
    REQUIRE(id.value != 0);
    document.addEntity(image);
    auto page = printed(document);
    CHECK(isNear(page.pixelColor(20, 20), {255, 0, 0}));
    CHECK(isNear(page.pixelColor(180, 80), {0, 0, 255}));
    CHECK_FALSE(isNear(page.pixelColor(20, 49), {255, 0, 0}));

    auto entity = document.entities().back();
    image.fade = 50;
    image.clip.outline = {{0.0, 0.0}, {0.5, 0.0}, {0.5, 1.0}, {0.0, 1.0}};
    entity.geometry = image;
    document.updateEntity(entity);
    page = printed(document);
    CHECK(isNear(page.pixelColor(20, 20), {255, 128, 128}));
    CHECK(isNear(page.pixelColor(180, 80), Qt::white));

    REQUIRE(ui::writePdf(folder.file("skan.pdf"), document, ui::modelPage(document, model::Layout{}, std::nullopt)));
    QFile pdf{folder.file("skan.pdf")};
    REQUIRE(pdf.open(QIODevice::ReadOnly));
    CHECK(pdf.readAll().contains("/Image"));
}

TEST_CASE("Canvas shows a picture when it is read, and a frame when it is gone", "[ui][images]") {
    const Folder folder;
    const auto file = folder.picture("ekran.png");
    model::Document document;
    document.addEntity(placed(file));
    core::commands::UndoStack undo;
    ui::CanvasWidget canvas;
    canvas.setDocumentAndUndoStack(&document, &undo);
    canvas.resize(400, 300);
    const auto shot = [&] {
        (void)canvas.grab();
        ui::ImageStore::instance().waitForAll();
        QCoreApplication::processEvents();
        return canvas.grab().toImage();
    };
    (void)canvas.grab();
    canvas.zoomExtents();
    auto seen = shot();
    CHECK(isNear(seen.pixelColor(seen.width() * 3 / 10, seen.height() / 2 + 7), {255, 0, 0}));
    REQUIRE(QFile::remove(file));
    ui::ImageStore::instance().forget(file);
    seen = shot();
    CHECK_FALSE(isNear(seen.pixelColor(seen.width() * 3 / 10, seen.height() / 2 + 7), {255, 0, 0}, 60));
}

TEST_CASE("Attach window offers the coordinates of the picture", "[ui][images]") {
    const Folder folder;
    const auto file = folder.picture("skan.png");
    const ui::AttachImageDialog plain{file, {200, 100}, std::nullopt, 50.0, {}};
    CHECK(plain.pickPosition());
    CHECK(geo::areClose(plain.image().u, {50.0, 0.0}));
    CHECK(geo::areClose(plain.image().v, {0.0, 25.0}));
    CHECK(plain.image().fade == 40);
    const ui::AttachImageDialog known{file, {200, 100}, ui::PicturePlace{{5.0, 6.0}, {70.0, 0.0}, {0.0, 35.0}, {}}, 50.0, {}};
    CHECK_FALSE(known.pickPosition());
    CHECK(known.locked());
    const auto* width = known.findChild<QDoubleSpinBox*>(QStringLiteral("imageWidth"));
    CHECK(width->value() == 70.0);
    known.findChild<QRadioButton*>(QStringLiteral("imagePick"))->setChecked(true);
    CHECK(geo::areClose(known.image().u, {50.0, 0.0}));
    known.findChild<QRadioButton*>(QStringLiteral("imageOwnPlace"))->setChecked(true);
    CHECK(geo::areClose(known.image().position, {5.0, 6.0}));
    CHECK(geo::areClose(known.image().u, {70.0, 0.0}));
}

TEST_CASE("Window fits and clips a picture of an opened drawing", "[ui][images]") {
    const Folder folder;
    model::Document document;
    document.addEntity(placed(folder.picture("skan.png")));
    REQUIRE(ui::saveDrawing(document, ui::toPath(folder.file("plan.pongo"))));
    ui::MainWindow window;
    REQUIRE(window.openDrawingFile(folder.file("plan.pongo")));
    auto* canvas = window.findChild<ui::CanvasWidget*>();
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    };
    run("DOPASUJOBRAZ");
    CHECK(canvas->activeDrawTool() == tools::ToolKind::AlignImage);
    for (const char* point : {"0,0", "10,10", "200,0", "410,10"}) {
        REQUIRE(canvas->submitToolInput(QString::fromLatin1(point)));
    }
    run("PRZYTNIJOBRAZ");
    REQUIRE(canvas->submitToolInput(QStringLiteral("10,10")));
    REQUIRE(canvas->submitToolInput(QStringLiteral("210,110")));
    run("ZAPISZ");
    const auto saved = ui::loadDrawing(ui::toPath(folder.file("plan.pongo")));
    REQUIRE(saved);
    CHECK(saved->missingReferences.isEmpty());
    const auto& image = std::get<model::RasterImage>(saved->document.entities().front().geometry);
    CHECK(geo::areClose(image.u, {400.0, 0.0}));
    CHECK(geo::areClose(image.boundingBox().max, {210.0, 110.0}));

    REQUIRE(QFile::remove(folder.file("skan.png")));
    const auto lost = ui::loadDrawing(ui::toPath(folder.file("plan.pongo")));
    REQUIRE(lost);
    REQUIRE(lost->missingReferences.size() == 1);
    CHECK(lost->missingReferences.front().contains(QStringLiteral("skan.png")));
}

TEST_CASE("ODNOSNIKI lists, changes and detaches pictures", "[ui][images]") {
    const Folder folder;
    const auto file = folder.picture("skan.png");
    const auto other = folder.picture("nowy.png", 100, 100);
    model::Document document;
    document.addEntity(placed(file));
    core::commands::UndoStack undo;
    ui::ReferencesDialog dialog{
        document,
        [](const QString&) -> std::expected<ui::ReferencesDialog::Source, QString> { return std::unexpected{QStringLiteral("nie")}; },
        [&](std::unique_ptr<core::commands::Command> change) { undo.executeAndPush(std::move(change), document); }
    };
    auto* list = dialog.findChild<QTreeWidget*>(QStringLiteral("references"));
    const auto button = [&](const char* name) { return dialog.findChild<QPushButton*>(QString::fromLatin1(name)); };
    REQUIRE(list->topLevelItemCount() == 1);
    CHECK(list->topLevelItem(0)->text(1) == QStringLiteral("Obraz"));
    CHECK(dialog.isImageChosen());
    CHECK(button("clipReference")->isEnabled());
    dialog.changeFile(other);
    CHECK(dialog.chosenFile() == other);
    CHECK(geo::areClose(std::get<model::RasterImage>(document.entities().front().geometry).v, {0.0, 200.0}));
    (void)folder.picture("nowy.png", 200, 100); // scanned again
    button("reloadReference")->click();
    CHECK(geo::areClose(std::get<model::RasterImage>(document.entities().front().geometry).v, {0.0, 100.0}));
    dialog.changeFile(folder.file("nie_ma.png"));
    CHECK(dialog.chosenFile() == other);
    REQUIRE(QFile::remove(other));
    button("reloadReferences")->click();
    CHECK(list->topLevelItem(0)->text(1) == QStringLiteral("Brak pliku"));
    button("detachReference")->click();
    CHECK(document.entityCount() == 0);
    undo.undo(document);
    CHECK(document.entityCount() == 1);
}
