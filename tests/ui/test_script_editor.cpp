// The script editor: colours, brackets, files, running and the line of an error.

#include "../../src/ui/src/CodeEdit.hpp"
#include "../../src/ui/src/TerminalView.hpp"

#include <pongocad/automation/PythonFinder.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommitPanel.hpp>
#include <pongocad/ui/HistoryPanel.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ScriptEditorPage.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCloseEvent>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QKeyEvent>
#include <QLabel>
#include <QSettings>
#include <QRegularExpression>
#include <QMessageBox>
#include <QStandardPaths>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>

#include <cstdlib>
#include <vector>

using pongocad::ui::CanvasWidget;
using pongocad::ui::CodeEdit;
using pongocad::ui::CodeLanguage;
using pongocad::ui::CodePart;
using pongocad::ui::MainWindow;
using pongocad::ui::ScriptEditorPage;

namespace {

/// The parts of a text as letters: Word, Number, Text, Comment, Bracket.
QString parts(const QString& text, CodeLanguage language, int* state = nullptr) {
    QStringList out;
    int now = 0;
    for (const auto& line : text.split(QLatin1Char{'\n'})) {
        QString found;
        now = pongocad::ui::readCodeLine(line, now, language, [&](qsizetype, qsizetype, CodePart part) {
            found += QLatin1Char{"-WNTCB"[static_cast<std::size_t>(part)]};
        });
        out << found;
    }
    if (state != nullptr) {
        *state = now;
    }
    return out.join(QLatin1Char{'|'});
}

void write(const QString& path, const QByteArray& bytes) {
    QFile file{path};
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(bytes);
}
QByteArray read(const QString& path) {
    QFile file{path};
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{"?"};
}

struct Desk {
    QTemporaryDir folder;
    int consents{0};
    MainWindow::ScriptConsent consent{MainWindow::ScriptConsent::Once};
    QString saveAs;
    ScriptEditorPage::Unsaved unsaved{ScriptEditorPage::Unsaved::Cancel};
    bool overwrite{false};
    QStringList told;
    MainWindow window;
    CanvasWidget* canvas{window.findChild<CanvasWidget*>()};
    ScriptEditorPage* panel{window.findChild<ScriptEditorPage*>()};

    Desk() {
        QSettings{}.remove(QStringLiteral("scriptEditor"));
        window.setScriptConsent([this](const auto&, const QString&) { ++consents; return consent; });
        panel->setQuestions({
            .open = [] { return QStringList{}; },
            .save = [this](const QString&) { return saveAs; },
            .unsaved = [this](const QString&) { return unsaved; },
            .overwrite = [this](const QString&) { return overwrite; },
            .tell = [this](const QString& text) { told << text; },
        });
        canvas->resize(600, 400);
        command("_NEW");
    }
    ~Desk() {
        panel->dropCopies(); // the window is not closed, as after a failure
        QSettings{}.remove(QStringLiteral("scriptEditor"));
    }
    void command(const char* text) { QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(text))); }
    [[nodiscard]] QTabBar* tabs() const { return window.findChild<QTabBar*>(QStringLiteral("drawingTabs")); }
    /// Scripts come after the start page and the one drawing.
    [[nodiscard]] QString tab(int script) const { return tabs()->tabText(2 + script); }
    [[nodiscard]] bool isShown() const { return tabs()->currentIndex() >= 2; }
    [[nodiscard]] QString state() const { return window.findChild<QLabel*>(QStringLiteral("scriptState"))->text(); }
    [[nodiscard]] CodeEdit* edit() const {
        const auto all = panel->findChildren<CodeEdit*>();
        for (auto* one : all) {
            if (one->isVisibleTo(panel)) {
                return one;
            }
        }
        return all.isEmpty() ? nullptr : all.constLast();
    }
    void press(const char* button) const { window.findChild<QToolButton*>(QLatin1String{button})->click(); }
    template <class Done>
    bool wait(Done done) {
        const QDeadlineTimer limit{20000};
        while (!done() && !limit.hasExpired()) {
            QApplication::processEvents(QEventLoop::WaitForMoreEvents, 20);
        }
        return done();
    }
    [[nodiscard]] std::size_t objects() {
        canvas->selectAll();
        const auto count = canvas->selectedEntityIds().size();
        canvas->clearSelection();
        return count;
    }
};

