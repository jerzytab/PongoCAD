// Selecting groups on the canvas, and WBLOCK.

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Groups.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QRadioButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>

#include <functional>

using namespace pongocad;
using namespace pongocad::ui;
namespace geo = core::geometry;
namespace model = core::model;

namespace {

/// On the circles, away from their grips.
const geo::Vec2 kOnA = geo::Vec2::fromPolar(20.0, geo::Angle::fromDegrees(30));
const geo::Vec2 kOnB = kOnA + geo::Vec2{200, 0};

/// Two circles, a locked one and a block, on a canvas of a fixed size.
struct Opened {
    QTemporaryDir folder;
    MainWindow window;
    CanvasWidget* canvas{nullptr};
    model::EntityId a{};
    model::EntityId b{};
    model::EntityId locked{};

    Opened() {
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
        model::Document doc;
        a = doc.addEntity(geo::Circle{{0, 0}, 20.0});
        b = doc.addEntity(geo::Circle{{200, 0}, 20.0});
        const auto layer = doc.addLayer("closed", {});
        locked = doc.addEntity(geo::Circle{{100, 0}, 5.0}, layer);
        auto closed = *doc.findLayer(layer);
        closed.locked = true;
        doc.updateLayer(closed);
        const auto group = std::make_shared<const model::ObjectGroup>();
        for (const auto id : {a, b, locked}) {
            auto entity = *doc.findEntity(id);
            entity.group = group;
            doc.updateEntity(entity);
        }
        model::Entity line;
        line.geometry = geo::LineSegment{{5, 5}, {25, 5}};
        doc.defineBlock(model::makeBlock("Gate", {5, 5}, {line}));
        const auto path = folder.filePath(QStringLiteral("groups.pongo"));
        REQUIRE(io::native::saveFile(doc, toPath(path)));
        REQUIRE(window.openDrawingFile(path));
        canvas = window.findChild<CanvasWidget*>();
        canvas->resize(800, 600);
        static_cast<void>(canvas->grab()); // a window that is not shown learns its size only now
        canvas->zoomExtents();
    }
    ~Opened() { QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, false); }
    Opened(const Opened&) = delete;
    Opened& operator=(const Opened&) = delete;

    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QCoreApplication::processEvents();
    }
    void click(const geo::Vec2& world, Qt::KeyboardModifiers held = Qt::NoModifier) {
        const QPointF at = canvas->worldToScreen(world);
        for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event{type, at, at, Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, held};
            QApplication::sendEvent(canvas, &event);
        }
    }
    [[nodiscard]] std::size_t selected() const { return canvas->selectedEntityIds().size(); }
};

/// Answers the window that opens next.
void whenOpen(const std::function<void(QDialog&)>& answer, int tries = 100) {
    QTimer::singleShot(10, qApp, [answer, tries] {
        if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
            answer(*dialog);
        } else if (tries > 0) {
            whenOpen(answer, tries - 1);
        }
    });
}

void chooseFile(QDialog& dialog, const QString& path) {
    auto* files = qobject_cast<QFileDialog*>(&dialog);
    REQUIRE(files != nullptr);
    files->setDirectory(QFileInfo{path}.absolutePath());
    files->findChild<QLineEdit*>(QStringLiteral("fileNameEdit"))->setText(path);
    dialog.accept();
}

} // namespace

TEST_CASE("A click selects a whole group unless that is off", "[ui][group]") {
    Opened own;
    own.click(kOnA);
    CHECK(own.canvas->isEntitySelected(own.a));
    CHECK(own.canvas->isEntitySelected(own.b));
    CHECK_FALSE(own.canvas->isEntitySelected(own.locked));
    own.click(kOnB, Qt::ShiftModifier);
    CHECK(own.selected() == 0);

    own.run("_PICKSTYLE");
    own.click(kOnA);
    CHECK(own.selected() == 1);
    own.run("_PICKSTYLE");
    own.canvas->clearSelection();
    own.click(kOnA);
    own.run("_UNGROUP");
    own.canvas->clearSelection();
    own.click(kOnA);
    CHECK(own.selected() == 1);
}

