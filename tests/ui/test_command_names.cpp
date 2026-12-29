// Commands that are other names or shorter ways of what the menus do.

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Layout.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAbstractButton>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QInputDialog>
#include <QMessageBox>
#include <QStandardPaths>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>

#include <functional>

using namespace pongocad;
using namespace pongocad::ui;
namespace geo = core::geometry;
namespace model = core::model;

namespace {

struct Opened {
    QTemporaryDir folder;
    MainWindow window;
    CanvasWidget* canvas{nullptr};

    explicit Opened(const model::Document& doc) {
        const auto path = folder.filePath(QStringLiteral("names.pongo"));
        REQUIRE(io::native::saveFile(doc, toPath(path)));
        REQUIRE(window.openDrawingFile(path));
        canvas = window.findChild<CanvasWidget*>();
        canvas->resize(800, 600);
        static_cast<void>(canvas->grab()); // a window that is not shown learns its size only now
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QCoreApplication::processEvents();
    }
};

/// Answers the window that opens next.
template <typename Dialog>
void whenOpen(const std::function<void(Dialog&)>& answer, int tries = 100) {
    QTimer::singleShot(10, qApp, [answer, tries] {
        if (auto* dialog = qobject_cast<Dialog*>(QApplication::activeModalWidget())) {
            answer(*dialog);
        } else if (tries > 0) {
            whenOpen<Dialog>(answer, tries - 1);
        }
    });
}

} // namespace

TEST_CASE("SNAP switches the snap to the grid", "[ui][names]") {
    Opened own{model::Document{}};
    const bool before = own.canvas->isGridSnapEnabled();
    own.run("_SNAP");
    CHECK(own.canvas->isGridSnapEnabled() != before);
    own.run("_SNAP");
    CHECK(own.canvas->isGridSnapEnabled() == before);
}

TEST_CASE("MSPACE opens a viewport and PSPACE closes it", "[ui][names]") {
    model::Document doc;
    doc.addEntity(geo::Circle{{0, 0}, 10});
    core::commands::UndoStack undo;
    undo.executeAndPush(core::commands::addLayout(doc, doc.makeLayout()), doc);
    doc.setCurrentSpace(model::SpaceId::model());
    Opened own{doc};
    own.run("_MSPACE"); // in the model there is nothing to open
    CHECK_FALSE(own.canvas->isInSheetView());
    const auto name = QString::fromStdString(doc.layouts().front().name);
    for (auto* button : own.window.findChildren<QAbstractButton*>()) {
        if (button->text() == name) {
            button->click();
            break;
        }
    }
    REQUIRE(own.canvas->isPaperSpace());
    own.run("_MSPACE");
    CHECK(own.canvas->isInSheetView());
    own.run("_PSPACE");
    CHECK_FALSE(own.canvas->isInSheetView());
}

TEST_CASE("VIEWGO shows a view by its name", "[ui][names]") {
    model::Document doc;
    doc.addEntity(geo::Circle{{0, 0}, 10});
    model::NamedView far{"far", model::SpaceId::model(), {}};
    far.area.center = {5000, 5000};
    far.area.width = 100;
    far.area.height = 80;
    doc.setNamedViews({far});
    Opened own{doc};
    whenOpen<QInputDialog>([](QInputDialog& dialog) {
        CHECK(dialog.comboBoxItems() == QStringList{QStringLiteral("far")});
        dialog.accept();
    });
    own.run("_VIEWGO");
    CHECK(own.canvas->shownArea().center.distanceTo({5000, 5000}) < 1.0);
}

TEST_CASE("DRAWINGRECOVERY restores copies nobody uses", "[ui][names]") {
    Opened own{model::Document{}};
    auto* tabs = own.window.findChild<QTabBar*>(QStringLiteral("drawingTabs"));
    const int before = tabs->count();
    const QDir copies{QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/autosave")};
    REQUIRE(copies.mkpath(QStringLiteral(".")));
    const auto copy = copies.filePath(QStringLiteral("forsaken.pongo"));
    model::Document lost;
    lost.addEntity(geo::Circle{{0, 0}, 10});
    REQUIRE(io::native::saveFile(lost, toPath(copy)));

    whenOpen<QMessageBox>([](QMessageBox& box) { box.button(QMessageBox::No)->click(); });
    own.run("_DRAWINGRECOVERY");
    CHECK(QFile::exists(copy));
    CHECK(tabs->count() == before);

    whenOpen<QMessageBox>([](QMessageBox& box) { box.button(QMessageBox::Yes)->click(); });
    own.run("_DRAWINGRECOVERY");
    CHECK(tabs->count() > before);
    CHECK_FALSE(QFile::exists(copy)); // it belongs to the window now

    // Another window leaves it alone.
    Opened other{model::Document{}};
    auto* otherTabs = other.window.findChild<QTabBar*>(QStringLiteral("drawingTabs"));
    const int others = otherTabs->count();
    bool told = false;
    whenOpen<QMessageBox>([&](QMessageBox& box) {
        told = box.standardButtons() == QMessageBox::Ok;
        box.close();
    });
    other.run("_DRAWINGRECOVERY");
    CHECK(told);
    CHECK(otherTabs->count() == others);
    const auto mine = copies.entryList({QStringLiteral("*_*.pongo")});
    CHECK(mine.size() == 1);
    for (const auto& name : mine) {
        QFile::remove(copies.filePath(name));
    }
}
