// HISTORY: the panel with the versions of a drawing.

#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CompareDialog.hpp>
#include <pongocad/ui/DrawingHistory.hpp>
#include <pongocad/ui/HistoryPanel.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QTemporaryDir>
#include <QTreeWidget>

#include <algorithm>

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

template <typename Done> bool waitFor(Done done) {
    constexpr int kLongest = 10'000;
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < kLongest) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return done();
}

struct Shown {
    QTemporaryDir folder{};
    QString path{folder.filePath(QStringLiteral("plan.pongo"))};
    ui::DrawingHistory history{path};
    ui::MainWindow window{};
    ui::HistoryPanel* panel{window.findChild<ui::HistoryPanel*>()};
    QTreeWidget* versions{panel->findChild<QTreeWidget*>(QStringLiteral("versions"))};
    QTreeWidget* changes{panel->findChild<QTreeWidget*>(QStringLiteral("historyChanges"))};
    QLabel* summary{panel->findChild<QLabel*>(QStringLiteral("historySummary"))};
    QLabel* state{panel->findChild<QLabel*>(QStringLiteral("historyState"))};

    /// The latest version has three lines, the first one a single line; the drawing has four.
    Shown() {
        REQUIRE(history.add(lines(1), QStringLiteral("Ściany")));
        REQUIRE(history.add(lines(3), QStringLiteral("Okna")));
        REQUIRE(io::native::saveFile(lines(4), ui::toPath(path)));
        window.resize(1400, 900);
        window.show();
        REQUIRE(window.openDrawingFile(path));
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QApplication::processEvents();
    }
    void open(int count = 2) {
        run("HISTORIA");
        REQUIRE(waitFor([&] { return versions->topLevelItemCount() == count; }));
    }
    QAction* action(const char* name) const { return panel->findChild<QAction*>(QLatin1String{name}); }
    void choose(std::initializer_list<int> rows) const {
        versions->clearSelection();
        for (const int row : rows) {
            versions->topLevelItem(row)->setSelected(true);
        }
    }
    const QTreeWidget* differences() const { return window.findChild<ui::CompareDialog*>()->findChild<QTreeWidget*>(); }
};

} // namespace

TEST_CASE("HISTORY lists the versions and what each of them changed", "[ui][history]") {
    Shown shown;
    CHECK(shown.panel->isHidden());
    shown.open();
    CHECK(shown.panel->isVisible());
    CHECK(shown.state->isHidden());
    CHECK(shown.versions->topLevelItem(0)->text(0) == QStringLiteral("Okna"));
    CHECK_FALSE(shown.action("historyCompare")->isEnabled());

    shown.choose({0});
    REQUIRE(waitFor([&] { return shown.changes->topLevelItemCount() == 1; }));
    CHECK(shown.changes->topLevelItem(0)->text(0) == QStringLiteral("Dodane (2)")); // since the version before, not till now
    CHECK(shown.panel->findChild<QPlainTextEdit*>(QStringLiteral("historyDescription"))->toPlainText().startsWith(QStringLiteral("Okna\n")));
    const auto view = shown.window.findChild<ui::CanvasWidget*>()->shownArea();
    shown.changes->setCurrentItem(shown.changes->topLevelItem(0)->child(0));
    CHECK(shown.window.findChild<ui::CanvasWidget*>()->shownArea().width != view.width);

    // What that version added is seen in its colour, and goes with the choice.
    const auto* canvas = shown.window.findChild<ui::CanvasWidget*>();
    shown.changes->clearSelection(); // keys left down by another test would add to it
    shown.changes->setCurrentItem(shown.changes->topLevelItem(0)->child(1));
    REQUIRE(canvas->showsPastChange());
    CHECK(canvas->comparedLook()->onlyThere.size() == 1);

    shown.choose({1});
    CHECK(shown.changes->topLevelItemCount() == 0);
    CHECK_FALSE(canvas->showsComparison());
    CHECK(waitFor([&] { return shown.summary->text() == QStringLiteral("Pierwsza wersja. Obiekty: 1"); }));
    shown.run("HISTORIA");
    CHECK(shown.panel->isHidden());
}

