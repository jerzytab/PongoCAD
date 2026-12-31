// Pictures under the drawing: where they lie, how they look, the windows.

#include <pongocad/core/commands/Images.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/ui/AttachImageDialog.hpp>
#include <pongocad/ui/AttachPdfDialog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/ImageStore.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/Plot.hpp>
#include <pongocad/ui/ReadPdf.hpp>
#include <pongocad/ui/ReferencesDialog.hpp>
#include <pongocad/ui/WorldFile.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QColor>
#include <QDataStream>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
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

namespace {

/// A page of 10 by 5 inches, red on the left and nothing but a black band at the top on the right, and an upright one.
QByteArray twoPages() {
    const auto stream = [](const QByteArray& content) {
        return "<</Length " + QByteArray::number(content.size()) + ">>stream\n" + content + "\nendstream";
    };
    const QByteArray page = "<</Type/Page/Parent 2 0 R/Resources<<>>/MediaBox[0 0 ";
    const QList<QByteArray> objects{
        "<</Type/Catalog/Pages 2 0 R>>",
        "<</Type/Pages/Count 2/Kids[3 0 R 5 0 R]>>",
        page + "720 360]/Contents 4 0 R>>",
        stream("1 0 0 rg 0 0 360 360 re f 0 0 0 rg 360 270 360 90 re f"),
        page + "360 720]/Contents 6 0 R>>",
        stream("0 0 1 rg 0 0 360 720 re f"),
    };
    QByteArray out = "%PDF-1.4\n";
    QByteArray table = "0000000000 65535 f \n";
    for (qsizetype i = 0; i < objects.size(); ++i) {
        table += QByteArray::number(out.size()).rightJustified(10, '0') + " 00000 n \n";
        out += QByteArray::number(i + 1) + " 0 obj" + objects[i] + "endobj\n";
    }
    const auto start = QByteArray::number(out.size());
    return out + "xref\n0 7\n" + table + "trailer<</Size 7/Root 1 0 R>>\nstartxref\n" + start + "\n%%EOF\n";
}

model::RasterImage firstPage(const QString& file) {
    auto image = placed(file);
    image.page = 1;
    image.pixelsWide = 12000;
    image.pixelsHigh = 6000;
    return image;
}

} // namespace

TEST_CASE("Pages of a PDF are read whole and in parts", "[ui][images][pdf]") {
    const Folder folder;
    folder.write("plan ż.pdf", twoPages());
    const auto file = folder.file("plan ż.pdf");
    if (!ui::canReadPdf()) {
        CHECK_FALSE(ui::pdfPages(file));
        SKIP("built without a library for PDF");
    }
    const auto pages = ui::pdfPages(file);
    REQUIRE(pages);
    REQUIRE(pages->size() == 2);
    CHECK(pages->front() == QSizeF{10.0, 5.0});
    CHECK(ui::pictureSize({file, 1}) == QSize{12000, 6000});
    CHECK_FALSE(ui::pictureSize({file, 3}));

    const auto whole = ui::readPicture({file, 1}, {0, 0, 12000, 6000}, {400, 400});
    REQUIRE(whole);
    CHECK(whole->size() == QSize{400, 200});
    CHECK(isNear(whole->pixelColor(100, 100), {255, 0, 0}));
    CHECK(isNear(whole->pixelColor(300, 20), {0, 0, 0}));
    CHECK(whole->pixelColor(300, 20).alpha() == 255);
    CHECK(whole->pixelColor(300, 100).alpha() == 0);
    // Around the corner where the red, the black and nothing meet: 6000 to the right, 1500 down.
    const auto part = ui::readPicture({file, 1}, {5000, 500, 2000, 2000}, {200, 200});
    REQUIRE(part);
    REQUIRE(part->size() == QSize{200, 200});
    CHECK(isNear(part->pixelColor(90, 150), {255, 0, 0}));
    CHECK(isNear(part->pixelColor(110, 90), {0, 0, 0}));
    CHECK(part->pixelColor(110, 90).alpha() == 255);
    CHECK(part->pixelColor(110, 110).alpha() == 0);

    folder.write("zly.pdf", "to nie PDF");
    CHECK_FALSE(ui::pdfPages(folder.file("zly.pdf")));
    CHECK_FALSE(ui::pdfPages(folder.file("nie_ma.pdf")));
}

