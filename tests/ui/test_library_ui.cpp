// The library panel, inserting from it, dropped packages and the PACKAGE dialog.

#include <pongocad/automation/PythonFinder.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/LibraryPanel.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/MakePackageDialog.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDeadlineTimer>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>

#include <array>

using namespace pongocad;
using pongocad::tools::ToolKind;
namespace geo = core::geometry;
namespace model = core::model;
namespace package = io::package;

namespace {

model::Document signs() {
    model::Document out;
    const auto water = out.addLayer("SUWH", {0, 0, 255, false});
    const auto trees = out.addLayer("OTZL", {0, 128, 0, false});
    model::Entity circle;
    circle.geometry = geo::Circle{{}, 1.0};
    circle.layerId = model::LayerId{1};
    out.addEntity(model::Insert{model::makeBlock("SUWH hydrant", {}, {circle}), {}, 1.0, 1.0, {}}, water);
    out.addEntity(model::Insert{model::makeBlock("OTZL drzewo liściaste", {}, {circle}), {}, 1.0, 1.0, {}}, trees);
    return out;
}

package::Package sample() {
    const std::array<std::string, 2> blocks{"SUWH hydrant", "OTZL drzewo liściaste"};
    package::Package out;
    out.id = "znaki";
    out.name = "Znaki";
    out.version = "0.1.0";
    out.mapSigns = package::MapSigns{};
    out.drawing = package::drawingOfBlocks(signs(), blocks);
    return out;
}

struct Desk {
    QTemporaryDir folder;
    ui::MainWindow window;
    ui::CanvasWidget* canvas{window.findChild<ui::CanvasWidget*>()};
    ui::LibraryPanel* panel{window.findChild<ui::LibraryPanel*>()};
    QListWidget* symbols{panel->findChild<QListWidget*>(QStringLiteral("librarySymbols"))};

    Desk() {
        canvas->resize(600, 400);
        REQUIRE(io::native::saveFile(model::Document{}, file()));
        REQUIRE(window.openDrawingFile(ui::toQString(file())));
    }
    ~Desk() {
        QDir{QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/packages")}.removeRecursively();
        QSettings{}.remove(QStringLiteral("library"));
    }

    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    }
    void add(const package::Package& added) {
        const QString path = folder.filePath(QStringLiteral("paczka.pongopack"));
        REQUIRE(package::saveFile(added, ui::toPath(path)));
        window.addPackages({path});
    }
    void click(int row) { emit symbols->itemClicked(symbols->item(row)); }
    [[nodiscard]] int shown() const {
        int count = 0;
        for (int i = 0; i < symbols->count(); ++i) {
            count += symbols->item(i)->isHidden() ? 0 : 1;
        }
        return count;
    }
    [[nodiscard]] std::filesystem::path file() const { return ui::toPath(folder.filePath(QStringLiteral("rysunek.pongo"))); }
    /// What the drawing holds, as saved.
    [[nodiscard]] model::Document saved() {
        run("ZAPISZ");
        auto out = io::native::loadFile(file());
        REQUIRE(out);
        return *out;
    }
};

} // namespace

TEST_CASE("BIBLIOTEKA shows and hides the panel", "[ui][library]") {
    Desk desk;
    CHECK(desk.panel->isHidden());
    desk.run("BIB");
    CHECK_FALSE(desk.panel->isHidden());
    CHECK(desk.symbols->count() == 0);
    CHECK(desk.panel->findChild<QLabel*>(QStringLiteral("libraryDetails"))->text().contains(QStringLiteral(".pongopack")));
}

TEST_CASE("Added package shows its symbols and the search narrows them", "[ui][library]") {
    Desk desk;
    desk.add(sample());
    CHECK_FALSE(desk.panel->isHidden());
    REQUIRE(desk.symbols->count() == 2);
    CHECK(desk.symbols->item(0)->text() == QStringLiteral("SUWH hydrant"));
    auto* search = desk.panel->findChild<QLineEdit*>(QStringLiteral("librarySearch"));
    search->setText(QStringLiteral("LIŚCI drzewo"));
    CHECK(desk.shown() == 1);
    CHECK_FALSE(desk.symbols->item(1)->isHidden());
    search->clear();
    CHECK(desk.shown() == 2);

    // The same package again takes the place of the old one.
    auto newer = sample();
    newer.version = "0.2.0";
    newer.mapSigns.reset();
    desk.add(newer);
    CHECK(desk.symbols->count() == 2);
    CHECK(desk.panel->findChild<QLabel*>(QStringLiteral("libraryDetails"))->text().contains(QStringLiteral("0.2.0")));

    // It is there in the next window as well.
    ui::MainWindow next;
    QMetaObject::invokeMethod(&next, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("NOWY")));
    QMetaObject::invokeMethod(&next, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("BIBLIOTEKA")));
    CHECK(next.findChild<QListWidget*>(QStringLiteral("librarySymbols"))->count() == 2);
}

