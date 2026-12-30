// References in files and in the window: XATTACH, EXTERNALREFERENCES.

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/References.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ReferencesDialog.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>

#include <algorithm>

using namespace pongocad;
namespace geo = core::geometry;
namespace model = core::model;

namespace {

struct Folder {
    QTemporaryDir folder;

    [[nodiscard]] QString file(const char* name) const { return folder.filePath(QString::fromUtf8(name)); }
    void save(const char* name, const model::Document& document) const {
        QDir{folder.path()}.mkpath(QFileInfo{file(name)}.path());
        REQUIRE(ui::saveDrawing(document, ui::toPath(file(name))));
    }
    [[nodiscard]] ui::LoadedDrawing load(const char* name) const {
        auto out = ui::loadDrawing(ui::toPath(file(name)));
        REQUIRE(out);
        return std::move(*out);
    }
};

model::Document lines(int count) {
    model::Document out;
    const auto roads = out.addLayer("DROGI", {255, 0, 0, false});
    for (int i = 0; i < count; ++i) {
        out.addEntity(geo::LineSegment{{0.0, 1.0 * i}, {10.0, 1.0 * i}}, roads);
    }
    return out;
}

/// A drawing that has `file` attached.
model::Document over(const QString& file, const model::Document& source) {
    model::Document out;
    core::commands::AttachReferenceCommand{
        "mapa", file.toStdString(), std::make_shared<const model::Document>(source), {}
    }.execute(out);
    return out;
}

std::size_t shownObjects(const model::Document& document) {
    const auto block = document.findBlock("mapa");
    REQUIRE(block);
    CHECK(model::isReference(*block));
    return block->entities.size();
}

} // namespace

TEST_CASE("Drawing file keeps only the path and shows what the other file has now", "[ui][reference][file]") {
    const Folder folder;
    for (const char* name : {"mapa.pongo", "mapa.dxf"}) {
        folder.save(name, lines(3));
        folder.save("projekt.pongo", over(folder.file(name), lines(3)));
        QFile written{folder.file("projekt.pongo")};
        REQUIRE(written.open(QIODevice::ReadOnly));
        CHECK_FALSE(written.readAll().contains("\"line\""));
        written.close();
        folder.save(name, lines(7));
        const auto loaded = folder.load("projekt.pongo");
        CHECK(loaded.missingReferences.isEmpty());
        CHECK(shownObjects(loaded.document) == 7);
        CHECK(loaded.document.findLayerByName("mapa|DROGI") != nullptr);
    }
}

TEST_CASE("Moved folder finds its references, a lost file is reported", "[ui][reference][file]") {
    const Folder folder;
    folder.save("a/mapy/mapa.pongo", lines(3));
    folder.save("a/projekt.pongo", over(folder.file("a/mapy/mapa.pongo"), lines(3)));
    REQUIRE(QDir{folder.folder.path()}.rename(QStringLiteral("a"), QStringLiteral("b")));
    CHECK(shownObjects(folder.load("b/projekt.pongo").document) == 3);

    REQUIRE(QFile::remove(folder.file("b/mapy/mapa.pongo")));
    auto lost = folder.load("b/projekt.pongo");
    REQUIRE(lost.missingReferences.size() == 1);
    CHECK(lost.missingReferences.front().contains(QStringLiteral("mapa.pongo")));
    CHECK(lost.document.findBlock("mapa")->traits.fileMissing);
    CHECK(lost.document.findLayerByName("mapa|DROGI") != nullptr);
    // Saving without the file does not lose the link.
    folder.save("b/projekt.pongo", lost.document);
    folder.save("b/mapy/mapa.pongo", lines(4));
    CHECK(shownObjects(folder.load("b/projekt.pongo").document) == 4);
}