TEST_CASE("Page of a PDF is printed as it is and turned light on a dark screen", "[ui][images][pdf]") {
    if (!ui::canReadPdf()) {
        SKIP("built without a library for PDF");
    }
    const Folder folder;
    folder.write("plan.pdf", twoPages());
    model::Document document;
    document.addEntity(firstPage(folder.file("plan.pdf")));
    const auto page = printed(document);
    CHECK(isNear(page.pixelColor(50, 50), {255, 0, 0}));
    CHECK(isNear(page.pixelColor(150, 10), {0, 0, 0}));
    CHECK(isNear(page.pixelColor(150, 60), Qt::white));

    core::commands::UndoStack undo;
    ui::CanvasWidget canvas;
    canvas.setDocumentAndUndoStack(&document, &undo);
    canvas.resize(400, 300);
    (void)canvas.grab();
    canvas.zoomExtents();
    const auto colorAt = [&](const geo::Vec2& place) {
        (void)canvas.grab();
        ui::ImageStore::instance().waitForAll();
        QCoreApplication::processEvents();
        const auto seen = canvas.grab().toImage();
        const auto at = canvas.viewport().worldToScreen(place);
        return seen.pixelColor(qRound(at.x()), qRound(at.y()));
    };
    CHECK(isNear(colorAt({150.0, 90.0}), Qt::white));
    CHECK(isNear(colorAt({53.0, 53.0}), {255, 0, 0}));
    auto entity = document.entities().front();
    std::get<model::RasterImage>(entity.geometry).transparent = false;
    document.updateEntity(entity);
    canvas.update();
    CHECK(isNear(colorAt({150.0, 90.0}), {0, 0, 0}));
    CHECK(isNear(colorAt({153.0, 33.0}), Qt::white));
}

TEST_CASE("Window for a PDF gives the page its real size", "[ui][images][pdf]") {
    model::DrawingUnits metres;
    metres.insertUnit = 6;
    const ui::AttachPdfDialog dialog{QStringLiteral("C:/plan.pdf"), {QSizeF{10.0, 5.0}, QSizeF{5.0, 10.0}}, metres};
    CHECK(geo::areClose(dialog.image().u, {0.254, 0.0}));
    dialog.findChild<QDoubleSpinBox*>(QStringLiteral("pdfScale"))->setValue(500.0);
    CHECK(dialog.findChild<QDoubleSpinBox*>(QStringLiteral("pdfScale"))->text() == QStringLiteral("1 : 500"));
    dialog.findChild<QSpinBox*>(QStringLiteral("pdfPage"))->setValue(2);
    dialog.findChild<QCheckBox*>(QStringLiteral("pdfSeeThrough"))->setChecked(false);
    const auto image = dialog.image();
    CHECK(geo::areClose(image.u, {63.5, 0.0}));
    CHECK(geo::areClose(image.v, {0.0, 127.0}));
    CHECK(image.page == 2);
    CHECK_FALSE(image.transparent);
    CHECK(dialog.locked());
}

TEST_CASE("The scale of a page is read from its text", "[ui][images][pdf]") {
    CHECK(ui::scaleInText(QStringLiteral("Szkic polowy\nSkala 1:500\n12:30")) == 500.0);
    CHECK(ui::scaleInText(QStringLiteral("SKALA 1 : 1 000, przekrój 1:50")) == 1000.0);
    CHECK(ui::scaleInText(QStringLiteral("Mapa 1:10 000")) == 10000.0);
    CHECK_FALSE(ui::scaleInText(QStringLiteral("1:50, 1:100"))); // which one?
    CHECK_FALSE(ui::scaleInText(QStringLiteral("godz. 11:45, 1:5, 2021:500")));
}