TEST_CASE("Symbol from the library lands on its layer, in the scale of the map", "[ui][library]") {
    Desk desk;
    desk.add(sample());
    desk.click(0);
    REQUIRE(desk.canvas->activeDrawTool() == ToolKind::InsertBlock);
    CHECK(desk.canvas->submitToolInput(QStringLiteral("100,200")));
    CHECK(desk.canvas->submitToolInput(QStringLiteral("110,200")));
    desk.panel->setMapScale(1000);
    desk.click(0);
    CHECK(desk.canvas->submitToolInput(QStringLiteral("120,200")));

    const auto drawing = desk.saved();
    REQUIRE(drawing.entityCount() == 3);
    CHECK(drawing.blocks().size() == 1); // the tree was not used
    CHECK(drawing.findLayerByName("OTZL") == nullptr);
    const auto scaleOf = [&](std::size_t i) { return std::get<model::Insert>(drawing.entities()[i].geometry).scaleX; };
    CHECK(geo::isClose(scaleOf(0), 0.5));
    CHECK(geo::isClose(scaleOf(1), 0.5));
    CHECK(geo::isClose(scaleOf(2), 0.75));
    REQUIRE(drawing.findLayerByName("SUWH") != nullptr);
    CHECK(drawing.entities()[2].layerId == drawing.findLayerByName("SUWH")->id);

    CHECK(QSettings{}.value(QStringLiteral("library/mapScale")).toInt() == 1000);
}

TEST_CASE("Line sign from the library is drawn, not inserted", "[ui][library][signs]") {
    Desk desk;
    model::Document made;
    const auto water = made.addLayer("SUWP", {0, 0, 255, false});
    model::Entity line;
    line.geometry = geo::Polyline{{{{0, 0}, 0.0}, {{60, 0}, 0.0}}, false};
    line.layerId = model::LayerId{1};
    line.linetype = made.defineLinetype("w", "", geo::LinePattern{.dashes = {46.0, -4.0}, .marks = {{.at = 48.0, .text = "w", .height = 1.5}}});
    model::BlockTraits traits;
    traits.sign = model::SignKind::Line;
    made.addEntity(model::Insert{model::makeBlock("SUWP przewód", {}, {line}, traits), {}, 1.0, 1.0, {}}, water);
    auto packed = sample();
    packed.drawing = package::drawingOfBlocks(made, std::array<std::string, 1>{"SUWP przewód"});
    desk.add(packed);
    desk.click(0);
    REQUIRE(desk.canvas->activeDrawTool() == ToolKind::DrawSign);
    CHECK(desk.canvas->submitToolInput(QStringLiteral("o")));
    CHECK(desk.canvas->submitToolInput(QStringLiteral("w100 PE")));
    for (const char* point : {"0,0", "100,0", "100,50"}) {
        CHECK(desk.canvas->submitToolInput(QString::fromLatin1(point)));
    }
    desk.canvas->finishActiveTool();
    const auto drawing = desk.saved();
    REQUIRE(drawing.entityCount() == 1);
    CHECK(drawing.blocks().empty());
    const auto& drawn = drawing.entities()[0];
    CHECK(std::get<geo::Polyline>(drawn.geometry).vertices.size() == 3);
    CHECK(drawing.findLayer(drawn.layerId)->name == "SUWP");
    REQUIRE(drawing.resolveEntityLinetype(drawn).pattern.marks.size() == 1);
    CHECK(drawing.resolveEntityLinetype(drawn).pattern.marks[0].text == "w100 PE");
    CHECK(geo::isClose(drawn.linetypeScale, 0.5)); // 1:500, in metres
}