void key(CodeEdit& edit, int code, Qt::KeyboardModifiers modifiers = Qt::NoModifier, const QString& text = {}) {
    QKeyEvent event{QEvent::KeyPress, code, modifiers, text};
    QApplication::sendEvent(&edit, &event);
}

} // namespace

TEST_CASE("The parts of a program are told apart", "[ui][scripteditor]") {
    using enum CodeLanguage;
    CHECK(parts(QStringLiteral("(setq a 1.5 b \"x;y\") ; why"), Lisp) == QStringLiteral("BWWNWTBC"));
    CHECK(parts(QStringLiteral("(a \"one\ntwo\\\" three\" 2)"), Lisp) == QStringLiteral("BWT|TNB"));
    CHECK(parts(QStringLiteral("a ;| long (\n still ( |; (b)"), Lisp) == QStringLiteral("WC|CBWB"));
    CHECK(parts(QStringLiteral("(- -5 1e3)"), Lisp) == QStringLiteral("BWNNB"));
    CHECK(parts(QStringLiteral("def f(x=1.5): # [why"), Python) == QStringLiteral("WWBWNBC"));
    CHECK(parts(QStringLiteral("a = 'it\\'s' + \"b\""), Python) == QStringLiteral("WTT"));
    CHECK(parts(QStringLiteral("\"\"\"one\n'two\nthree\"\"\" [1]"), Python) == QStringLiteral("T|T|TBNB"));
    int state = 0;
    CHECK(parts(QStringLiteral("x = 'never ended"), Python, &state) == QStringLiteral("WT"));
    CHECK(state == 0); // such a text ends with its line
    (void)parts(QStringLiteral("'''never ended"), Python, &state);
    CHECK(state != 0);
}

TEST_CASE("Brackets, indents and comments help in writing", "[ui][scripteditor]") {
    CodeEdit edit{CodeLanguage::Lisp};
    edit.setPlainText(QStringLiteral("(a \")\" (b) c)"));
    CHECK(pongocad::ui::matchingBracket(*edit.document(), 0, CodeLanguage::Lisp) == 12);
    CHECK(pongocad::ui::matchingBracket(*edit.document(), 9, CodeLanguage::Lisp) == 7);
    CHECK(pongocad::ui::matchingBracket(*edit.document(), 4, CodeLanguage::Lisp) == -1); // in a text

    edit.setPlainText(QStringLiteral("(defun c:A ()"));
    edit.moveCursor(QTextCursor::End);
    key(edit, Qt::Key_Return);
    CHECK(edit.toPlainText() == QStringLiteral("(defun c:A ()\n  "));
    edit.selectAll();
    edit.toggleComment();
    CHECK(edit.toPlainText() == QStringLiteral("; (defun c:A ()\n  "));
    edit.selectAll();
    edit.toggleComment();
    CHECK(edit.toPlainText() == QStringLiteral("(defun c:A ()\n  "));
    edit.undo();
    CHECK(edit.toPlainText() == QStringLiteral("; (defun c:A ()\n  ")); // one step for all lines

    edit.setLanguage(CodeLanguage::Python);
    edit.setPlainText(QStringLiteral("    if a:"));
    edit.moveCursor(QTextCursor::End);
    key(edit, Qt::Key_Return);
    CHECK(edit.toPlainText() == QStringLiteral("    if a:\n        "));
    edit.setPlainText(QStringLiteral("a\n\nb"));
    edit.selectAll();
    key(edit, Qt::Key_Tab);
    CHECK(edit.toPlainText() == QStringLiteral("    a\n\n    b"));
    edit.selectAll();
    key(edit, Qt::Key_Backtab, Qt::ShiftModifier);
    CHECK(edit.toPlainText() == QStringLiteral("a\n\nb"));

    edit.markError(3);
    CHECK(edit.errorLine() == 3);
    CHECK(edit.textCursor().blockNumber() == 2);
    edit.insertPlainText(QStringLiteral("x"));
    CHECK(edit.errorLine() == 0); // it is being mended
}

