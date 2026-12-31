// Programs in AutoLISP in the window: commands, questions, variables, one step to undo.

#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDeadlineTimer>
#include <QFile>
#include <QKeyEvent>
#include <QTemporaryDir>

using pongocad::tools::ToolKind;
using pongocad::ui::CanvasWidget;
using pongocad::ui::MainWindow;

namespace {

struct Desk {
    QTemporaryDir folder;
    MainWindow window;
    CanvasWidget* canvas{window.findChild<CanvasWidget*>()};
    pongocad::ui::CommandLineDock* dock{window.findChild<pongocad::ui::CommandLineDock*>()};
    QStringList alerts;

    Desk() {
        window.setScriptConsent([](const auto&, const QString&) { return MainWindow::ScriptConsent::Once; });
        window.setLispAlert([this](const QString& text) { alerts << text; });
        canvas->resize(600, 400);
        run("_NEW");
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
    [[nodiscard]] QString history() { return dock->history(); }
    /// Runs it and gives what was printed.
    QString eval(const QByteArray& code) {
        ++count_;
        const auto mark = QStringLiteral("<done %1>").arg(count_);
        const auto from = history().size();
        // The value comes when the program is really over.
        run("(progn " + code + "\n(princ \"\\n\") \"<done " + QByteArray::number(count_) + ">\")");
        const bool ended = wait([&] {
            const auto now = history().mid(from);
            return now.contains(mark) || now.contains(QStringLiteral("LISP: "));
        });
        CHECK(ended);
        QApplication::processEvents();
        return history().mid(from);
    }
    void run(const QByteArray& code) { run(code.constData()); }
    void key(const char* text) {
        for (const QChar c : QString::fromUtf8(text)) {
            QKeyEvent press{QEvent::KeyPress, 0, Qt::NoModifier, QString{c}};
            QApplication::sendEvent(canvas, &press);
        }
    }
    void press(int code) {
        QKeyEvent event{QEvent::KeyPress, code, Qt::NoModifier};
        QApplication::sendEvent(canvas, &event);
    }
    [[nodiscard]] int objects() {
        canvas->selectAll();
        const auto count = static_cast<int>(canvas->selectedEntityIds().size());
        canvas->clearSelection();
        return count;
    }
    QString file(const char* name, const QByteArray& text) {
        const QString path = folder.filePath(QString::fromUtf8(name));
        QFile out{path};
        REQUIRE(out.open(QIODevice::WriteOnly));
        out.write(text);
        return path;
    }

private:
    int count_{0};
};

} // namespace

TEST_CASE("An expression typed at the console gives its value", "[lisp]") {
    Desk desk;
    desk.key("(strcat \"Ala ma \" (itoa (+ 2 3)))");
    desk.press(Qt::Key_Return);
    CHECK(desk.wait([&] { return desk.history().contains(QStringLiteral("\"Ala ma 5\"")); }));
    CHECK(desk.eval("(vlax-get-acad-object)").contains(QStringLiteral("Visual LISP")));
    (void)desk.eval("(alert \"Uwaga\")");
    CHECK(desk.alerts == QStringList{QStringLiteral("Uwaga")});
}

TEST_CASE("Commands given by a program draw, and one undo takes all back", "[lisp]") {
    Desk desk;
    const auto said = desk.eval("(command \"_.LINE\" '(0 0) '(100 0) \"100,50\" \"\")"
                                "(command \"CIRCLE\" (list 50 25) 10)"
                                "(command \"_RECTANG\" '(200 0) '(250 40))"
                                "(command \"_.PLINE\" '(0 100) \"_W\" 2 2 '(50 100) \"_A\" '(80 130) \"\")");
    INFO(said.toStdString());
    CHECK_FALSE(said.contains(QStringLiteral("LISP: ")));
    CHECK(desk.canvas->activeDrawTool() == ToolKind::None);
    CHECK(desk.objects() == 5);
    desk.run("_U");
    CHECK(desk.objects() == 0);
    desk.run("_REDO");
    CHECK(desk.objects() == 5);
}

TEST_CASE("Objects are selected as programs do it", "[lisp]") {
    Desk desk;
    const auto said = desk.eval("(command \"CIRCLE\" '(0 0) 10) (setq a (entlast))"
                                "(command \"CIRCLE\" '(100 0) 10)"
                                "(command \"_.MOVE\" a \"\" '(0 0) '(0 500))"
                                "(command \"_.COPY\" \"L\" \"\" '(0 0) '(50 0) \"\")"
                                "(command \"_.ERASE\" \"W\" '(80 -20) '(170 20) \"\")");
    INFO(said.toStdString());
    CHECK_FALSE(said.contains(QStringLiteral("LISP: ")));
    CHECK(desk.objects() == 1);
    CHECK_FALSE(desk.eval("(command \"_ERASE\" \"ALL\" \"\")").contains(QStringLiteral("LISP: ")));
    CHECK(desk.objects() == 0);
}

TEST_CASE("Commands with windows take their answers from a program", "[lisp]") {
    Desk desk;
    const auto said = desk.eval("(command \"_.-LAYER\" \"_M\" \"Osie 2\" \"_C\" \"1\" \"\" \"\")"
                                "(command \"_.TEXT\" \"_J\" \"_MC\" '(0 0) 5 0 \"Napis\")"
                                "(command \"_.ZOOM\" \"_E\")"
                                "(princ (strcat \"<\" (getvar \"CLAYER\") \"|\" (rtos (getvar \"TEXTSIZE\") 2 1) \">\"))"
                                "(command \"_.LAYER\" \"_S\" \"0\" \"\") (princ (getvar \"CLAYER\"))");
    INFO(said.toStdString());
    CHECK_FALSE(said.contains(QStringLiteral("LISP: ")));
    CHECK(said.contains(QStringLiteral("<Osie 2|5>")));
    CHECK(desk.objects() == 1);
    CHECK(desk.eval("(command \"_.LAYER\" \"_S\" \"Nie ma\" \"\")").contains(QStringLiteral("Nie ma warstwy")));
    CHECK(desk.eval("(command \"BZDURA\")").contains(QStringLiteral("BZDURA")));
}

TEST_CASE("Edits, blocks and properties work from a program", "[lisp]") {
    Desk desk;
    const auto good = [&](const QByteArray& code, int objects) {
        const auto said = desk.eval(code);
        INFO(code.toStdString() << "\n" << said.toStdString());
        CHECK_FALSE(said.contains(QStringLiteral("LISP: ")));
        CHECK(desk.canvas->activeDrawTool() == ToolKind::None);
        CHECK(desk.objects() == objects);
    };
    good("(command \"_.LINE\" '(0 0) '(100 0) \"\") (setq a (entlast)) (command \"_.LINE\" '(0 0) '(0 100) \"\") (setq b (entlast))", 2);
    good("(command \"_.FILLET\" \"_R\" 10) (command \"_.FILLET\" (list a '(50 0)) (list b '(0 50)))", 3);
    good("(command \"_.OFFSET\" 5 (list a '(50 0)) '(50 20) \"\")", 4);
    good("(command \"_.CHPROP\" a \"\" \"_C\" 1 \"_LT\" \"HIDDEN\" \"\")", 4);
    good("(command \"_.ROTATE\" \"ALL\" \"\" '(0 0) 90)", 4);
    good("(command \"_.SCALE\" \"ALL\" \"\" '(0 0) 2)", 4);
    good("(command \"_.MIRROR\" \"ALL\" \"\" '(500 0) '(500 10) \"_N\")", 8);
    good("(command \"_.MIRROR\" \"L\" \"\" '(900 0) '(900 10) \"_Y\")", 8);
    good("(command \"_.ERASE\" \"ALL\" \"\")", 0);
    good("(command \"_.LINE\" '(0 0) '(100 0) \"\") (command \"_.LINE\" '(50 -50) '(50 50) \"\") (setq c (entlast))"
         "(command \"_.TRIM\" c \"\" '(80 0) \"\")", 2);
    good("(command \"_.ARC\" '(200 0) '(250 50) '(300 0)) (command \"_.POLYGON\" 6 '(400 0) \"_I\" 20)"
         "(command \"_.POINT\" '(1 1)) (command \"_.ELLIPSE\" '(500 0) '(600 0) 20)", 6);
}

TEST_CASE("System variables are read, set and put back", "[lisp]") {
    Desk desk;
    const auto said = desk.eval("(setq o (getvar \"OSMODE\")) (setvar \"OSMODE\" 33) (princ (list \"A\" (getvar \"OSMODE\")))"
                                "(setvar \"OSMODE\" o) (setvar \"CMDECHO\" 0) (princ (= o (getvar \"OSMODE\"))) (princ (getvar \"NIEMA\"))");
    INFO(said.toStdString());
    CHECK(said.contains(QStringLiteral("(A 33)Tnil")));
}

TEST_CASE("A file with a command asks, draws in between and can be stopped", "[lisp]") {
    Desk desk;
    desk.window.loadScripts({desk.file("kreski.lsp",
        "(defun c:KRESKI ( / p r)\n"
        "  (setq r (getreal \"\\nPromien: \"))\n"
        "  (command \"_.PLINE\")\n"
        "  (while (setq p (getpoint \"\\nPunkt: \")) (command p))\n"
        "  (command \"\")\n"
        "  (command \"_.CIRCLE\" pause r)\n"
        "  (princ \"\\nGotowe\\n\") (princ))\n")});
    REQUIRE(desk.wait([&] { return desk.history().contains(QStringLiteral("KRESKI")); }));
    const auto prompts = [&](const char* text) {
        return desk.wait([&] { return desk.canvas->activeDrawTool() == ToolKind::LispQuestion && desk.dock->prompt().text().contains(QString::fromUtf8(text)); });
    };
    const auto type = [&](const char* text) {
        desk.key(text);
        desk.press(Qt::Key_Return);
        QApplication::processEvents();
    };
    desk.run("KRESKI");
    REQUIRE(prompts("Promien"));
    type("7");
    REQUIRE(prompts("Punkt"));
    type("0,0");
    REQUIRE(prompts("Punkt"));
    type("100,0");
    REQUIRE(prompts("Punkt"));
    type("100,100");
    REQUIRE(prompts("Punkt"));
    desk.press(Qt::Key_Return);
    REQUIRE(desk.wait([&] { return desk.canvas->activeDrawTool() == ToolKind::Circle; }));
    type("50,50");
    REQUIRE(desk.wait([&] { return desk.history().contains(QStringLiteral("Gotowe")); }));
    CHECK(desk.objects() == 2);
    desk.run("_U");
    CHECK(desk.objects() == 0);

    const auto settle = [&] { (void)desk.wait([deadline = QDeadlineTimer{200}] { return deadline.hasExpired(); }); };
    settle(); // until the program is really over
    desk.run("KRESKI");
    REQUIRE(prompts("Promien"));
    desk.press(Qt::Key_Escape);
    CHECK(desk.wait([&] { return desk.canvas->activeDrawTool() == ToolKind::None; }));
    settle();
    CHECK(desk.eval("(princ \"dalej\")").contains(QStringLiteral("dalej")));
}

TEST_CASE("Blocks, hatches, arrays and tables take the answers of AutoCAD", "[lisp]") {
    Desk desk;
    const auto good = [&](const QByteArray& code, int objects) {
        const auto said = desk.eval(code);
        INFO(code.toStdString() << "\n" << said.toStdString());
        CHECK_FALSE(said.contains(QStringLiteral("LISP: ")));
        CHECK(desk.canvas->activeDrawTool() == ToolKind::None);
        CHECK(desk.objects() == objects);
    };
    good("(command \"_.CIRCLE\" '(0 0) \"_D\" 20) (command \"_.-BLOCK\" \"Znak\" '(0 0) (entlast) \"\")", 0);
    good("(command \"_.INSERT\" \"Znak\" '(100 100) 1 1 0)", 1);
    good("(command \"_.ARRAY\" \"_L\" \"\" \"_R\" 2 3 10 20)", 6);
    good("(command \"_.-ARRAY\" \"_L\" \"\" \"_P\" '(0 0) 4 360 \"_Y\")", 9);
    good("(command \"_.ERASE\" \"_ALL\" \"\") (command \"_.RECTANG\" '(0 0) '(100 50)) (setq r (entlast))"
         "(command \"_.-HATCH\" \"_P\" \"ANSI31\" 1 0 \"_S\" r \"\" \"\") (command \"_.HATCH\" \"SOLID\" r \"\")", 3);
    good("(command \"_.-HATCH\" \"_P\" \"_SOLID\" '(50 25) \"\")", 4);
    good("(command \"_.EXPLODE\" r)", 7);
    good("(command \"_.STYLE\" \"Opis\" \"arial.ttf\" 2.5 1 0 \"_N\" \"_N\") (command \"_.TEXT\" '(0 0) 0 \"stala wysokosc\")", 8);
    good("(command \"_.MTEXT\" '(0 50) \"_J\" \"_TL\" \"_W\" 100 \"Ala\" \"ma kota\" \"\")", 9);
    good("(command \"_.PLINE\" '(500 0) '(600 0) '(600 50) \"\")"
         "(command \"_.STRETCH\" \"_C\" '(590 -10) '(700 70) \"\" '(0 0) '(10 0))", 10);
    good("(command \"_.LINE\" '(700 0) '(750 0) \"\") (command \"_.PEDIT\" \"_L\" \"_Y\" \"_W\" 2 \"\")", 11);
    good("(command \"_.DIMSTYLE\" \"_R\" (getvar \"DIMSTYLE\")) (command \"_.LIMITS\" '(0 0) '(420 297))"
         "(command \"_.-PURGE\" \"_A\" \"*\" \"_N\")", 11);
    CHECK(desk.eval("(command \"_.INSERT\" \"Znak\" '(0 0) 1 1 0)").contains(QStringLiteral("nie ma bloku")));
}
