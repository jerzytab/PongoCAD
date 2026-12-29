// The Modify menu and the windows it opens.

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/AttributeDialogs.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/HatchDialog.hpp>
#include <pongocad/ui/ImageAdjustDialog.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/Plot.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>

#include <array>

using namespace pongocad;
using namespace pongocad::ui;
namespace geo = core::geometry;
namespace model = core::model;

namespace {

/// Below `menu`: the entries that cannot be used.
QStringList greyed(const QMenu& menu) {
    QStringList out;
    for (const auto* action : menu.actions()) {
        if (action->menu() != nullptr) {
            out += greyed(*action->menu());
        } else if (!action->isSeparator() && !action->isEnabled()) {
            out << action->text();
        }
    }
    return out;
}

struct Opened {
    QTemporaryDir folder;
    MainWindow window;

    explicit Opened(const model::Document& document) {
        const auto path = folder.filePath(QStringLiteral("modify.pongo"));
        REQUIRE(io::native::saveFile(document, toPath(path)));
        REQUIRE(window.openDrawingFile(path));
    }
    [[nodiscard]] CanvasWidget& canvas() const { return *window.findChild<CanvasWidget*>(); }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QCoreApplication::processEvents();
    }
    /// As saved.
    [[nodiscard]] model::Document document() {
        run("_QSAVE");
        auto loaded = io::native::loadFile(toPath(folder.filePath(QStringLiteral("modify.pongo"))));
        REQUIRE(loaded);
        return std::move(*loaded);
    }
};

/// Changes the next window of that kind and accepts it.
template <typename Dialog, typename Fill>
void answer(Fill fill, bool& asked) {
    QTimer::singleShot(0, qApp, [fill, &asked] {
        auto* dialog = qobject_cast<Dialog*>(QApplication::activeModalWidget());
        asked = dialog != nullptr;
        if (dialog != nullptr) {
            fill(*dialog);
            dialog->accept();
        }
    });
}

model::Document withDoor() {
    model::Document doc;
    geo::Text text;
    text.setContent("NUMER");
    text.attribute = geo::AttributeDefinition{"Numer drzwi", "D0", false};
    model::Entity attribute;
    attribute.geometry = text;
    doc.defineBlock(model::makeBlock("Drzwi", {}, {attribute}));
    doc.addEntity(model::Insert{doc.findBlock("Drzwi")});
    return doc;
}

} // namespace

TEST_CASE("Nothing is greyed out in the Modify menu", "[ui][modify][menu]") {
    const Opened opened{{}};
    const auto* menu = opened.window.findChild<QMenuBar*>()->actions()[8]->menu();
    CHECK(greyed(*menu).isEmpty());
    // Properties, Match, ByLayer, then the three submenus of AutoCAD.
    REQUIRE(menu->actions().size() > 6);
    CHECK(menu->actions()[3]->menu() != nullptr);
    CHECK(menu->actions()[4]->menu() != nullptr);
    CHECK(menu->actions()[5]->menu() != nullptr);
}

TEST_CASE("HATCHEDIT gives hatches only what was changed", "[ui][modify]") {
    model::Document doc;
    geo::Hatch hatch;
    hatch.loops = {geo::Polyline::makeRectangle({0, 0}, {100, 100})};
    hatch.pattern = *geo::findHatchPattern("ANSI31");
    hatch.scale = 2.0;
    const auto a = doc.addEntity(hatch);
    hatch.pattern = {};
    hatch.scale = 7.0;
    const auto b = doc.addEntity(hatch);
    Opened opened{doc};
    opened.canvas().setSelection(std::array{a, b});
    bool asked = false;
    answer<HatchDialog>([](HatchDialog& dialog) {
        auto* scale = dialog.findChild<QDoubleSpinBox*>(QStringLiteral("hatchScale"));
        CHECK(geo::isClose(scale->value(), 2.0));
        scale->setValue(3.0);
    }, asked);
    opened.run("_HATCHEDIT");
    REQUIRE(asked);
    const auto saved = opened.document();
    const auto after = [&](model::EntityId id) { return std::get<geo::Hatch>(saved.findEntity(id)->geometry); };
    CHECK(geo::isClose(after(a).scale, 3.0));
    CHECK(geo::isClose(after(b).scale, 3.0));
    CHECK(after(a).pattern.name == "ANSI31");
    CHECK(after(b).pattern.isSolid());
}