TEST_CASE("A new script runs at once from the editor", "[ui][scripteditor]") {
    Desk desk;
    desk.command("_SCRIPTEDITOR");
    CHECK(desk.isShown());
    REQUIRE(desk.panel->count() == 1); // an example to begin with
    CHECK(desk.panel->mayClose());      // untouched, it is no loss
    desk.edit()->setPlainText(QStringLiteral("(defun c:KOLO ()\n  (entmake '((0 . \"CIRCLE\") (10 0 0) (40 . 5)))\n  (princ)\n)"));
    desk.press("scriptStart");
    CHECK(desk.wait([&] { return desk.state() == QStringLiteral("Skrypt zakończył działanie."); }));
    CHECK_FALSE(desk.isShown()); // the result is in the drawing
    CHECK(desk.objects() == 1);
    CHECK(desk.consents == 0);
    desk.command("_U");
    CHECK(desk.objects() == 0);

    desk.edit()->setPlainText(QStringLiteral("(setq a 1)\n\n(car a)"));
    desk.press("scriptStart");
    CHECK(desk.wait([&] { return desk.edit()->errorLine() == 3; }));
    CHECK(desk.isShown()); // back, to mend it
    desk.edit()->setPlainText(QStringLiteral("(setq a 1)\n(foo"));
    desk.press("scriptStart");
    CHECK(desk.wait([&] { return desk.edit()->errorLine() > 0; }));

    desk.command("_SCRIPTEDITOR");
    CHECK_FALSE(desk.isShown());
    CHECK(desk.panel->count() == 1);
}

TEST_CASE("Scripts have tabs between the drawings and the settings", "[ui][scripteditor]") {
    Desk desk;
    desk.command("_OPTIONS");
    desk.command("_SCRIPTEDITOR");
    desk.panel->newFile(true);
    REQUIRE(desk.tabs()->count() == 5);
    CHECK(desk.tab(1).endsWith(QStringLiteral(".py")));
    CHECK(desk.tabs()->currentIndex() == 3);
    CHECK(desk.window.windowTitle().contains(desk.tab(1)));
    desk.edit()->insertPlainText(QStringLiteral("x"));
    desk.command("_UNDO"); // in the script, and not in the drawing
    CHECK(desk.edit()->toPlainText().startsWith(QStringLiteral("import")));
    desk.tabs()->setCurrentIndex(2);
    CHECK(desk.edit()->language() == CodeLanguage::Lisp);
    desk.tabs()->setCurrentIndex(4);
    CHECK_FALSE(desk.panel->isVisibleTo(&desk.window));

    desk.tabs()->setCurrentIndex(3);
    desk.command("_NEW"); // the scripts move by one
    CHECK(desk.tabs()->count() == 6);
    CHECK(desk.tabs()->currentIndex() == 2);
    desk.tabs()->setCurrentIndex(4);
    CHECK(desk.edit()->language() == CodeLanguage::Python);
    qobject_cast<QToolButton*>(desk.tabs()->tabButton(1, QTabBar::RightSide))->click(); // a drawing; the script stays in view
    CHECK(desk.tabs()->currentIndex() == 3);
    desk.command("_CLOSE"); // what is shown: the script
    CHECK(desk.panel->count() == 1);
    CHECK(desk.tabs()->currentIndex() == 2);
    desk.command("_CLOSE");
    CHECK(desk.panel->count() == 0);
    CHECK(desk.tabs()->currentIndex() == 1); // the drawing
}

TEST_CASE("Tabs of scripts stand in any order", "[ui][scripteditor]") {
    Desk desk;
    const auto names = [&] {
        QStringList out;
        for (int i = 1; i < desk.tabs()->count(); ++i) {
            // Scripts of the user in the folder for them change the numbers of new ones.
            out << desk.tabs()->tabText(i).replace(QRegularExpression{QStringLiteral("skrypt[0-9]+")}, QStringLiteral("skrypt"));
        }
        return out.join(QLatin1Char{' '});
    };
    desk.command("_NEW");
    desk.command("_SCRIPTEDITOR");
    desk.panel->newFile(true);
    desk.command("_OPTIONS");
    REQUIRE(names() == QStringLiteral("Rysunek1 Rysunek2 skrypt.lsp skrypt.py Ustawienia"));
    desk.tabs()->moveTab(4, 1); // Python before everything
    desk.tabs()->moveTab(5, 2);
    desk.tabs()->moveTab(4, 3);
    CHECK(names() == QStringLiteral("skrypt.py Ustawienia Rysunek2 Rysunek1 skrypt.lsp"));
    CHECK(desk.tabs()->currentIndex() == 2); // the settings are still shown
    desk.tabs()->setCurrentIndex(1);
    CHECK(desk.edit()->language() == CodeLanguage::Python);
    desk.tabs()->setCurrentIndex(5);
    CHECK(desk.edit()->language() == CodeLanguage::Lisp);
    desk.tabs()->setCurrentIndex(3);
    CHECK(desk.window.windowTitle().contains(QStringLiteral("Rysunek2")));
    desk.command("_NEW"); // beside the last drawing
    CHECK(names() == QStringLiteral("skrypt.py Ustawienia Rysunek2 Rysunek1 Rysunek3 skrypt.lsp"));
    qobject_cast<QToolButton*>(desk.tabs()->tabButton(1, QTabBar::RightSide))->click();
    qobject_cast<QToolButton*>(desk.tabs()->tabButton(3, QTabBar::RightSide))->click();
    CHECK(names() == QStringLiteral("Ustawienia Rysunek2 Rysunek3 skrypt.lsp"));
    desk.tabs()->setCurrentIndex(4);
    CHECK(desk.edit()->language() == CodeLanguage::Lisp);
}