TEST_CASE("References may hold references but not themselves", "[ui][reference][file]") {
    const Folder folder;
    folder.save("mapa.pongo", lines(3));
    folder.save("srodek.pongo", over(folder.file("mapa.pongo"), lines(3)));
    folder.save("projekt.pongo", over(folder.file("srodek.pongo"), folder.load("srodek.pongo").document));
    const auto nested = folder.load("projekt.pongo");
    CHECK(nested.missingReferences.isEmpty());
    CHECK(nested.document.findBlock("mapa")->partCount == 3);
    CHECK(nested.document.findLayerByName("mapa|mapa|DROGI") != nullptr);

    folder.save("mapa.pongo", over(folder.file("projekt.pongo"), lines(1))); // a circle of files
    CHECK(folder.load("projekt.pongo").missingReferences.size() == 1);
    CHECK_FALSE(ui::loadUnderlay(ui::toPath(folder.file("projekt.pongo")), ui::toPath(folder.file("projekt.pongo"))));
}

TEST_CASE("DXF holds the underlay as blocks", "[ui][reference][file]") {
    const Folder folder;
    folder.save("projekt.dxf", over(QStringLiteral("C:/mapa.pongo"), lines(3)));
    const auto loaded = folder.load("projekt.dxf");
    const auto block = loaded.document.findBlock("mapa");
    REQUIRE(block);
    CHECK_FALSE(model::isReference(*block));
    CHECK(block->entities.size() == 3);
    CHECK(loaded.document.findLayerByName("mapa$0$DROGI") != nullptr);
}

TEST_CASE("Clip of an underlay is kept in both kinds of files", "[ui][reference][file][clip]") {
    const Folder folder;
    folder.save("mapa.pongo", lines(10));
    auto drawing = over(folder.file("mapa.pongo"), lines(10));
    auto entity = drawing.entities().front();
    auto& insert = std::get<model::Insert>(entity.geometry);
    insert.position = {100.0, 50.0};
    insert.scaleX = -2.0;
    insert.scaleY = 2.0;
    insert.rotation = geo::Angle::fromDegrees(30.0);
    insert.clip.outline = {{2.0, 1.5}, {8.0, 1.5}, {5.0, 4.5}};
    for (const bool on : {true, false}) {
        insert.clip.on = on;
        drawing.updateEntity(entity);
        for (const char* name : {"projekt.pongo", "projekt.dxf"}) {
            CAPTURE(name, on);
            folder.save(name, drawing);
            const auto loaded = folder.load(name);
            REQUIRE(loaded.document.entityCount() == 1);
            const auto& back = std::get<model::Insert>(loaded.document.entities().front().geometry);
            CHECK(back.clip.on == on);
            REQUIRE(back.clip.outline.size() == 3);
            CHECK(geo::areClose(back.clip.outline[2], {5.0, 4.5}, 1e-9));
            CHECK(model::partsOf(loaded.document.entities().front()).size() == (on ? 3U : 10U));
        }
    }
}

TEST_CASE("DWG files are attached like other drawings", "[ui][reference][file][dwg]") {
    const Folder folder;
    REQUIRE(QFile::copy(QStringLiteral(PONGOCAD_TEST_DRAWINGS "/plan_2000.dwg"), folder.file("mapa.dwg")));
    folder.save("mapa.dxf", lines(7)); // no longer needed when the DWG is there
    folder.save("projekt.dxf", over(folder.file("mapa.dwg"), lines(1)));
    const auto loaded = folder.load("projekt.dxf");
    CHECK(loaded.missingReferences.isEmpty());
    CHECK(loaded.document.findLayerByName("mapa|Ściany") != nullptr);
}