TEST_CASE("EATTEDIT changes the values of the selected block", "[ui][modify][attributes]") {
    const auto doc = withDoor();
    const auto id = doc.entities().front().id;
    Opened opened{doc};
    opened.canvas().setSelection(std::array{id});
    bool asked = false;
    answer<AttributeValuesDialog>([](AttributeValuesDialog& dialog) {
        dialog.findChild<QTableWidget*>()->item(0, 2)->setText(QStringLiteral("D7"));
    }, asked);
    opened.run("_EATTEDIT");
    REQUIRE(asked);
    const auto saved = opened.document();
    const auto& insert = std::get<model::Insert>(saved.findEntity(id)->geometry);
    CHECK(model::attributeValue(insert, *model::attributesOf(*insert.block).front()) == "D7");
}

TEST_CASE("The window of ATTEDIT counts the values before it changes them", "[ui][modify][attributes]") {
    const auto doc = withDoor();
    ReplaceAttributesDialog dialog{doc, {}};
    CHECK(dialog.replacement().find.empty());
    dialog.findChild<QLineEdit*>(QStringLiteral("attributeFind"))->setText(QStringLiteral("D"));
    CHECK(core::commands::replaceAttributes(doc, dialog.replacement()).values == 1);
    auto* tag = dialog.findChild<QComboBox*>(QStringLiteral("attributeTag"));
    CHECK(tag->count() == 2);
}

TEST_CASE("BATTMAN changes a block and shows what is wrong", "[ui][modify][attributes]") {
    auto doc = withDoor();
    core::commands::UndoStack undo;
    BlockAttributesDialog dialog{doc, [&](auto change) { undo.executeAndPush(std::move(change), doc); }, "Drzwi"};
    auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("blockAttributes"));
    auto* apply = dialog.findChild<QPushButton*>(QStringLiteral("attributeApply"));
    REQUIRE(table->rowCount() == 1);
    table->item(0, 0)->setText(QStringLiteral("dwa słowa"));
    apply->click();
    CHECK_FALSE(undo.canUndo());
    table->item(0, 0)->setText(QStringLiteral("NR"));
    apply->click();
    CHECK(undo.canUndo());
    CHECK(core::commands::attributeRows(*doc.findBlock("Drzwi")).front().tag == "NR");
}

TEST_CASE("Contrast and brightness show on the print", "[ui][modify][image]") {
    const QTemporaryDir folder;
    const auto file = folder.filePath(QStringLiteral("szary.png"));
    QImage grey{10, 10, QImage::Format_RGB32};
    grey.fill(QColor{100, 100, 100});
    REQUIRE(grey.save(file));
    model::RasterImage image;
    image.file = file.toStdString();
    image.pixelsWide = image.pixelsHigh = 10;
    image.u = {100, 0};
    image.v = {0, 100};

    ImageAdjustDialog dialog{image};
    dialog.findChild<QSlider*>(QStringLiteral("adjustContrast"))->setValue(75);
    CHECK(dialog.adjusted(image).contrast == 75);
    CHECK(dialog.adjusted(image).brightness == 50);

    const auto printed = [](const model::RasterImage& shown) {
        model::Document doc;
        doc.addEntity(shown);
        model::Layout sheet;
        sheet.width = sheet.height = 100.0;
        QImage out{100, 100, QImage::Format_RGB32};
        out.fill(Qt::white);
        QPainter painter{&out};
        paintPage(painter, doc, modelPage(doc, sheet, 1.0), 1.0);
        painter.end();
        return out.pixelColor(50, 50).red();
    };
    CHECK(printed(image) == 100);
    CHECK(printed(dialog.adjusted(image)) == 73); // twice as far from the middle
    image.brightness = 75;
    CHECK(printed(image) == 178); // half way to white
}

