// Stage 5: nothing visible in the main window pretends to work.

#include <microcad/tools/CommandCatalog.hpp>
#include <microcad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAbstractButton>
#include <QAction>
#include <QComboBox>
#include <QLineEdit>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QSettings>
#include <QString>

namespace {

using microcad::ui::MainWindow;

QString commandOf(const QObject* object) {
    return object->property("mcadCommand").toString();
}

/// A fresh window with no recent files left over from other runs.
struct Window {
    Window() {
        QSettings{}.remove(QStringLiteral("files/recent"));
        // Without a drawing most commands are greyed out.
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, QStringLiteral("NOWY")));
    }
    MainWindow window;
};

} // namespace

TEST_CASE("Command availability follows the catalog and the handlers", "[ui][honest]") {
    Window w;
    CHECK(w.window.isCommandAvailable(QStringLiteral("LINIA")));
    CHECK(w.window.isCommandAvailable(QStringLiteral("l")));
    CHECK(w.window.isCommandAvailable(QStringLiteral("LINE")));
    CHECK(w.window.isCommandAvailable(QStringLiteral("ODSUŃ")));      // toolbar alias of OFFSET
    CHECK(w.window.isCommandAvailable(QStringLiteral("ZOOMZAKRES")));
    CHECK(w.window.isCommandAvailable(QStringLiteral("WARSTWA")));
    CHECK(w.window.isCommandAvailable(QStringLiteral("QSAVE")));

    CHECK(w.window.isCommandAvailable(QStringLiteral("SPLAJN")));
    CHECK(w.window.isCommandAvailable(QStringLiteral("OSNAP")));
    for (const auto& command : microcad::tools::standardCommands()) {
        INFO(command.name);
        CHECK(w.window.isCommandAvailable(QString::fromStdString(std::string{command.name})));
    }
    CHECK_FALSE(w.window.isCommandAvailable(QStringLiteral("RENDERUJ"))); // not in the catalog
    CHECK_FALSE(w.window.isCommandAvailable(QString{}));
}

TEST_CASE("Every command control without a working command is greyed out", "[ui][honest]") {
    Window w;
    int checkedActions = 0;
    int greyedOut = 0;
    for (const auto* action : w.window.findChildren<QAction*>()) {
        const QString command = commandOf(action);
        if (command.isEmpty()) {
            continue;
        }
        INFO(command.toStdString());
        ++checkedActions;
        // A working command may still be greyed out for now (nothing to redo),
        // but only missing ones say "coming soon".
        const bool available = w.window.isCommandAvailable(command);
        CHECK(action->toolTip().contains(QStringLiteral("Wkrótce")) == !available);
        if (!available) {
            ++greyedOut;
            CHECK_FALSE(action->isEnabled());
        }
    }
    for (const auto* button : w.window.findChildren<QAbstractButton*>()) {
        const QString command = commandOf(button);
        if (!command.isEmpty()) {
            INFO(command.toStdString());
            CHECK(button->isEnabled() == w.window.isCommandAvailable(command));
        }
    }
    // Menus and toolbars are actually tagged, and most of AutoCAD's list is still to come.
    CHECK(checkedActions > 200);
    CHECK(greyedOut > 0);
    CHECK(greyedOut < checkedActions);
}

TEST_CASE("Quick tools and the search are above the menus", "[ui][honest]") {
    Window w;
    w.window.resize(1300, 700);
    w.window.show();
    const auto* bar = w.window.findChild<QWidget*>(QStringLiteral("titleBar"));
    const auto* menus = w.window.findChild<QMenuBar*>();
    const auto* search = w.window.findChild<QLineEdit*>(QStringLiteral("menuHelpSearch"));
    REQUIRE(bar != nullptr);
    REQUIRE(menus != nullptr);
    REQUIRE(search != nullptr);
    CHECK(menus->actions().size() == 12);
    CHECK(bar->mapTo(&w.window, QPoint{}).y() == 0);
    CHECK(menus->mapTo(&w.window, QPoint{}).y() >= bar->height());
    CHECK(bar->isAncestorOf(search));
    CHECK(search->mapTo(&w.window, QPoint{}).x() > w.window.width() / 2);
    int saves = 0;
    for (const auto* button : bar->findChildren<QAbstractButton*>()) {
        saves += commandOf(button) == QStringLiteral("QSAVE") ? 1 : 0;
    }
    CHECK(saves == 1);
}

TEST_CASE("Style lists are greyed out until they exist", "[ui][honest]") {
    Window w;
    int disabledCombos = 0;
    for (const auto* combo : w.window.findChildren<QComboBox*>()) {
        if (!combo->isEnabled()) {
            ++disabledCombos;
            CHECK(combo->toolTip().contains(QStringLiteral("Wkrótce")));
        }
    }
    CHECK(disabledCombos >= 3);
}

TEST_CASE("Typed commands that do not exist yet say so", "[ui][honest]") {
    Window w;
    auto* history = w.window.findChild<QPlainTextEdit*>();
    REQUIRE(history != nullptr);

    QMetaObject::invokeMethod(&w.window, "onCommandSubmitted", Q_ARG(QString, QStringLiteral("XYZZY")));
    CHECK(history->toPlainText().contains(QStringLiteral("Nieznane polecenie „XYZZY”")));
    CHECK_FALSE(history->toPlainText().contains(QStringLiteral("zostało wywołane")));
}