TEST_CASE("DWG reference of a DXF is read from the DXF saved beside it when it is missing", "[ui][reference][file]") {
    const Folder folder;
    folder.save("mapy/mapa.dxf", lines(4));
    folder.save("projekt.dxf", over(folder.file("mapy/mapa.dwg"), lines(1)));
    QFile written{folder.file("projekt.dxf")};
    REQUIRE(written.open(QIODevice::ReadOnly));
    const auto text = written.readAll();
    written.close();
    CHECK(text.contains("mapa.dwg"));
    CHECK(text.contains("mapa|DROGI"));
    // AutoCAD also lists the line types of the reference, "mapa|OSIE". It would
    // refuse a file with that name and without the reference.
    auto own = over(folder.file("mapy/mapa.dwg"), lines(1));
    const auto axes = own.defineLinetype("mapa|OSIE", "", {3.0, -1.0});
    auto roads = *own.findLayerByName("mapa|DROGI");
    roads.linetype = axes;
    own.updateLayer(roads);
    folder.save("osie.dxf", own);
    const auto renamed = folder.load("osie.dxf").document;
    const auto* line = renamed.findLinetypeByName("mapa$0$OSIE");
    REQUIRE(line != nullptr);
    CHECK(renamed.findLinetypeByName("mapa|OSIE") == nullptr);
    CHECK(renamed.findLayerByName("mapa|DROGI")->linetype == line->id);

    auto loaded = folder.load("projekt.dxf");
    CHECK(loaded.missingReferences.isEmpty());
    CHECK(shownObjects(loaded.document) == 4);
    CHECK(loaded.document.findBlock("mapa")->traits.file == folder.file("mapy/mapa.dwg").toStdString()); // for AutoCAD
    folder.save("projekt.pongo", loaded.document);
    CHECK(shownObjects(folder.load("projekt.pongo").document) == 4);

    // As AutoCAD writes it: relative, and moved since.
    auto moved = text;
    moved.replace(folder.file("mapy/mapa.dwg").toUtf8(), "..\\gdzies\\mapa.dwg");
    const auto put = [&](const QByteArray& content) {
        QFile out{folder.file("projekt.dxf")};
        REQUIRE(out.open(QIODevice::WriteOnly));
        out.write(content);
    };
    put(moved);
    const auto lost = folder.load("projekt.dxf");
    REQUIRE(lost.missingReferences.size() == 1);
    CHECK(lost.missingReferences.front().contains(QStringLiteral("mapa.dwg")));
    folder.save("mapa.dxf", lines(6));
    CHECK(shownObjects(folder.load("projekt.dxf").document) == 6);
    auto old = moved; // before 2007: in the encoding of Windows
    old.replace("AC1021", "AC1015").replace("..\\gdzies\\mapa.dwg", "\xB3\xB9ka\\mapa.dwg");
    old.replace("  9\n$ACADVER", "  9\n$DWGCODEPAGE\n  3\nANSI_1250\n  9\n$ACADVER");
    put(old);
    const auto file = folder.load("projekt.dxf").document.findBlock("mapa")->traits.file;
    CHECK(file == folder.file("mapa.dwg").toStdString());
}

TEST_CASE("Window attaches, saves and opens a drawing with an underlay", "[ui][reference]") {
    const Folder folder;
    folder.save("mapa.pongo", lines(3));
    folder.save("projekt.pongo", {});
    ui::MainWindow window;
    REQUIRE(window.openDrawingFile(folder.file("projekt.pongo")));
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    };
    CHECK_FALSE(window.attachReference(folder.file("projekt.pongo"), {}));
    CHECK_FALSE(window.attachReference(folder.file("nie_ma.pongo"), {}));
    REQUIRE(window.attachReference(folder.file("mapa.pongo"), {}));
    REQUIRE(window.attachReference(folder.file("mapa.pongo"), {{100.0, 0.0}, 1.0, {}, false}));
    run("ZAPISZ");
    auto saved = folder.load("projekt.pongo").document;
    CHECK(saved.blocks().size() == 1);
    CHECK(saved.entityCount() == 2);
    auto* canvas = window.findChild<ui::CanvasWidget*>();
    canvas->selectAll();
    CHECK(canvas->selectedEntityIds().size() == 1); // not the locked one
    run("PODN");
    CHECK(canvas->activeDrawTool() == tools::ToolKind::ClipInsert);
    REQUIRE(canvas->submitToolInput(QStringLiteral("0,-1")));
    REQUIRE(canvas->submitToolInput(QStringLiteral("5,1.5")));
    run("ZAPISZ");
    const auto clipped = folder.load("projekt.pongo").document;
    CHECK(std::ranges::count_if(clipped.entities(), [](const auto& e) { return std::get<model::Insert>(e.geometry).isClipped(); }) == 1);
    run("ROZBIJ");
    run("ZAPISZ");
    CHECK(folder.load("projekt.pongo").document.entityCount() == 2);

    // The next window says that the file is gone.
    REQUIRE(QFile::remove(folder.file("mapa.pongo")));
    QString said;
    QTimer::singleShot(0, &window, [&] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        REQUIRE(box != nullptr);
        said = box->text();
        box->accept();
    });
    ui::MainWindow other;
    REQUIRE(other.openDrawingFile(folder.file("projekt.pongo")));
    CHECK(said.contains(QStringLiteral("mapa.pongo")));
}