TEST_CASE("A command without a selection waits for one", "[ui][modify]") {
    model::Document doc;
    geo::Text text;
    text.setContent("Salon");
    text.annotation.setScales({0.01});
    const auto id = doc.addEntity(text);
    Opened opened{doc};
    const auto scales = [&] { return std::get<geo::Text>(opened.document().findEntity(id)->geometry).annotation.scales.size(); };
    opened.run("_AIOBJECTSCALEADD");
    CHECK(opened.canvas().activeDrawTool() == tools::ToolKind::PickObjects);
    opened.canvas().setSelection(std::array{id});
    opened.run("");
    CHECK(scales() == 2);
    opened.run("_AIOBJECTSCALEREMOVE"); // still selected
    CHECK(scales() == 1);
}

TEST_CASE("Frames, white backgrounds and clipped viewports show on the print", "[ui][modify][image][viewport]") {
    const auto painted = [](const model::Document& doc, const PlotPage& page) {
        QImage out{100, 100, QImage::Format_RGB32};
        out.fill(Qt::green);
        QPainter painter{&out};
        paintPage(painter, doc, page, 1.0);
        painter.end();
        return out;
    };
    SECTION("images") {
        const QTemporaryDir folder;
        const auto file = folder.filePath(QStringLiteral("clear.png"));
        QImage clear{10, 10, QImage::Format_ARGB32};
        clear.fill(Qt::transparent);
        REQUIRE(clear.save(file));
        model::RasterImage image;
        image.file = file.toStdString();
        image.pixelsWide = image.pixelsHigh = 10;
        image.position = {20, 20};
        image.u = {60, 0};
        image.v = {0, 60};
        model::Document doc;
        const auto id = doc.addEntity(image);
        model::Layout sheet;
        sheet.width = sheet.height = 100.0;
        const PlotPage page{sheet, model::SheetView{{50, 50}, 100, 100, {50, 50}, 1.0}};
        const auto plain = painted(doc, page);
        const auto below = plain.pixelColor(50, 50);
        CHECK(plain.pixelColor(20, 50) == below); // no frame

        auto entity = *doc.findEntity(id);
        std::get<model::RasterImage>(entity.geometry).transparent = false;
        core::commands::ModifyEntitiesCommand{std::vector{*doc.findEntity(id)}, std::vector{entity}, "TEST"}.execute(doc);
        CHECK(painted(doc, page).pixelColor(50, 50) == QColor{Qt::white});

        doc.setImageSettings({.imageFrames = model::FrameMode::Printed});
        const auto framed = painted(doc, page);
        bool dark = false;
        for (int x = 17; x < 24; ++x) {
            dark = dark || framed.pixelColor(x, 50).lightness() < 100;
        }
        CHECK(dark);
    }
    SECTION("viewports") {
        model::Document doc;
        geo::Hatch hatch;
        hatch.loops = {geo::Polyline::makeRectangle({-500, -500}, {500, 500})};
        doc.addEntity(hatch);
        auto layout = doc.makeLayout();
        layout.width = layout.height = 100.0;
        doc.setLayouts({layout});
        const auto space = doc.layouts().front().id;
        doc.setCurrentSpace(space);
        const model::SheetView whole{{50, 50}, 80, 80, {0, 0}, 1.0};
        doc.addEntity(whole.clippedTo({{10, 10}, {90, 10}, {90, 90}}));
        const auto out = painted(doc, PlotPage{doc.layouts().front()});
        CHECK(out.pixelColor(70, 70) != out.pixelColor(30, 30));
        CHECK(out.pixelColor(30, 30) == out.pixelColor(2, 2));
    }
}
