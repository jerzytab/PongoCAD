// Toolbars and panels stay where the user has put them, also after the program is started again.

#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QMenu>
#include <QScreen>
#include <QSettings>
#include <QTabBar>
#include <QToolBar>

namespace {

struct Session {
    pongocad::ui::MainWindow window;

    Session() {
        window.restoreArrangement();
        window.setWindowState(Qt::WindowNoState);
        window.show();
        window.resize(1500, 900); // the screen of the tests is smaller, and a restored window has to fit
        QCoreApplication::processEvents();
        run("NOWY");
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QCoreApplication::processEvents();
    }
    [[nodiscard]] QToolBar& bar(const char* name) const { return *window.findChild<QToolBar*>(QString::fromLatin1(name)); }
    [[nodiscard]] QDockWidget& panel(const char* name) const { return *window.findChild<QDockWidget*>(QString::fromLatin1(name)); }
    void toStartPage() { window.findChild<QTabBar*>(QStringLiteral("drawingTabs"))->setCurrentIndex(0); }
    void startPageAndBack() {
        toStartPage();
        CHECK(bar("LayersToolbar").isHidden());
        CHECK(panel("CommandLineDock").isHidden());
        run("NOWY");
    }
};

struct CleanSettings {
    CleanSettings() { QSettings{}.remove(QStringLiteral("window")); }
    ~CleanSettings() { QSettings{}.remove(QStringLiteral("window")); }
};

} // namespace

TEST_CASE("Toolbars and panels are remembered between sessions", "[ui][arrangement]") {
    const CleanSettings clean;
    int width = 0;
    {
        Session first;
        CHECK_FALSE(first.bar("UcsToolbar").isHidden());
        CHECK(first.panel("CommandLineDock").height() > 60);
        first.window.addToolBar(Qt::BottomToolBarArea, &first.bar("StylesToolbar"));
        first.bar("UcsToolbar").hide();
        first.run("WŁAŚCIWOŚCI");
        first.window.addDockWidget(Qt::LeftDockWidgetArea, &first.panel("PropertiesPanel"));
        QCoreApplication::processEvents();
        first.window.resizeDocks({&first.panel("PropertiesPanel")}, {410}, Qt::Horizontal);
        QCoreApplication::processEvents();
        width = first.panel("PropertiesPanel").width();
        CHECK(width > 380);
        first.startPageAndBack();
        CHECK(first.panel("PropertiesPanel").width() == width);
        first.toStartPage();
        first.window.close(); // from the start page, where all of it is hidden
    }
    Session second;
    CHECK(second.window.toolBarArea(&second.bar("StylesToolbar")) == Qt::BottomToolBarArea);
    CHECK(second.bar("UcsToolbar").isHidden());
    CHECK_FALSE(second.bar("LayersToolbar").isHidden());
    CHECK(second.window.dockWidgetArea(&second.panel("PropertiesPanel")) == Qt::LeftDockWidgetArea);
    CHECK_FALSE(second.panel("PropertiesPanel").isHidden());
    CHECK(second.panel("PropertiesPanel").width() == width);

    for (auto* action : second.window.findChildren<QAction*>()) {
        if (action->text() == QStringLiteral("Przywróć domyślny układ")) {
            action->trigger();
            break;
        }
    }
    QCoreApplication::processEvents();
    CHECK(second.window.toolBarArea(&second.bar("StylesToolbar")) == Qt::TopToolBarArea);
    CHECK_FALSE(second.bar("UcsToolbar").isHidden());
    CHECK(second.panel("PropertiesPanel").isHidden());
    CHECK(second.panel("CommandLineDock").height() > 60);
}

TEST_CASE("A closed toolbar does not come back with another drawing", "[ui][arrangement]") {
    Session s;
    s.bar("StylesToolbar").hide();
    s.run("KALKULATOR");
    const int console = s.panel("CommandLineDock").height();
    s.run("NOWY");
    CHECK(s.bar("StylesToolbar").isHidden());
    s.startPageAndBack();
    CHECK(s.bar("StylesToolbar").isHidden());
    CHECK_FALSE(s.bar("LayersToolbar").isHidden());
    CHECK_FALSE(s.panel("CalculatorPanel").isHidden());
    CHECK(s.panel("CommandLineDock").height() == console);

    s.run("_CLEANSCREENON");
    CHECK(s.bar("LayersToolbar").isHidden());
    CHECK_FALSE(s.panel("CommandLineDock").isHidden());
    s.startPageAndBack();
    CHECK(s.bar("LayersToolbar").isHidden());
    CHECK_FALSE(s.panel("CommandLineDock").isHidden());
}

TEST_CASE("A broken arrangement gives the default one", "[ui][arrangement]") {
    const CleanSettings clean;
    QSettings{}.setValue(QStringLiteral("window/arrangement"), QByteArray{"rubbish"});
    Session s;
    CHECK_FALSE(s.bar("LayersToolbar").isHidden());
    CHECK_FALSE(s.panel("CommandLineDock").isHidden());
}

TEST_CASE("On a small screen the first window takes all of it", "[ui][arrangement]") {
    const CleanSettings clean;
    pongocad::ui::MainWindow window;
    const auto room = window.screen()->availableSize();
    REQUIRE(room.width() < window.width()); // 800 x 800 offscreen
    window.restoreArrangement();
    CHECK(window.isMaximized());

    window.setWindowState(Qt::WindowNoState);
    window.show();
    window.close();
    pongocad::ui::MainWindow next; // as the user left it
    next.restoreArrangement();
    CHECK_FALSE(next.isMaximized());
}