TEST_CASE("PACZKA describes the package and takes the chosen blocks", "[ui][library]") {
    const auto drawing = signs();
    ui::MakePackageDialog dialog{drawing, [](const model::BlockPtr&, const QSize& size) { return QPixmap{size}; }};
    const auto* trouble = dialog.findChild<QLabel*>(QStringLiteral("packageTrouble"));
    CHECK_FALSE(trouble->text().isEmpty()); // no name
    dialog.findChild<QLineEdit*>(QStringLiteral("packageName"))->setText(QStringLiteral(" Moje znaki "));
    CHECK(trouble->text().isEmpty());
    dialog.findChild<QLineEdit*>(QStringLiteral("packageVersion"))->setText(QStringLiteral("pierwsza"));
    CHECK_FALSE(trouble->text().isEmpty());
    dialog.findChild<QLineEdit*>(QStringLiteral("packageVersion"))->setText(QStringLiteral("1.0"));
    dialog.findChild<QCheckBox*>(QStringLiteral("packageMapSigns"))->setChecked(true);
    auto* blocks = dialog.findChild<QListWidget*>(QStringLiteral("packageBlocks"));
    REQUIRE(blocks->count() == 2);
    blocks->item(0)->setCheckState(Qt::Unchecked);
    CHECK(trouble->text().isEmpty());

    const auto made = dialog.package();
    CHECK(made.id == "moje-znaki");
    CHECK(made.mapSigns == package::MapSigns{});
    REQUIRE(package::symbolsOf(made).size() == 1);
    CHECK(package::deserialize(package::serialize(made)));

    blocks->item(1)->setCheckState(Qt::Unchecked);
    CHECK_FALSE(trouble->text().isEmpty());
}

TEST_CASE("Dropped package asks about its script before anything runs", "[ui][library]") {
    if (!automation::findPython()) {
        SKIP("no Python 3.11+");
    }
    Desk desk;
    auto made = sample();
    made.scripts = {{"paczkowy.py", "import pongocad as pc\n@pc.command('PACZKOWY')\ndef run():\n    pc.add_circle((0, 0), 5)\n"}};
    const QString path = desk.folder.filePath(QStringLiteral("znaki.pongopack"));
    REQUIRE(package::saveFile(made, ui::toPath(path)));

    QString reason;
    desk.window.setScriptConsent([&](const auto&, const QString& why) {
        reason = why;
        return ui::MainWindow::ScriptConsent::Cancel;
    });
    QMimeData data;
    data.setUrls({QUrl::fromLocalFile(path)});
    QDragEnterEvent enter{QPointF{10, 10}, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier};
    enter.ignore();
    QApplication::sendEvent(&desk.window, &enter);
    REQUIRE(enter.isAccepted());
    QDropEvent drop{QPointF{10, 10}, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier};
    QApplication::sendEvent(&desk.window, &drop);
    const QDeadlineTimer limit{20000};
    while (reason.isEmpty() && !limit.hasExpired()) {
        QApplication::processEvents(QEventLoop::WaitForMoreEvents, 50);
    }
    CHECK(reason.contains(QStringLiteral("Znaki")));
    CHECK(desk.symbols->count() == 2);
    CHECK(desk.saved().entityCount() == 0);
}

TEST_CASE("Library goes away with the last drawing and comes back with the next", "[ui][library]") {
    Desk desk;
    desk.run("BIBLIOTEKA");
    REQUIRE_FALSE(desk.panel->isHidden());
    desk.run("ZAMKNIJ");
    CHECK(desk.panel->isHidden());
    desk.run("NOWY");
    CHECK_FALSE(desk.panel->isHidden());
    desk.run("BIBLIOTEKA");
    desk.run("ZAMKNIJ");
    desk.run("NOWY");
    CHECK(desk.panel->isHidden());
}

TEST_CASE("Package of all point map signs can be read", "[ui][library]") {
    const auto read = package::loadFile(ui::toPath(QStringLiteral(PONGOCAD_PACKAGES "/bdot500-znaki-punktowe.pongopack")));
    REQUIRE(read);
    CHECK(read->mapSigns == package::MapSigns{});
    const auto symbols = package::symbolsOf(*read);
    REQUIRE(symbols.size() == 64);
    for (const auto* symbol : symbols) {
        const auto name = std::get<model::Insert>(symbol->geometry).blockName();
        CAPTURE(name);
        const auto* layer = read->drawing.findLayer(symbol->layerId);
        REQUIRE(layer != nullptr);
        CHECK(name.starts_with(layer->name + " "));
        CHECK(layer->lineweight == model::Lineweight{layer->name.starts_with("GRZ") ? 25 : 18});
    }
}

