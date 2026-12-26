// The block manager and the block editor in the main window.

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/BlockManagerDialog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QFrame>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace native = pongocad::io::native;
using pongocad::ui::BlockManagerDialog;
using pongocad::ui::CanvasWidget;
using pongocad::ui::MainWindow;

namespace {

model::Entity part(model::EntityGeometry geometry) {
    model::Entity entity;
    entity.geometry = std::move(geometry);
    return entity;
}

/// A window with a saved drawing: "Okno" inserted twice.
struct Session {
    QTemporaryDir folder;
    std::filesystem::path path;
    MainWindow window;
    CanvasWidget* canvas{nullptr};

    Session() {
        QSettings{}.remove(QStringLiteral("files/recent"));
        path = std::filesystem::path{folder.path().toStdU16String()} / "rysunek.pongo";
        model::Document doc;
        const auto block = model::makeBlock("Okno", {}, {part(geo::Circle{{0, 0}, 10.0})});
        doc.addEntity(model::Insert{block, {0, 0}, 1.0, 1.0, {}});
        doc.addEntity(model::Insert{block, {100, 0}, 1.0, 1.0, {}});
        REQUIRE(native::saveFile(doc, path));
        REQUIRE(window.openDrawingFile(QString::fromStdU16String(path.u16string())));
        canvas = window.findChild<CanvasWidget*>();
        REQUIRE(canvas != nullptr);
        canvas->resize(600, 400);
        canvas->zoomExtents();
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(
            &window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command))
        );
    }
    void doubleClick(const geo::Vec2& world) {
        const QPointF at = canvas->worldToScreen(world);
        for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease, QEvent::MouseButtonDblClick}) {
            QMouseEvent event{type, at, at, Qt::LeftButton,
                              type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier};
            QApplication::sendEvent(canvas, &event);
        }
    }
    void addLine() {
        run("LINIA");
        for (const char* point : {"0,0", "50,0"}) {
            REQUIRE(canvas->submitToolInput(QString::fromUtf8(point)));
        }
        canvas->finishActiveTool();
    }
    [[nodiscard]] bool isEditing() const {
        return !window.findChild<QFrame*>(QStringLiteral("blockEditBar"))->isHidden();
    }
    void press(const char* button) { window.findChild<QPushButton*>(QString::fromLatin1(button))->click(); }
    [[nodiscard]] model::Document saved() const {
        auto loaded = native::loadFile(path);
        REQUIRE(loaded);
        return std::move(*loaded);
    }
};

/// Presses a button of the message box that is about to appear.
void answerNext(const QString& text) {
    QTimer::singleShot(0, [text] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        REQUIRE(box != nullptr);
        for (auto* button : box->buttons()) {
            if (button->text() == text) {
                button->click();
                return;
            }
        }
        box->reject();
        FAIL("no such button");
    });
}

} // namespace

TEST_CASE("A double click opens a block, saving changes all its inserts", "[ui][block]") {
    Session s;
    CHECK_FALSE(s.isEditing());
    s.doubleClick({10, 0});
    REQUIRE(s.isEditing());
    CHECK(s.window.windowTitle().contains(QStringLiteral("Okno")));
    s.addLine();
    s.press("saveBlockEdit");
    CHECK_FALSE(s.isEditing());
    CHECK(s.window.isWindowModified());

    s.run("ZAPISZ");
    const auto doc = s.saved();
    REQUIRE(doc.entityCount() == 2);
    CHECK(doc.findBlock("Okno")->entities.size() == 2);
    CHECK(geo::isClose(doc.entities()[1].boundingBox().max.x, 150.0));

    s.run("COFNIJ"); // one step takes the whole edit back
    s.run("ZAPISZ");
    CHECK(s.saved().findBlock("Okno")->entities.size() == 1);
}

TEST_CASE("Leaving the editor without saving changes nothing", "[ui][block]") {
    Session s;
    s.doubleClick({10, 0});
    s.addLine();
    s.press("discardBlockEdit");
    CHECK_FALSE(s.isEditing());
    CHECK_FALSE(s.window.isWindowModified());
}

TEST_CASE("Saving the file while editing keeps the whole drawing", "[ui][block]") {
    Session s;
    s.doubleClick({10, 0});
    s.addLine();
    CHECK(s.window.isWindowModified());
    s.run("ZAPISZ");
    CHECK(s.isEditing());
    CHECK_FALSE(s.window.isWindowModified());
    const auto doc = s.saved();
    CHECK(doc.entityCount() == 2);
    CHECK(doc.findBlock("Okno")->entities.size() == 2);
}

TEST_CASE("Closing the editor asks about changes", "[ui][block]") {
    Session s;
    s.doubleClick({10, 0});
    s.addLine();
    answerNext(QStringLiteral("Anuluj"));
    s.run("BZM");
    CHECK(s.isEditing());
    answerNext(QStringLiteral("Nie zapisuj"));
    s.run("BZM");
    CHECK_FALSE(s.isEditing());
    s.doubleClick({10, 0});
    s.addLine();
    answerNext(QStringLiteral("Zapisz"));
    s.run("BZM");
    CHECK_FALSE(s.isEditing());
    s.run("ZAPISZ");
    CHECK(s.saved().findBlock("Okno")->entities.size() == 2);
}

TEST_CASE("Layouts and other blocks wait until the editor is closed", "[ui][block]") {
    Session s;
    s.doubleClick({10, 0});
    s.run("NOWYUKŁAD");
    s.run("BLOKI"); // no dialog that would wait here
    s.press("discardBlockEdit");
    CHECK_FALSE(s.window.isWindowModified());
}

TEST_CASE("The block manager renames and removes", "[ui][block]") {
    model::Document doc;
    pongocad::core::commands::UndoStack undo;
    const auto used = model::makeBlock("Okno", {}, {part(geo::Circle{{0, 0}, 10.0})});
    doc.addEntity(model::Insert{used, {0, 0}, 1.0, 1.0, {}});
    doc.defineBlock(model::makeBlock("Stary", {}, {part(geo::Circle{{0, 0}, 1.0})}));

    BlockManagerDialog dialog{
        doc, [](const auto&, const QSize& size) { return QPixmap{size}; },
        [&](std::unique_ptr<pongocad::core::commands::Command> change) { undo.executeAndPush(std::move(change), doc); }
    };
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("managedBlocks"));
    auto* remove = dialog.findChild<QPushButton*>(QStringLiteral("removeBlock"));
    REQUIRE(list->count() == 2);
    CHECK(dialog.chosenBlock() == "Okno");
    CHECK_FALSE(remove->isEnabled());

    CHECK_FALSE(dialog.renameChosen(QStringLiteral("Stary")).isEmpty());
    CHECK_FALSE(dialog.renameChosen(QStringLiteral("a/b")).isEmpty());
    CHECK(dialog.renameChosen(QStringLiteral(" Okno 2 ")).isEmpty());
    CHECK(dialog.chosenBlock() == "Okno 2");
    CHECK(doc.findBlock("Okno 2"));

    dialog.removeUnused();
    CHECK(list->count() == 1);
    CHECK_FALSE(doc.findBlock("Stary"));
    undo.undo(doc);
    CHECK(doc.findBlock("Stary"));
}