TEST_CASE("A terminal opens under the script", "[ui][scripteditor][terminal]") {
    Desk desk;
    desk.window.resize(1200, 800);
    desk.window.show();
    desk.command("_SCRIPTEDITOR");
    auto* terminal = desk.panel->findChild<QWidget*>(QStringLiteral("terminalView"));
    CHECK_FALSE(terminal->isVisible());
    desk.press("scriptTerminal");
    CHECK(terminal->isVisible());
    CHECK(terminal->height() < desk.edit()->height());
    CHECK(desk.wait([&] { return static_cast<pongocad::ui::TerminalView*>(terminal)->screen().cursorColumn() > 0; })); // the shell waits for a command
    desk.press("terminalClose");
    CHECK_FALSE(terminal->isVisible());
}

TEST_CASE("Panels of scripts are opened from the left edge", "[ui][scripteditor][strip]") {
    Desk desk;
    desk.window.resize(1400, 900);
    desk.window.show();
    auto* strip = desk.window.findChild<QToolBar*>(QStringLiteral("ScriptStrip"));
    auto* commit = desk.window.findChild<pongocad::ui::CommitPanel*>();
    auto* history = desk.window.findChild<pongocad::ui::HistoryPanel*>();
    const auto* errors = desk.panel->findChild<QWidget*>(QStringLiteral("scriptErrors"));
    const auto isOn = [&](const char* name) { return desk.window.findChild<QToolButton*>(QLatin1String{name})->isChecked(); };
    const auto* tools = desk.window.findChild<QToolBar*>(QStringLiteral("ScriptTools"));
    CHECK_FALSE((strip->isVisible() || tools->isVisible()));
    desk.command("_COMMIT");
    REQUIRE(desk.window.dockWidgetArea(commit) == Qt::RightDockWidgetArea);

    desk.command("_SCRIPTEDITOR");
    QApplication::processEvents();
    CHECK(strip->isVisible());
    CHECK(tools->isVisible());
    CHECK(tools->mapTo(&desk.window, QPoint{0, tools->height()}).y() <= desk.tabs()->mapTo(&desk.window, QPoint{}).y()); // over the tabs
    CHECK(commit->isVisible());
    CHECK(desk.window.dockWidgetArea(commit) == Qt::LeftDockWidgetArea);
    CHECK(strip->geometry().right() <= commit->geometry().left());
    CHECK(isOn("scriptCommit"));
    desk.press("scriptCommit");
    CHECK_FALSE(commit->isVisible());
    CHECK_FALSE(isOn("scriptCommit"));
    desk.press("scriptCommit");
    CHECK(commit->isVisible());

    // One thing under the script, of the same height.
    desk.press("scriptErrorsShown");
    QApplication::processEvents();
    CHECK(errors->isVisible());
    const int height = errors->height();
    desk.press("scriptHistory");
    QApplication::processEvents();
    CHECK(history->isVisible());
    CHECK_FALSE(errors->isVisible());
    const auto* state = desk.window.findChild<QToolBar*>(QStringLiteral("ScriptState"));
    CHECK(state->isVisible());
    CHECK(state->geometry().top() > history->geometry().bottom());
    CHECK((isOn("scriptHistory") && !isOn("scriptErrorsShown")));
    CHECK(std::abs(history->height() - height) < 40);
    desk.press("scriptErrorsShown");
    QApplication::processEvents();
    CHECK_FALSE(history->isVisible());
    CHECK(errors->isVisible());
    CHECK(std::abs(errors->height() - height) < 40);

    // Beside a drawing everything is as it was.
    desk.command("_SCRIPTEDITOR");
    QApplication::processEvents();
    CHECK_FALSE((strip->isVisible() || tools->isVisible()));
    CHECK(commit->isVisible());
    CHECK(desk.window.dockWidgetArea(commit) == Qt::RightDockWidgetArea);
    desk.command("_SCRIPTEDITOR");
    CHECK(desk.window.dockWidgetArea(commit) == Qt::LeftDockWidgetArea);
    CHECK(errors->isVisible());
}

