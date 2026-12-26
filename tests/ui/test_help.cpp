#include <pongocad/core/model/Document.hpp>
#include <pongocad/tools/CommandCatalog.hpp>
#include <pongocad/tools/CommandHelp.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/HelpView.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCoreApplication>
#include <QDialog>
#include <QDockWidget>
#include <QKeyEvent>
#include <QLineEdit>
#include <QShortcut>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>

using pongocad::ui::CanvasWidget;
using pongocad::ui::HelpView;
using pongocad::ui::MainWindow;
namespace tools = pongocad::tools;

namespace {

struct Session {
    MainWindow window;
    CanvasWidget* canvas{nullptr};
    QDockWidget* panel{window.findChild<QDockWidget*>(QStringLiteral("HelpPanel"))};
    HelpView* view{panel->findChild<HelpView*>()};
    QTextBrowser* pages{view->findChild<QTextBrowser*>()};

    Session() {
        window.resize(1200, 800);
        window.show();
        run("NOWY");
        canvas = window.findChild<CanvasWidget*>();
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, QString::fromUtf8(command)));
    }
    void pressF1() {
        for (auto* shortcut : window.findChildren<QShortcut*>()) {
            if (shortcut->key() == QKeySequence{Qt::Key_F1}) {
                emit shortcut->activated();
                return;
            }
        }
        FAIL("no F1");
    }
    [[nodiscard]] QString page() const { return pages->toPlainText(); }
};

} // namespace

TEST_CASE("Every command that works is described", "[ui][help]") {
    Session s;
    for (const auto& info : tools::standardCommands()) {
        INFO(info.name);
        const QString name = QString::fromLatin1(info.name.data(), static_cast<qsizetype>(info.name.size()));
        const bool works = s.window.isCommandAvailable(name);
        CHECK(works == (tools::findHelp(info.name) != nullptr));
        if (works) {
            s.view->showCommand(name);
            CHECK(s.view->command() == name);
            CHECK(s.page().contains(QString::fromUtf8(info.polishName.data(), static_cast<qsizetype>(info.polishName.size()))));
            CHECK_FALSE(s.page().contains(QLatin1Char{'{'}));
        }
    }
}

TEST_CASE("F1 describes the running command, which goes on", "[ui][help]") {
    Session s;
    s.run("LINIA");
    REQUIRE(s.canvas->submitToolInput(QStringLiteral("0,0")));
    s.pressF1();
    CHECK_FALSE(s.panel->isHidden());
    CHECK(s.view->command() == QLatin1String{"LINE"});
    CHECK(s.canvas->activeDrawTool() == tools::ToolKind::Line);
    CHECK(s.canvas->submitToolInput(QStringLiteral("100,0")));
    s.canvas->cancelActiveTool();

    s.run("OKRĄG"); // open already, but about another command
    s.pressF1();
    CHECK(s.view->command() == QLatin1String{"CIRCLE"});
    s.pressF1();
    CHECK(s.panel->isHidden());
}

TEST_CASE("F1 without a command opens the contents and closes them", "[ui][help]") {
    Session s;
    s.run("LINIA");
    s.canvas->cancelActiveTool();
    s.pressF1();
    CHECK_FALSE(s.panel->isHidden());
    CHECK(s.view->command().isEmpty());
    CHECK(s.page().contains(QStringLiteral("Rysowanie")));
    s.pressF1();
    CHECK(s.panel->isHidden());
    s.run(""); // Enter repeats the last command, not the help
    CHECK(s.panel->isHidden());
    CHECK(s.canvas->activeDrawTool() == tools::ToolKind::Line);
}

TEST_CASE("A command started with the help open gets the keys", "[ui][help]") {
    Session s;
    s.window.activateWindow();
    QCoreApplication::processEvents();
    s.pressF1();
    auto* search = s.view->findChild<QLineEdit*>(QStringLiteral("helpSearch"));
    REQUIRE(QApplication::focusWidget() == search);
    s.run("LINIA");
    CHECK(QApplication::focusWidget() != search);
}

TEST_CASE("The help finds commands by names, words and without Polish marks", "[ui][help]") {
    Session s;
    auto* search = s.view->findChild<QLineEdit*>(QStringLiteral("helpSearch"));
    search->setText(QStringLiteral("obroc"));
    CHECK(s.page().contains(QStringLiteral("OBRÓĆ")));
    search->setText(QStringLiteral("rotate"));
    CHECK(s.page().contains(QStringLiteral("OBRÓĆ")));
    search->setText(QStringLiteral("lustrzane odbicie"));
    CHECK(s.page().contains(QStringLiteral("LUSTRO")));
    CHECK_FALSE(s.page().contains(QStringLiteral("LINIA")));
    search->setText(QStringLiteral("xyzxyz"));
    CHECK(s.page().contains(QStringLiteral("Nic nie znaleziono")));

    // Back from a page to what was found.
    search->setText(QStringLiteral("lustrzane"));
    s.view->showCommand(QStringLiteral("MIRROR"));
    s.view->findChild<QToolButton*>(QStringLiteral("helpBack"))->click();
    CHECK(s.page().contains(QStringLiteral("LUSTRO")));

    auto* menuSearch = s.window.findChild<QLineEdit*>(QStringLiteral("menuHelpSearch"));
    menuSearch->setText(QStringLiteral("skarpa"));
    emit menuSearch->returnPressed();
    CHECK_FALSE(s.panel->isHidden());
    CHECK(s.page().contains(QStringLiteral("SKARPA")));
}

TEST_CASE("F1 in the window of a command describes this command", "[ui][help]") {
    Session s;
    bool described = false;
    bool closed = false;
    QTimer::singleShot(0, &s.window, [&] {
        auto* dialog = QApplication::activeModalWidget();
        if (dialog == nullptr) {
            return;
        }
        const auto press = [&] {
            QKeyEvent event{QEvent::KeyPress, Qt::Key_F1, Qt::NoModifier};
            QCoreApplication::sendEvent(dialog, &event);
        };
        press();
        if (const auto* help = dialog->findChild<QDialog*>(QStringLiteral("HelpWindow"))) {
            described = help->findChild<HelpView*>()->command() == QLatin1String{"HATCH"};
        }
        press();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        const auto* left = dialog->findChild<QDialog*>(QStringLiteral("HelpWindow"));
        closed = left == nullptr || !left->isVisible();
        dialog->close();
    });
    s.run("KRESKOWANIE");
    CHECK(described);
    CHECK(closed);
}