TEST_CASE("Slope sign from the library asks for two edges, the command picks them", "[ui][library][slope]") {
    Desk desk;
    model::Document made;
    const auto layer = made.addLayer("OTRK", {255, 255, 255, false});
    const auto look = [&](model::EntityGeometry geometry) {
        model::Entity out;
        out.geometry = std::move(geometry);
        out.layerId = model::LayerId{1};
        return out;
    };
    const auto edge = [&](double y) { return look(geo::Polyline{{{{0, y}, 0.0}, {{24, y}, 0.0}}, false}); };
    model::BlockTraits traits;
    traits.sign = model::SignKind::Slope;
    made.addEntity(model::Insert{
        model::makeBlock("OTRK skarpa", {}, {edge(8), edge(0), look(geo::LineSegment{{0, 8}, {0, 0}})}, traits), {}, 1.0, 1.0, {}
    }, layer);
    auto packed = sample();
    packed.drawing = package::drawingOfBlocks(made, std::array<std::string, 1>{"OTRK skarpa"});
    desk.add(packed);
    desk.click(0);
    REQUIRE(desk.canvas->activeDrawTool() == ToolKind::Slope);
    for (const char* point : {"0,10", "40,10"}) {
        CHECK(desk.canvas->submitToolInput(QString::fromLatin1(point)));
    }
    desk.canvas->finishActiveTool();
    for (const char* point : {"0,0", "40,0"}) {
        CHECK(desk.canvas->submitToolInput(QString::fromLatin1(point)));
    }
    desk.canvas->finishActiveTool();
    desk.canvas->finishActiveTool();
    CHECK(desk.canvas->activeDrawTool() == ToolKind::None);
    const auto drawing = desk.saved();
    REQUIRE(drawing.entityCount() == 3);
    REQUIRE(drawing.blocks().size() == 1);
    CHECK(drawing.blocks()[0]->name == "Skarpa 1");
    CHECK(drawing.findLayer(drawing.entities()[2].layerId)->name == "OTRK");

    // Typed by hand it has nothing to do with the sign used before.
    desk.run("SKARPA");
    REQUIRE(desk.canvas->activeDrawTool() == ToolKind::Slope);
    CHECK_FALSE(desk.canvas->toolSettings().insertSource.has_value());
}

TEST_CASE("Gate sign from the library is placed in a fence", "[ui][library][opening]") {
    Desk desk;
    model::Document made;
    const auto layer = made.addLayer("OTOB", {255, 255, 255, false});
    model::Entity line;
    line.geometry = geo::Polyline{{{{0, 0}, 0.0}, {{16, 0}, 0.0}}, false};
    line.layerId = model::LayerId{1};
    model::BlockTraits traits;
    traits.sign = model::SignKind::Opening;
    made.addEntity(model::Insert{model::makeBlock("OTOB brama", {}, {line}, traits), {}, 1.0, 1.0, {}}, layer);
    auto packed = sample();
    packed.drawing = package::drawingOfBlocks(made, std::array<std::string, 1>{"OTOB brama"});
    desk.add(packed);
    desk.run("LINIA");
    for (const char* point : {"0,0", "50,0"}) {
        CHECK(desk.canvas->submitToolInput(QString::fromLatin1(point)));
    }
    desk.canvas->finishActiveTool();
    desk.click(0);
    REQUIRE(desk.canvas->activeDrawTool() == ToolKind::Opening);
    for (const char* point : {"20,0", "26,0", "23,5"}) {
        CHECK(desk.canvas->submitToolInput(QString::fromLatin1(point)));
    }
    const auto drawing = desk.saved();
    REQUIRE(drawing.entityCount() == 3);
    REQUIRE(drawing.blocks().size() == 1);
    CHECK(drawing.blocks()[0]->name == "OTOB brama 1");
}

TEST_CASE("Wide pipe from the library measures its diameter in the terrain", "[ui][library][pipes]") {
    Desk desk;
    model::Document made;
    const auto water = made.defineLinetype("w", "", geo::LinePattern{.dashes = {46.0, -4.0}, .marks = {{.at = 48.0, .text = "w", .height = 1.5}}});
    model::Entity line;
    line.geometry = geo::Polyline{{{{0, 0}, 0.0}, {{60, 0}, 0.0}}, false};
    line.layerId = model::LayerId{1};
    line.linetype = water;
    model::BlockTraits traits;
    traits.sign = model::SignKind::Line;
    made.addEntity(model::Insert{model::makeBlock("SUWP w", {}, {line}, traits), {}, 1.0, 1.0, {}}, model::LayerId{1});
    auto packed = sample();
    packed.drawing = package::drawingOfBlocks(made, std::array<std::string, 1>{"SUWP w"});
    desk.add(packed);
    desk.click(0);
    REQUIRE(desk.canvas->activeDrawTool() == ToolKind::DrawSign);
    for (const char* input : {"S", "1200", "0,0", "20,0"}) {
        CHECK(desk.canvas->submitToolInput(QString::fromLatin1(input)));
    }
    desk.canvas->finishActiveTool();
    const auto drawing = desk.saved();
    REQUIRE(drawing.entityCount() == 3);
    const auto& edge = std::get<geo::Polyline>(drawing.entities()[0].geometry).vertices;
    CHECK(geo::isClose(std::abs(edge.front().position.y), 0.6)); // metres
}