TEST_CASE("Errors are found while a script is written", "[ui][scripteditor][strip]") {
    Desk desk;
    desk.window.show();
    desk.command("_SCRIPTEDITOR");
    auto* list = desk.panel->findChild<QTreeWidget*>(QStringLiteral("scriptErrorList"));
    desk.press("scriptErrorsShown");
    desk.edit()->setPlainText(QStringLiteral("(princ 1)\n(princ 2))\n(princ 3)"));
    REQUIRE(desk.wait([&] { return list->topLevelItemCount() == 1; }));
    CHECK(desk.panel->hasErrors());
    CHECK(list->topLevelItem(0)->text(1).endsWith(QStringLiteral(".lsp:2")));
    CHECK(desk.edit()->errorLine() == 0); // the cursor stays where the user writes
    desk.panel->newFile(false);
    emit list->itemClicked(list->topLevelItem(0), 0);
    CHECK(desk.panel->current() == 0);
    CHECK(desk.edit()->textCursor().blockNumber() == 1);
    desk.edit()->setPlainText(QStringLiteral("(princ 1)"));
    CHECK(desk.wait([&] { return !desk.panel->hasErrors(); }));

    // What only running shows stays until the text changes.
    desk.edit()->setPlainText(QStringLiteral("(princ 1)\n(nothing-like-that)"));
    desk.press("errorsClose");
    desk.press("scriptStart");
    REQUIRE(desk.wait([&] { return desk.panel->hasErrors(); }));
    CHECK(list->topLevelItem(0)->text(1).endsWith(QStringLiteral(":2")));
    CHECK(list->isVisible()); // the list comes by itself
    CHECK_FALSE(desk.state().contains(QStringLiteral("NOTHING-LIKE-THAT")));
    const QDeadlineTimer checked{1200};
    (void)desk.wait([&] { return checked.hasExpired(); });
    CHECK(desk.panel->hasErrors());
    desk.panel->closeFile(1);
    desk.unsaved = ScriptEditorPage::Unsaved::Discard;
    desk.panel->closeFile(0);
    CHECK_FALSE(desk.panel->hasErrors());
}

TEST_CASE("The editor opens without a drawing", "[ui][scripteditor]") {
    Desk desk;
    desk.command("_CLOSE");
    desk.command("_SCRIPTEDITOR");
    REQUIRE(desk.tabs()->count() == 2);
    CHECK(desk.tabs()->currentIndex() == 1);
    desk.press("scriptStart");
    CHECK(desk.state() == QStringLiteral("Najpierw otwórz rysunek."));
    desk.command("_SCRIPTEDITOR");
    CHECK(desk.tabs()->currentIndex() == 0);
}