TEST_CASE("ODNOSNIKI reloads, changes and detaches files", "[ui][reference]") {
    const Folder folder;
    folder.save("mapa.pongo", lines(3));
    folder.save("nowa.pongo", lines(9));
    auto document = over(folder.file("mapa.pongo"), lines(3));
    core::commands::UndoStack undo;
    ui::ReferencesDialog dialog{
        document,
        [](const QString& file) -> std::expected<ui::ReferencesDialog::Source, QString> {
            auto loaded = ui::loadUnderlay(ui::toPath(file), {});
            if (!loaded) {
                return std::unexpected{loaded.error()};
            }
            return std::make_shared<const model::Document>(std::move(loaded->document));
        },
        [&](std::unique_ptr<core::commands::Command> change) { undo.executeAndPush(std::move(change), document); }
    };
    auto* list = dialog.findChild<QTreeWidget*>(QStringLiteral("references"));
    const auto click = [&](const char* name) { dialog.findChild<QPushButton*>(QString::fromLatin1(name))->click(); };
    REQUIRE(list->topLevelItemCount() == 1);
    CHECK(list->topLevelItem(0)->text(1) == QStringLiteral("Wczytany"));
    CHECK(list->topLevelItem(0)->text(2) == QStringLiteral("1"));

    CHECK(dialog.chosen() == "mapa");
    CHECK(dialog.findChild<QPushButton*>(QStringLiteral("clipReference"))->isEnabled());

    folder.save("mapa.pongo", lines(5));
    click("reloadReference");
    CHECK(shownObjects(document) == 5);
    REQUIRE(QFile::remove(folder.file("mapa.pongo")));
    click("reloadReferences");
    CHECK(shownObjects(document) == 5); // what was read stays
    CHECK(list->topLevelItem(0)->text(1).contains(QStringLiteral("zniknął")));
    dialog.changeFile(folder.file("nowa.pongo"));
    CHECK(shownObjects(document) == 9);
    CHECK(dialog.chosenFile() == folder.file("nowa.pongo"));
    click("detachReference");
    CHECK(document.blocks().empty());
    CHECK(document.entityCount() == 0);
    CHECK(list->topLevelItemCount() == 0);
    undo.undo(document);
    CHECK(shownObjects(document) == 9);
}

TEST_CASE("Attaching suggests the scale between the units", "[ui][reference]") {
    model::Document source;
    source.setUnits({.insertUnit = 6}); // metres
    ui::AttachReferenceDialog dialog{QStringLiteral("mapa.pongo"), source, model::DrawingUnits{.insertUnit = 4}};
    CHECK(geo::isClose(dialog.place().scale, 1000.0));
    CHECK(dialog.place().locked);
    CHECK_FALSE(dialog.pickPosition());
    dialog.findChild<QCheckBox*>(QStringLiteral("referenceLocked"))->setChecked(false);
    dialog.findChild<QRadioButton*>(QStringLiteral("referencePick"))->setChecked(true);
    CHECK_FALSE(dialog.place().locked);
    CHECK(dialog.pickPosition());
}
