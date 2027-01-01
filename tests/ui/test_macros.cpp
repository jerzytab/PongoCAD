// Macros: made in their window, run by name and by shortcut, deleted.

#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/MacroDialog.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDeadlineTimer>
#include <QDir>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QStandardPaths>
#include <QTimer>

using pongocad::tools::ToolKind;
using pongocad::ui::CanvasWidget;
using pongocad::ui::MacroDialog;
using pongocad::ui::MainWindow;

namespace {

struct Desk {
    MainWindow window;
    CanvasWidget* canvas{window.findChild<CanvasWidget*>()};
    pongocad::ui::CommandLineDock* dock{window.findChild<pongocad::ui::CommandLineDock*>()};

    Desk() {
        clean();
        canvas->resize(600, 400);
        run("_NEW");
    }
    ~Desk() { clean(); }
    static void clean() {
        QDir{QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/scripts")}.removeRecursively();
        QSettings{}.remove(QStringLiteral("shortcuts"));
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    }
    template <class Done>
    bool wait(Done done) {
        const QDeadlineTimer limit{10000};
        while (!done() && !limit.hasExpired()) {
            QApplication::processEvents(QEventLoop::WaitForMoreEvents, 20);
        }
        return done();
    }
    void settle() {
        const QDeadlineTimer limit{200};
        while (!limit.hasExpired()) {
            QApplication::processEvents(QEventLoop::WaitForMoreEvents, 20);
        }
    }
    /// Does it in the window of macros, which is open only for that time.
    template <class Work>
    void inMacros(Work work) {
        bool done = false;
        QTimer::singleShot(0, &window, [&] {
            auto* dialog = window.findChild<MacroDialog*>();
            REQUIRE(dialog != nullptr);
            dialog->setQuestions([] { return MacroDialog::Unsaved::Discard; }, [](const QString&) { return true; });
            work(*dialog);
            done = true;
            if (dialog->isVisible()) {
                dialog->reject();
            }
        });
        run("_MACRO");
        CHECK(done);
    }
    [[nodiscard]] int objects() {
        canvas->selectAll();
        const auto count = static_cast<int>(canvas->selectedEntityIds().size());
        canvas->clearSelection();
        return count;
    }
};

void click(MacroDialog& dialog, const char* button) { dialog.findChild<QPushButton*>(QLatin1String{button})->click(); }
void type(MacroDialog& dialog, const char* name, const char* lines) {
    dialog.findChild<QLineEdit*>(QStringLiteral("macroName"))->setText(QString::fromUtf8(name));
    dialog.findChild<QPlainTextEdit*>(QStringLiteral("macroLines"))->setPlainText(QString::fromUtf8(lines));
}
void press(MacroDialog& dialog, const char* keys) {
    dialog.findChild<QKeySequenceEdit*>(QStringLiteral("macroKeys"))->setKeySequence(QKeySequence{QLatin1String{keys}});
}
QString note(MacroDialog& dialog) { return dialog.findChild<QLabel*>(QStringLiteral("macroNote"))->text(); }
int count(MacroDialog& dialog) { return dialog.findChild<QListWidget*>(QStringLiteral("macroList"))->count(); }

QShortcut* shortcutOf(const MainWindow& window, const char* keys) {
    for (auto* one : window.findChildren<QShortcut*>(Qt::FindDirectChildrenOnly)) {
        if (one->key() == QKeySequence{QLatin1String{keys}}) {
            return one;
        }
    }
    return nullptr;
}

} // namespace

TEST_CASE("A macro is made, run by its name and by its shortcut, and undone in one step", "[ui][macro]") {
    Desk desk;
    desk.inMacros([](MacroDialog& dialog) {
        CHECK(count(dialog) == 0);
        type(dialog, "dwa", "PROSTOKĄT 0,0 10,5\nOKRĄG ? 2");
        press(dialog, "Ctrl+Shift+F7");
        click(dialog, "macroSave");
        CHECK(count(dialog) == 1);
        CHECK(note(dialog).contains(QStringLiteral("DWA")));
    });
    CHECK(desk.objects() == 0);
    desk.run("DWA");
    REQUIRE(desk.wait([&] { return desk.canvas->activeDrawTool() == ToolKind::Circle; }));
    desk.canvas->givePoint({50.0, 50.0});
    REQUIRE(desk.wait([&] { return desk.canvas->activeDrawTool() == ToolKind::None; }));
    desk.settle();
    CHECK(desk.objects() == 2);
    desk.run("_U");
    CHECK(desk.objects() == 0);

    auto* shortcut = shortcutOf(desk.window, "Ctrl+Shift+F7");
    REQUIRE(shortcut != nullptr);
    emit shortcut->activated();
    CHECK(desk.wait([&] { return desk.canvas->activeDrawTool() == ToolKind::Circle; }));
    desk.canvas->cancelActiveTool();
    desk.settle();
}

TEST_CASE("The user finishes what the macro leaves, and it goes on", "[ui][macro]") {
    Desk desk;
    desk.inMacros([](MacroDialog& dialog) {
        type(dialog, "DWIE", "LINIA\nOKRĄG 0,0 3");
        click(dialog, "macroRun");
    });
    REQUIRE(desk.wait([&] { return desk.canvas->activeDrawTool() == ToolKind::Line; }));
    for (const double x : {0.0, 10.0, 20.0}) {
        desk.canvas->givePoint({x, 20.0});
        desk.settle();
        REQUIRE(desk.canvas->activeDrawTool() == ToolKind::Line);
    }
    desk.canvas->finishActiveTool();
    desk.settle();
    CHECK(desk.canvas->activeDrawTool() == ToolKind::None);
    CHECK(desk.objects() == 3);
}

TEST_CASE("Objects selected before the macro are taken by P", "[ui][macro]") {
    Desk desk;
    desk.run("(progn (command \"_.CIRCLE\" '(0 0) 5) (princ))");
    desk.settle();
    desk.inMacros([](MacroDialog& dialog) {
        type(dialog, "OBOK", "KOPIUJ P \"\" 0,0 30,0 \"\"");
        click(dialog, "macroSave");
    });
    desk.canvas->selectAll();
    desk.run("OBOK");
    desk.settle();
    CHECK(desk.objects() == 2);
}

TEST_CASE("Mistakes in a macro are told, and names and keys are kept in order", "[ui][macro]") {
    Desk desk;
    desk.inMacros([](MacroDialog& dialog) {
        type(dialog, "LINIA", "OKRĄG");
        click(dialog, "macroSave");
        CHECK(count(dialog) == 0); // the name of a command of the program
        type(dialog, "MOJE", "NIEMA 1");
        click(dialog, "macroSave");
        CHECK(note(dialog).startsWith(QStringLiteral("Wiersz 1")));
        CHECK(count(dialog) == 0);
        type(dialog, "MOJE", "LINIA");
        press(dialog, "Ctrl+S");
        CHECK(note(dialog).contains(QStringLiteral("Ctrl+S"))); // belongs to saving
        press(dialog, "A");
        CHECK_FALSE(dialog.findChild<QPushButton*>(QStringLiteral("macroSave"))->isEnabled());
        press(dialog, "Ctrl+Shift+F7");
        click(dialog, "macroSave");
        CHECK(count(dialog) == 1);
        click(dialog, "macroNew");
        type(dialog, "MOJE", "OKRĄG");
        click(dialog, "macroSave");
        CHECK(count(dialog) == 1);
        // A new name takes the keys along.
        dialog.findChild<QListWidget*>(QStringLiteral("macroList"))->setCurrentRow(0);
        type(dialog, "INNE", "LINIA");
        click(dialog, "macroSave");
        CHECK(count(dialog) == 1);
        CHECK(dialog.findChild<QKeySequenceEdit*>(QStringLiteral("macroKeys"))->keySequence() == QKeySequence{QStringLiteral("Ctrl+Shift+F7")});
    });
    desk.run("MOJE");
    desk.settle();
    CHECK(desk.canvas->activeDrawTool() == ToolKind::None);
    desk.run("INNE");
    CHECK(desk.wait([&] { return desk.canvas->activeDrawTool() == ToolKind::Line; }));
    desk.canvas->cancelActiveTool();
    desk.settle();

    desk.inMacros([](MacroDialog& dialog) {
        click(dialog, "macroRemove");
        CHECK(count(dialog) == 0);
    });
    desk.run("INNE");
    desk.settle();
    CHECK(desk.canvas->activeDrawTool() == ToolKind::None);
    CHECK(shortcutOf(desk.window, "Ctrl+Shift+F7") == nullptr);
}

TEST_CASE("A macro sets the layer without its window", "[ui][macro]") {
    Desk desk;
    desk.inMacros([](MacroDialog& dialog) {
        type(dialog, "OSIOWO", "WARSTWA S Osie \"\"\nPROSTOKĄT 0,0 420,297");
        click(dialog, "macroRun");
    });
    desk.settle();
    CHECK(desk.objects() == 1);
    desk.run("(strcat \"teraz:\" (cdr (assoc 8 (entget (entlast)))))");
    CHECK(desk.wait([&] { return desk.dock->history().contains(QStringLiteral("teraz:Osie")); }));
}
