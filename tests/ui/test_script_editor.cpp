// The script editor: colours, brackets, files, running and the line of an error.

#include "../../src/ui/src/CodeEdit.hpp"

#include <pongocad/automation/PythonFinder.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ScriptEditorPanel.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDeadlineTimer>
#include <QFile>
#include <QKeyEvent>
#include <QLabel>
#include <QSettings>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QToolButton>

#include <vector>

using pongocad::ui::CanvasWidget;
using pongocad::ui::CodeEdit;
using pongocad::ui::CodeLanguage;
using pongocad::ui::CodePart;
using pongocad::ui::MainWindow;
using pongocad::ui::ScriptEditorPanel;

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
    ScriptEditorPanel::Unsaved unsaved{ScriptEditorPanel::Unsaved::Cancel};
    bool overwrite{false};
    QStringList told;
    MainWindow window;
    CanvasWidget* canvas{window.findChild<CanvasWidget*>()};
    ScriptEditorPanel* panel{window.findChild<ScriptEditorPanel*>()};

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
    ~Desk() { QSettings{}.remove(QStringLiteral("scriptEditor")); }
    void command(const char* text) { QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(text))); }
    [[nodiscard]] QTabBar* tabs() const { return panel->findChild<QTabBar*>(QStringLiteral("scriptTabs")); }
    [[nodiscard]] QString state() const { return panel->findChild<QLabel*>(QStringLiteral("scriptState"))->text(); }
    [[nodiscard]] CodeEdit* edit() const {
        const auto all = panel->findChildren<CodeEdit*>();
        for (auto* one : all) {
            if (one->isVisibleTo(panel->widget())) {
                return one;
            }
        }
        return all.isEmpty() ? nullptr : all.constLast();
    }
    void press(const char* button) const { panel->findChild<QToolButton*>(QLatin1String{button})->click(); }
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
    CHECK_FALSE(desk.panel->isHidden());
    REQUIRE(desk.tabs()->count() == 1); // an example to begin with
    CHECK(desk.panel->mayClose());      // untouched, it is no loss
    desk.edit()->setPlainText(QStringLiteral("(defun c:KOLO ()\n  (entmake '((0 . \"CIRCLE\") (10 0 0) (40 . 5)))\n  (princ)\n)"));
    desk.press("scriptStart");
    CHECK(desk.wait([&] { return desk.state() == QStringLiteral("Skrypt zakończył działanie."); }));
    CHECK(desk.objects() == 1);
    CHECK(desk.consents == 0);
    desk.command("_U");
    CHECK(desk.objects() == 0);

    desk.edit()->setPlainText(QStringLiteral("(setq a 1)\n\n(car a)"));
    desk.press("scriptStart");
    CHECK(desk.wait([&] { return desk.edit()->errorLine() == 3; }));
    desk.edit()->setPlainText(QStringLiteral("(setq a 1)\n(foo"));
    desk.press("scriptStart");
    CHECK(desk.wait([&] { return desk.edit()->errorLine() > 0; }));

    desk.command("_SCRIPTEDITOR");
    CHECK(desk.panel->isHidden());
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
    REQUIRE(desk.tabs()->count() == 2); // the example and the file, once
    auto* edit = desk.edit();
    edit->moveCursor(QTextCursor::End);
    edit->insertPlainText(QStringLiteral("(ż)"));
    CHECK(desk.tabs()->tabText(1) == QStringLiteral("a.lsp •"));
    CHECK_FALSE(desk.panel->mayClose());
    CHECK(read(path) == "(a)\r\n(b)\r\n");
    key(*edit, Qt::Key_S, Qt::ControlModifier);
    QApplication::processEvents();
    CHECK(read(path) == "(a)\r\n(b)\r\n(\xC5\xBC)");
    CHECK(desk.tabs()->tabText(1) == QStringLiteral("a.lsp"));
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
    CHECK(desk.tabs()->tabText(1) == QStringLiteral("b.lsp"));

    // Closing asks.
    edit->insertPlainText(QStringLiteral("x"));
    key(*edit, Qt::Key_W, Qt::ControlModifier);
    QApplication::processEvents();
    CHECK(desk.tabs()->count() == 2);
    desk.unsaved = ScriptEditorPanel::Unsaved::Discard;
    key(*edit, Qt::Key_W, Qt::ControlModifier);
    QApplication::processEvents();
    CHECK(desk.tabs()->count() == 1);
    qobject_cast<QToolButton*>(desk.tabs()->tabButton(0, QTabBar::RightSide))->click();
    QApplication::processEvents();
    CHECK(desk.tabs()->count() == 0);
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
    auto* panel = second.findChild<ScriptEditorPanel*>();
    CHECK(panel->mayClose()); // never opened, it forgets nothing
    QMetaObject::invokeMethod(&second, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("_NEW")));
    second.show();
    QMetaObject::invokeMethod(&second, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("_SCRIPTEDITOR")));
    QApplication::processEvents();
    const auto* tabs = panel->findChild<QTabBar*>(QStringLiteral("scriptTabs"));
    REQUIRE(tabs->count() == 1);
    CHECK(tabs->tabText(0) == QStringLiteral("a.py"));
}