TEST_CASE("What is typed in the editor does not go to the drawing", "[ui][scripteditor]") {
    Desk desk;
    desk.window.show();
    desk.window.activateWindow();
    desk.command("_LINE");
    desk.canvas->cancelActiveTool(); // Enter in the drawing would start it again
    desk.command("_SCRIPTEDITOR");
    desk.edit()->setPlainText({});
    desk.edit()->setFocus();
    QApplication::processEvents();
    REQUIRE(QApplication::focusWidget() == desk.edit());
    key(*desk.edit(), Qt::Key_L, Qt::NoModifier, QStringLiteral("l"));
    key(*desk.edit(), Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
    key(*desk.edit(), Qt::Key_5, Qt::NoModifier, QStringLiteral("5"));
    key(*desk.edit(), Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
    CHECK(desk.edit()->toPlainText() == QStringLiteral("l\n5 "));
    CHECK(desk.canvas->activeDrawTool() == pongocad::tools::ToolKind::None);
}

TEST_CASE("An error in Python is shown at its line", "[ui][scripteditor]") {
    if (!pongocad::automation::findPython()) {
        SKIP("no Python");
    }
    Desk desk;
    desk.command("_SCRIPTEDITOR");
    desk.panel->newFile(true);
    desk.edit()->setPlainText(QStringLiteral("import pongocad as pc\n\npc.add_circle((0, 0), 5)\nnothing()\n"));
    desk.press("scriptStart");
    CHECK(desk.wait([&] { return desk.edit()->errorLine() == 4; }));
    CHECK(desk.objects() == 0);
    desk.edit()->setPlainText(QStringLiteral("import pongocad as pc\nif\n"));
    desk.press("scriptStart");
    CHECK(desk.wait([&] { return desk.edit()->errorLine() == 2; }));
    desk.edit()->setPlainText(QStringLiteral("import pongocad as pc\npc.add_circle((0, 0), 5)\n"));
    desk.press("scriptStart");
    CHECK(desk.wait([&] { return desk.objects() == 1; }));
}

TEST_CASE("A file from the disk is run only after consent", "[ui][scripteditor]") {
    Desk desk;
    const auto path = desk.folder.filePath(QStringLiteral("obcy.lsp"));
    write(path, "(entmake '((0 . \"CIRCLE\") (10 0 0) (40 . 5)))");
    desk.command("_SCRIPTEDITOR");
    desk.panel->openFile(path);
    desk.consent = MainWindow::ScriptConsent::Cancel;
    desk.press("scriptStart");
    QApplication::processEvents();
    CHECK(desk.consents == 1);
    CHECK(desk.objects() == 0);
    desk.consent = MainWindow::ScriptConsent::Once;
    for (const std::size_t expected : {1U, 2U}) {
        desk.press("scriptStart");
        CHECK(desk.wait([&] { return desk.objects() == expected; }));
        CHECK(desk.wait([&] { return desk.state() == QStringLiteral("Skrypt zakończył działanie."); }));
    }
    CHECK(desk.consents == 2); // asked once, not every time
}

TEST_CASE("Scripts are saved as they were written, and not lost", "[ui][scripteditor]") {
    Desk desk;
    const auto path = desk.folder.filePath(QStringLiteral("a.lsp"));
    write(path, "(a)\r\n(b)\r\n");
    desk.command("_SCRIPTEDITOR");
    desk.panel->openFile(path);
    desk.panel->openFile(path);
    REQUIRE(desk.panel->count() == 2); // the example and the file, once
    auto* edit = desk.edit();
    edit->moveCursor(QTextCursor::End);
    edit->insertPlainText(QStringLiteral("(ż)"));
    CHECK(desk.tab(1) == QStringLiteral("a.lsp •"));
    CHECK_FALSE(desk.panel->mayClose());
    CHECK(read(path) == "(a)\r\n(b)\r\n");
    key(*edit, Qt::Key_S, Qt::ControlModifier);
    QApplication::processEvents();
    CHECK(read(path) == "(a)\r\n(b)\r\n(\xC5\xBC)");
    CHECK(desk.tab(1) == QStringLiteral("a.lsp"));
    CHECK(desk.panel->mayClose());

    // Changed by another program in the meantime.
    write(path, "(other)");
    edit->insertPlainText(QStringLiteral(" "));
    desk.press("scriptSave");
    CHECK(read(path) == "(other)");
    desk.overwrite = true;
    desk.press("scriptSave");
    CHECK(read(path).startsWith("(a)"));

    // A new name; the extension is added.
    desk.saveAs = desk.folder.filePath(QStringLiteral("b"));
    key(*edit, Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
    QApplication::processEvents();
    CHECK(QFile::exists(desk.folder.filePath(QStringLiteral("b.lsp"))));
    CHECK(desk.tab(1) == QStringLiteral("b.lsp"));

    // Closing asks.
    edit->insertPlainText(QStringLiteral("x"));
    key(*edit, Qt::Key_W, Qt::ControlModifier);
    QApplication::processEvents();
    CHECK(desk.panel->count() == 2);
    desk.unsaved = ScriptEditorPage::Unsaved::Discard;
    key(*edit, Qt::Key_W, Qt::ControlModifier);
    QApplication::processEvents();
    CHECK(desk.panel->count() == 1);
    qobject_cast<QToolButton*>(desk.tabs()->tabButton(2, QTabBar::RightSide))->click();
    QApplication::processEvents();
    CHECK(desk.panel->count() == 0);
    desk.panel->openFile(desk.folder.filePath(QStringLiteral("missing.lsp")));
    CHECK(desk.told.size() == 1);
}

TEST_CASE("Files of the editor come back the next time", "[ui][scripteditor]") {
    QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("a.py"));
    write(path, "print(1)\n");
    Desk first;
    first.command("_SCRIPTEDITOR");
    first.panel->openFile(path);
    CHECK(first.panel->mayClose());
    MainWindow second;
    auto* panel = second.findChild<ScriptEditorPage*>();
    CHECK(panel->mayClose()); // never opened, it forgets nothing
    QMetaObject::invokeMethod(&second, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("_NEW")));
    QMetaObject::invokeMethod(&second, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("_SCRIPTEDITOR")));
    QApplication::processEvents();
    const auto* tabs = second.findChild<QTabBar*>(QStringLiteral("drawingTabs"));
    REQUIRE(tabs->count() == 3);
    CHECK(tabs->tabText(2) == QStringLiteral("a.py"));
}