TEST_CASE("A page without a scale gets one that lets it be seen on a map", "[ui][images][pdf]") {
    model::DrawingUnits metres;
    metres.insertUnit = 6;
    const auto widthIn = [&](double seen) {
        const ui::AttachPdfDialog dialog{QStringLiteral("C:/plan.pdf"), {QSizeF{10.0, 5.0}, QSizeF{5.0, 10.0}}, metres, seen};
        CHECK(dialog.findChild<QLabel*>(QStringLiteral("pdfAbout"))->isHidden() == (seen < 10.0));
        return dialog.image().u.x;
    };
    CHECK(std::abs(widthIn(5.0) - 0.254) < 1e-9); // seen as it is
    CHECK(std::abs(widthIn(2000.0) - 508.0) < 1e-6); // 1:2000
    ui::AttachPdfDialog dialog{QStringLiteral("C:/plan.pdf"), {QSizeF{10.0, 5.0}, QSizeF{5.0, 10.0}}, metres, 2000.0};
    dialog.findChild<QDoubleSpinBox*>(QStringLiteral("pdfScale"))->setValue(250.0);
    dialog.findChild<QSpinBox*>(QStringLiteral("pdfPage"))->setValue(2);
    CHECK(std::abs(dialog.image().u.x - 31.75) < 1e-9); // the user's own one stays
    CHECK(dialog.image().fade == 30);
    dialog.proposeFade(0);
    CHECK(dialog.image().fade == 0);
}

TEST_CASE("Pages of a PDF are saved, listed and changed", "[ui][images][pdf]") {
    if (!ui::canReadPdf()) {
        SKIP("built without a library for PDF");
    }
    const Folder folder;
    folder.write("plan.pdf", twoPages());
    model::Document document;
    document.addEntity(firstPage(folder.file("plan.pdf")));
    for (const char* name : {"rysunek.pongo", "rysunek.dxf"}) {
        CAPTURE(name);
        REQUIRE(ui::saveDrawing(document, ui::toPath(folder.file(name))));
        const auto saved = ui::loadDrawing(ui::toPath(folder.file(name)));
        REQUIRE(saved);
        CHECK(saved->missingReferences.isEmpty());
        const auto& image = std::get<model::RasterImage>(saved->document.entities().front().geometry);
        CHECK(image.page == 1);
        CHECK(geo::areClose(image.u, {200.0, 0.0}, 1e-6));
    }
    core::commands::UndoStack undo;
    ui::ReferencesDialog dialog{
        document,
        [](const QString&) -> std::expected<ui::ReferencesDialog::Source, QString> { return std::unexpected{QStringLiteral("nie")}; },
        [&](std::unique_ptr<core::commands::Command> change) { undo.executeAndPush(std::move(change), document); }
    };
    CHECK(dialog.findChild<QTreeWidget*>(QStringLiteral("references"))->topLevelItem(0)->text(1) == QStringLiteral("PDF"));
    folder.write("nowy.pdf", twoPages());
    dialog.changeFile(folder.file("nowy.pdf"));
    CHECK(dialog.chosenFile() == folder.file("nowy.pdf"));
    dialog.changeFile(folder.picture("skan.png")); // a picture has no pages
    CHECK(dialog.chosenFile() == folder.file("nowy.pdf"));
}

TEST_CASE("Lines of a page are read once it is shown", "[ui][images][pdf]") {
    if (!ui::canReadPdf()) {
        SKIP("built without reading PDF files");
    }
    const Folder folder;
    folder.write("plan.pdf", twoPages());
    auto& store = ui::ImageStore::instance();
    const ui::PictureSource source{folder.file("plan.pdf"), 1};
    CHECK(store.lines(source) == nullptr);
    store.waitForAll();
    CHECK(store.lines(source) == nullptr); // asks for them
    store.waitForAll();
    const auto lines = store.lines(source);
    REQUIRE(lines != nullptr);

    auto image = firstPage(source.file); // the edge of the red half
    image.position = {};
    image.u = {10.0, 0.0};
    image.v = {0.0, 5.0};
    CHECK(lines->near(image, {5.0, 1.0}, 0.1).size() == 1);
    CHECK(lines->near(image, {7.0, 1.0}, 0.1).empty());
    CHECK(store.lines(ui::PictureSource{source.file}) == nullptr);
}