TEST_CASE("WBLOCK writes a block to a file of its own", "[ui][group][wblock]") {
    Opened own;
    const auto path = own.folder.filePath(QStringLiteral("gate.pongo"));
    whenOpen([&](QDialog& dialog) {
        CHECK(dialog.findChild<QRadioButton*>(QStringLiteral("writeBlock"))->isChecked());
        CHECK(dialog.findChild<QComboBox*>(QStringLiteral("writtenBlock"))->currentText() == QStringLiteral("Gate"));
        whenOpen([&](QDialog& files) { chooseFile(files, path); });
        dialog.accept();
    });
    own.run("_WBLOCK");
    const auto written = io::native::loadFile(toPath(path));
    REQUIRE(written);
    REQUIRE(written->entityCount() == 1);
    CHECK(geo::areClose(std::get<geo::LineSegment>(written->entities().front().geometry).end, {20, 0}));
}

TEST_CASE("WBLOCK writes the selected objects from their base point", "[ui][group][wblock]") {
    Opened own;
    const auto path = own.folder.filePath(QStringLiteral("part.dxf"));
    own.click(kOnA);
    whenOpen([&](QDialog& dialog) {
        CHECK(dialog.findChild<QRadioButton*>(QStringLiteral("writeObjects"))->isChecked());
        dialog.accept();
    });
    own.run("_WBLOCK");
    REQUIRE(own.canvas->activeDrawTool() == tools::ToolKind::PickPoint);
    whenOpen([&](QDialog& files) { chooseFile(files, path); });
    REQUIRE(own.canvas->submitToolInput(QStringLiteral("200,0")));
    QCoreApplication::processEvents();
    const auto written = loadDrawing(toPath(path));
    REQUIRE(written);
    REQUIRE(written->document.entityCount() == 2);
    CHECK(geo::areClose(std::get<geo::Circle>(written->document.entities().back().geometry).center, {0, 0}));
    CHECK(model::groupsOf(written->document).empty()); // the locked one was left behind
}

TEST_CASE("Two clicks draw a window and dragging draws a lasso", "[ui][lasso]") {
    Opened own;
    own.run("_PICKSTYLE"); // single objects
    const auto send = [&](QEvent::Type type, const geo::Vec2& world, Qt::MouseButton button, Qt::MouseButtons held) {
        const QPointF at = own.canvas->worldToScreen(world);
        QMouseEvent event{type, at, at, button, held, Qt::NoModifier};
        QApplication::sendEvent(own.canvas, &event);
    };
    const auto lasso = [&](const std::vector<geo::Vec2>& path) {
        own.canvas->clearSelection();
        send(QEvent::MouseButtonPress, path.front(), Qt::LeftButton, Qt::LeftButton);
        for (const auto& point : path) {
            send(QEvent::MouseMove, point, Qt::NoButton, Qt::LeftButton);
        }
        send(QEvent::MouseButtonRelease, path.back(), Qt::LeftButton, Qt::NoButton);
    };
    // Around both circles but not over the second one, begun to the right.
    lasso({{-30, 30}, {60, 30}, {60, -60}, {230, -60}, {230, -30}, {30, -30}, {-30, -30}});
    CHECK(own.canvas->isEntitySelected(own.a));
    CHECK_FALSE(own.canvas->isEntitySelected(own.b));
    // Over a part of the first circle: only when begun to the left.
    lasso({{0, 30}, {40, 30}, {40, -30}, {0, -30}});
    CHECK(own.selected() == 0);
    lasso({{40, 30}, {0, 30}, {0, -30}, {40, -30}});
    CHECK(own.canvas->isEntitySelected(own.a));

    own.canvas->clearSelection();
    own.click({-30, 30});
    CHECK(own.selected() == 0);
    send(QEvent::MouseMove, {60, 0}, Qt::NoButton, Qt::NoButton);
    own.click({230, -30});
    CHECK(own.selected() == 2);
}