TEST_CASE("A version is compared with the drawing and opened as a copy", "[ui][history]") {
    Shown shown;
    shown.open();
    shown.choose({1});
    emit shown.versions->itemDoubleClicked(shown.versions->topLevelItem(1), 0);
    REQUIRE(shown.differences()->topLevelItemCount() == 1);
    CHECK(shown.differences()->topLevelItem(0)->text(0) == QStringLiteral("Dodane (3)"));

    shown.action("historyOpen")->trigger();
    CHECK(shown.window.windowTitle().contains(QStringLiteral("plan (")));
    CHECK(waitFor([&] { return shown.versions->topLevelItemCount() == 0; })); // the copy has no file, so no versions
    CHECK(shown.panel->findChild<QPushButton*>(QStringLiteral("historySaveFile"))->isVisible());
    CHECK_FALSE(shown.action("historySave")->isEnabled());
}

TEST_CASE("Two versions are compared with each other", "[ui][history]") {
    Shown shown;
    shown.open();
    shown.choose({0, 1});
    CHECK_FALSE(shown.action("historyOpen")->isEnabled());
    CHECK_FALSE(shown.action("historyRemove")->isEnabled());
    REQUIRE(waitFor([&] { return shown.changes->topLevelItemCount() == 1; }));
    CHECK(shown.changes->topLevelItem(0)->text(0) == QStringLiteral("Dodane (2)"));
    shown.action("historyCompare")->trigger();
    REQUIRE(shown.differences()->topLevelItemCount() == 1);
    CHECK(shown.differences()->topLevelItem(0)->text(0) == QStringLiteral("Dodane (2)"));
}

TEST_CASE("The history follows the drawing", "[ui][history]") {
    Shown shown;
    shown.open();
    shown.choose({1});
    REQUIRE(shown.window.saveVersion(QStringLiteral("Dach")));
    REQUIRE(waitFor([&] { return shown.versions->topLevelItemCount() == 3; }));
    CHECK(shown.versions->topLevelItem(2)->isSelected()); // the one that was chosen
    CHECK(shown.versions->selectedItems().size() == 1);

    auto* search = shown.panel->findChild<QLineEdit*>(QStringLiteral("historySearch"));
    search->setText(QStringLiteral("okn"));
    CHECK(shown.versions->topLevelItem(0)->isHidden());
    CHECK_FALSE(shown.versions->topLevelItem(1)->isHidden());
    CHECK(shown.versions->selectedItems().isEmpty()); // hidden ones are not chosen
    search->clear();
    CHECK_FALSE(shown.versions->topLevelItem(0)->isHidden());

    shown.run("NOWY");
    CHECK(shown.versions->topLevelItemCount() == 0);
    CHECK(shown.panel->isVisible());
}

TEST_CASE("A history that cannot be read says why", "[ui][history]") {
    Shown shown;
    QFile file{shown.history.file()};
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write("rubbish");
    file.close();
    shown.run("HISTORIA");
    CHECK(waitFor([&] { return shown.state->text().contains(QStringLiteral("uszkodzona")); }));
}

TEST_CASE("The history lies above the command line, or beside the drawing", "[ui][history][docks]") {
    Shown shown;
    const auto* command = shown.window.findChild<QDockWidget*>(QStringLiteral("CommandLineDock"));
    REQUIRE(command != nullptr);
    QApplication::processEvents();
    const int height = command->height();
    shown.open();
    const int own = shown.panel->height();
    CHECK(command->height() == height);
    for (int i = 0; i < 2; ++i) { // the drawing gets the room back, not the command line
        shown.panel->close();
        QApplication::processEvents();
        CHECK(command->height() == height);
        shown.run("HISTORIA");
        CHECK(shown.panel->height() == own);
        CHECK(command->height() == height);
    }
    CHECK(shown.panel->geometry().bottom() < command->geometry().top());
    const auto* splitter = shown.panel->findChild<QSplitter*>(QStringLiteral("historySplitter"));
    CHECK(splitter->orientation() == Qt::Horizontal);
    shown.window.addDockWidget(Qt::RightDockWidgetArea, shown.panel);
    CHECK(waitFor([&] { return splitter->orientation() == Qt::Vertical; }));
}