TEST_CASE("Text that was not saved comes back after a failure", "[ui][scripteditor]") {
    const QDir copies{QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/autosave")};
    const auto all = [&] { return copies.entryList({QStringLiteral("*.script")}); };
    for (const auto& name : all()) {
        QFile::remove(copies.filePath(name));
    }
    const auto keep = [](const ScriptEditorPage* panel) { QMetaObject::invokeMethod(panel->findChild<QTimer*>(QStringLiteral("scriptCopies")), "timeout"); };
    const auto forsake = [&] { // what a failure leaves: copies of no open window
        int number = 0;
        for (const auto& name : all()) {
            REQUIRE(QFile::rename(copies.filePath(name), copies.filePath(QStringLiteral("forsaken%1.script").arg(++number))));
        }
        return number;
    };
    const auto restore = [](MainWindow& window) {
        QTimer::singleShot(0, [] { qobject_cast<QMessageBox*>(QApplication::activeModalWidget())->button(QMessageBox::Yes)->click(); });
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("_DRAWINGRECOVERY")));
    };
    Desk desk;
    const auto path = desk.folder.filePath(QStringLiteral("a.lsp"));
    write(path, "(a)\r\n");
    desk.command("_SCRIPTEDITOR"); // begins one that is in no file
    keep(desk.panel);
    CHECK(all().isEmpty()); // nothing of the user is in it yet
    desk.edit()->setPlainText(QStringLiteral("(nowy ż)"));
    desk.edit()->document()->setModified(true);
    desk.panel->openFile(path);
    desk.edit()->moveCursor(QTextCursor::End);
    desk.edit()->insertPlainText(QStringLiteral("(b)"));
    keep(desk.panel);
    CHECK(all().size() == 2);

    SECTION("into another window") {
        REQUIRE(forsake() == 2);
        Desk next;
        restore(next.window);
        REQUIRE(next.panel->count() == 2);
        const int file = next.panel->find(path);
        REQUIRE(file >= 0);
        CHECK(next.panel->text(file) == QStringLiteral("(a)\n(b)"));
        CHECK(next.panel->text(1 - file) == QStringLiteral("(nowy ż)"));
        CHECK(next.panel->path(1 - file).isEmpty());
        CHECK((next.panel->isModified(0) && next.panel->isModified(1)));
        CHECK(all().size() == 2); // now of this window
        CHECK_FALSE(QFile::exists(copies.filePath(QStringLiteral("forsaken1.script"))));
        CHECK(next.panel->save(file, false));
        CHECK(read(path) == "(a)\r\n(b)");
        CHECK(all().size() == 1);
    }
    SECTION("but asks when the file has changed since") {
        REQUIRE(forsake() == 2);
        write(path, "(other)");
        Desk next;
        next.panel->openFile(path);
        restore(next.window);
        const int file = next.panel->find(path);
        CHECK(next.panel->text(file) == QStringLiteral("(a)\n(b)"));
        CHECK_FALSE(next.panel->save(file, false));
        CHECK(read(path) == "(other)");
    }
    SECTION("and not when the user did not want to save") {
        desk.unsaved = ScriptEditorPage::Unsaved::Discard;
        QCloseEvent closed;
        QApplication::sendEvent(&desk.window, &closed);
        CHECK(closed.isAccepted());
        CHECK(all().isEmpty());
    }
}