TEST_CASE("The window of groups names, selects and takes them apart", "[ui][group]") {
    Opened own;
    whenOpen([](QDialog& dialog) {
        auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("groups"));
        REQUIRE(table->rowCount() == 1);
        CHECK(table->item(0, 2)->text() == QLatin1String{"3"});
        table->item(0, 0)->setText(QStringLiteral("a/b"));
        CHECK(table->item(0, 0)->text().isEmpty());
        table->item(0, 0)->setText(QStringLiteral("Schody"));
        table->item(0, 1)->setText(QStringLiteral("Parter"));
        dialog.findChild<QPushButton*>(QStringLiteral("groupSelect"))->click();
    });
    own.run("_CLASSICGROUP");
    CHECK(own.selected() == 2); // not the one on a locked layer

    const auto path = own.folder.filePath(QStringLiteral("groups.pongo"));
    own.run("_QSAVE");
    const auto saved = io::native::loadFile(toPath(path));
    REQUIRE(saved);
    REQUIRE(model::groupsOf(*saved).size() == 1);
    CHECK(model::groupsOf(*saved).front().group->name == "Schody");
    CHECK(model::groupsOf(*saved).front().group->description == "Parter");

    whenOpen([](QDialog& dialog) {
        dialog.findChild<QPushButton*>(QStringLiteral("groupTakeApart"))->click();
        CHECK(dialog.findChild<QTableWidget*>(QStringLiteral("groups"))->rowCount() == 0);
        CHECK_FALSE(dialog.findChild<QPushButton*>(QStringLiteral("groupSelect"))->isEnabled());
        dialog.reject();
    });
    own.run("_CLASSICGROUP");
    own.canvas->clearSelection();
    own.click(kOnA);
    CHECK(own.selected() == 1);
}

TEST_CASE("A group is chosen from the list while a command waits for objects", "[ui][group]") {
    Opened own;
    own.run("_ERASE");
    CHECK_FALSE(own.canvas->submitToolInput(QStringLiteral("_LINE"))); // another command
    whenOpen([](QDialog& dialog) {
        CHECK(dialog.findChild<QPushButton*>(QStringLiteral("groupTakeApart")) == nullptr);
        dialog.findChild<QPushButton*>(QStringLiteral("groupSelect"))->click();
    });
    CHECK(own.canvas->submitToolInput(QStringLiteral("g")));
    CHECK(own.selected() == 2);
    own.canvas->finishActiveTool();
    own.run("_QSAVE");
    const auto saved = io::native::loadFile(toPath(own.folder.filePath(QStringLiteral("groups.pongo"))));
    REQUIRE(saved);
    CHECK(saved->findEntity(own.a) == nullptr);
    CHECK(saved->findEntity(own.b) == nullptr);
    CHECK(saved->findEntity(own.locked) != nullptr);
}

TEST_CASE("GROUP takes a name typed while its objects are selected", "[ui][group]") {
    Opened own;
    own.click(kOnA);
    own.run("_UNGROUP");
    own.canvas->clearSelection();
    own.run("_GROUP");
    CHECK(own.canvas->submitToolInput(QStringLiteral("_N")));
    CHECK(own.canvas->submitToolInput(QStringLiteral("Klatka schodowa")));
    own.click(kOnA);
    own.click(kOnB);
    CHECK(own.selected() == 2);
    own.canvas->finishActiveTool();
    own.run("_QSAVE");
    const auto saved = io::native::loadFile(toPath(own.folder.filePath(QStringLiteral("groups.pongo"))));
    REQUIRE(saved);
    const auto* entity = saved->findEntity(own.b);
    REQUIRE((entity != nullptr && entity->group));
    CHECK(entity->group->name == "Klatka schodowa");
}
