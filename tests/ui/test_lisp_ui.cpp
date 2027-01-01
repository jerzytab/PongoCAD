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

TEST_CASE("Objects are read as lists and changed by them", "[lisp]") {
    Desk desk;
    const auto gives = [&](const QByteArray& code, const char* wanted) {
        const auto said = desk.eval("(princ \"[\") (prin1 (progn " + code + ")) (princ \"]\")");
        INFO(code.toStdString() << "\n" << said.toStdString());
        CHECK(said.contains(QStringLiteral("[%1]").arg(QString::fromUtf8(wanted))));
    };
    (void)desk.eval("(defun dxf (c e) (cdr (assoc c (entget e))))"
                    "(defun put (e c v / d) (setq d (entget e)) (entmod (if (assoc c d) (subst (cons c v) (assoc c d) d) (append d (list (cons c v))))))");
    (void)desk.eval("(command \"_.LINE\" '(1 2) '(30 40) \"\") (setq a (entlast)) (command \"_.CIRCLE\" '(5 6) 7) (setq b (entlast))");
    gives("(list (dxf 0 a) (dxf 8 a) (dxf 10 a) (dxf 11 a) (dxf 410 a))", "(\"LINE\" \"0\" (1.0 2.0 0.0) (30.0 40.0 0.0) \"Model\")");
    gives("(eq a (dxf -1 a))", "T");
    gives("(eq a (handent (dxf 5 a)))", "T");
    gives("(list (eq (entnext) a) (eq (entnext a) b) (entnext b))", "(T T nil)");
    gives("(put b 40 12.5) (put b 62 1) (list (dxf 40 b) (dxf 62 b))", "(12.5 1)");
    gives("(put b 62 256) (dxf 62 b)", "nil");
    gives("(put b 40 -1.0)", "nil");
    gives("(put b 8 \"No such\")", "nil");
    gives("(dxf 40 b)", "12.5");
    gives("(entdel a) (list (entget a) (eq (entnext) b))", "(nil T)");
    gives("(entdel a) (dxf 10 a)", "(1.0 2.0 0.0)");
    CHECK(desk.eval("(entmod (append (entget a) '((-3 (\"APP\" (1000 . \"x\"))))))").contains(QStringLiteral("-3")));
}

TEST_CASE("Programs make objects of every kind they know", "[lisp]") {
    Desk desk;
    const auto good = [&](const QByteArray& code, int objects) {
        const auto said = desk.eval("(princ (if (progn " + code + ") \"<yes>\" \"<no>\"))");
        INFO(code.toStdString() << "\n" << said.toStdString());
        CHECK(said.contains(QStringLiteral("<yes>")));
        CHECK(desk.objects() == objects);
    };
    good("(entmake '((0 . \"LAYER\") (100 . \"AcDbSymbolTableRecord\") (100 . \"AcDbLayerTableRecord\") (2 . \"Belki\") (70 . 0) (62 . 3)))", 0);
    good("(entmake '((0 . \"LINE\") (8 . \"Belki\") (10 0.0 0.0 0.0) (11 10.0 0.0 0.0)))", 1);
    good("(entmakex '((0 . \"CIRCLE\") (10 0.0 0.0) (40 . 3)))", 2);
    good("(entmake (list '(0 . \"ARC\") '(10 0.0 0.0) '(40 . 3.0) '(50 . 0.0) (cons 51 pi)))", 3);
    good("(entmake '((0 . \"LWPOLYLINE\") (100 . \"AcDbEntity\") (100 . \"AcDbPolyline\") (90 . 3) (70 . 1) (10 0.0 0.0) (10 10.0 0.0) (42 . 1.0) (10 10.0 10.0)))", 4);
    good("(= (length (vl-remove-if-not '(lambda (g) (= (car g) 10)) (entget (entlast)))) 3)", 4);
    good("(entmake '((0 . \"TEXT\") (1 . \"Ala\") (10 0.0 0.0) (40 . 2.5) (72 . 1) (73 . 2) (11 50.0 50.0)))", 5);
    good("(entmake '((0 . \"MTEXT\") (100 . \"AcDbEntity\") (100 . \"AcDbMText\") (10 0.0 0.0) (1 . \"Dwa\\\\Pwiersze\")))", 6);
    good("(and (entmake '((0 . \"POLYLINE\") (70 . 0))) (entmake '((0 . \"VERTEX\") (10 0.0 0.0))) (entmake '((0 . \"VERTEX\") (10 9.0 0.0))) (entmake '((0 . \"SEQEND\"))))", 7);
    good("(entmake '((0 . \"SOLID\") (10 0.0 0.0) (11 5.0 0.0) (12 0.0 5.0) (13 5.0 5.0)))", 8);
    good("(entmake '((0 . \"ELLIPSE\") (10 0.0 0.0) (11 5.0 0.0) (40 . 0.5) (41 . 0.0) (42 . 6.283185307179586)))", 9);
    good("(entmake '((0 . \"DIMENSION\") (70 . 1) (10 0.0 9.0) (13 0.0 0.0) (14 50.0 0.0) (1 . \"\")))", 10);
    good("(entmake '((0 . \"HATCH\") (2 . \"SOLID\") (70 . 1) (91 . 1) (92 . 3) (72 . 0) (73 . 1) (93 . 3) (10 0.0 0.0) (10 9.0 0.0) (10 9.0 9.0) (97 . 0) (75 . 0) (76 . 1)))", 11);
    good("(entmake '((0 . \"SPLINE\") (71 . 3) (11 0.0 0.0) (11 9.0 5.0) (11 20.0 0.0)))", 12);
    good("(entmake '((0 . \"XLINE\") (10 0.0 0.0) (11 0.0 1.0)))", 13);
    good("(entmake '((0 . \"POINT\") (10 1.0 1.0)))", 14);
    // Every record that (entget) gives makes the same again.
    good("(setq e (entnext) all T n 0) (while (and e (< n 14)) (setq d (entget e) n (1+ n)) (setq all (and all (entmake d))) (if (not all) (progn (print d) (setq e nil)) (setq e (entnext e)))) all", 28);
    CHECK(desk.eval("(entmake '((0 . \"3DSOLID\")))").contains(QStringLiteral("3DSOLID")));
    CHECK(desk.eval("(princ (entmake '((0 . \"LINE\") (10 0.0 0.0))))").contains(QStringLiteral("nil")));
}

TEST_CASE("Blocks with attributes are made, gone through and filled in", "[lisp]") {
    Desk desk;
    const auto said = desk.eval(
        "(entmake '((0 . \"BLOCK\") (2 . \"DRZWI\") (70 . 2) (10 0.0 0.0)))"
        "(entmake '((0 . \"LINE\") (10 0.0 0.0) (11 9.0 0.0)))"
        "(entmake '((0 . \"ATTDEF\") (1 . \"D1\") (2 . \"NR\") (3 . \"Numer\") (70 . 0) (10 0.0 2.0) (40 . 2.0)))"
        "(entmake '((0 . \"ENDBLK\")))"
        "(entmake '((0 . \"INSERT\") (66 . 1) (2 . \"DRZWI\") (10 100.0 0.0)))"
        "(entmake '((0 . \"ATTRIB\") (2 . \"NR\") (1 . \"D7\") (10 0.0 0.0) (40 . 2.0)))"
        "(entmake '((0 . \"SEQEND\")))"
        "(setq i (entlast) t1 (entnext i) d (entget t1))"
        "(princ (list \"<\" (cdr (assoc 0 d)) (cdr (assoc 2 d)) (cdr (assoc 1 d)) (cdr (assoc 0 (entget (entnext t1)))) \">\"))"
        "(entmod (subst '(1 . \"D8\") (assoc 1 d) d))"
        "(princ (cdr (assoc 1 (entget t1))))"
        "(setq b (tblsearch \"BLOCK\" \"drzwi\") k (cdr (assoc -2 b)))"
        "(while k (princ (strcat \"/\" (cdr (assoc 0 (entget k))))) (setq k (entnext k)))"
    );
    INFO(said.toStdString());
    CHECK(said.contains(QStringLiteral("(< ATTRIB NR D7 SEQEND >)D8/LINE/ATTDEF")));
    CHECK(desk.objects() == 1);
}

TEST_CASE("Programs select by windows and filters, and give the set to commands", "[lisp]") {
    Desk desk;
    const auto gives = [&](const QByteArray& code, const char* wanted) {
        const auto said = desk.eval("(princ \"[\") (prin1 (progn " + code + ")) (princ \"]\")");
        INFO(code.toStdString() << "\n" << said.toStdString());
        CHECK(said.contains(QStringLiteral("[%1]").arg(QString::fromUtf8(wanted))));
    };
    (void)desk.eval("(defun n (s) (if s (sslength s) 0))"
                    "(command \"_.LINE\" '(0 0) '(10 0) \"\") (command \"_.LINE\" '(0 100) '(500 100) \"\")"
                    "(command \"_.CIRCLE\" '(5 5) 2) (command \"_.CIRCLE\" '(300 5) 20)");
    gives("(n (ssget \"X\"))", "4");
    gives("(n (ssget \"_X\" '((0 . \"CIRCLE\"))))", "2");
    gives("(n (ssget \"X\" '((0 . \"CIRCLE\") (-4 . \">\") (40 . 10.0))))", "1");
    gives("(ssget \"X\" '((0 . \"ARC\")))", "nil");
    gives("(n (ssget \"W\" '(-5 -5) '(50 150)))", "2");
    gives("(n (ssget \"C\" '(-5 -5) '(50 150)))", "3");
    gives("(n (ssget \"CP\" '((-5 -5) (50 -5) (50 50) (-5 50)) '((0 . \"LINE\"))))", "1");
    gives("(n (ssget \"F\" '((300 -50) (300 150))))", "2");
    gives("(n (ssget '(5 0)))", "1");
    gives("(n (ssget \"P\"))", "1");
    gives("(ssget \"C\" '(290 0) '(310 9)) (ssname (ssget \"P\") 1)", "nil");
    (void)desk.eval("(command \"_.ERASE\" (ssget \"X\" '((0 . \"LINE\"))) \"\")");
    gives("(n (ssget \"X\"))", "2");
    gives("(sssetfirst nil (ssget \"X\")) (n (ssget \"I\"))", "2");
    gives("(n (cadr (ssgetfirst)))", "2");
}

TEST_CASE("Tables are gone through and layers changed", "[lisp]") {
    Desk desk;
    const auto said = desk.eval(
        "(command \"_.-LAYER\" \"_N\" \"Belki\" \"_C\" 1 \"Belki\" \"\")"
        "(setq l (tblnext \"LAYER\" T)) (while l (princ (strcat \"/\" (cdr (assoc 2 l)))) (setq l (tblnext \"LAYER\")))"
        "(princ (list (cdr (assoc 62 (tblsearch \"LAYER\" \"BELKI\"))) (tblsearch \"LAYER\" \"Nie\")))"
        "(setq d (entget (tblobjname \"LAYER\" \"Belki\")))"
        "(entmod (subst '(70 . 4) (assoc 70 d) (subst '(62 . -5) (assoc 62 d) d)))"
        "(setq d (tblsearch \"LAYER\" \"Belki\")) (princ (list (cdr (assoc 62 d)) (cdr (assoc 70 d))))"
        "(princ (cdr (assoc 2 (tblsearch \"STYLE\" (getvar \"TEXTSTYLE\")))))"
    );
    INFO(said.toStdString());
    CHECK(said.contains(QStringLiteral("/Belki(1 nil)(-5 4)")));
    CHECK_FALSE(said.contains(QStringLiteral("LISP: ")));
}

TEST_CASE("The user points at objects for a program and selects them", "[lisp]") {
    Desk desk;
    (void)desk.eval("(command \"_.LINE\" '(-50 0) '(50 0) \"\") (command \"_.CIRCLE\" '(0 80) 10)");
    desk.run("(progn (setq s (ssget '((0 . \"CIRCLE\")))) (princ (strcat \"wybrano:\" (itoa (sslength s)))) (princ))");
    REQUIRE(desk.wait([&] { return desk.canvas->activeDrawTool() == ToolKind::LispQuestion; }));
    desk.canvas->selectAll();
    desk.press(Qt::Key_Return);
    CHECK(desk.wait([&] { return desk.history().contains(QStringLiteral("wybrano:1")); }));
    (void)desk.wait([deadline = QDeadlineTimer{200}] { return deadline.hasExpired(); }); // until the program is really over
    desk.run("(progn (princ (strcat \"to:\" (cdr (assoc 0 (entget (car (entsel \"Wskaz sciane: \"))))))) (princ))");
    REQUIRE(desk.wait([&] { return desk.canvas->activeDrawTool() == ToolKind::LispQuestion; }));
    desk.canvas->givePoint({20.0, 0.0});
    CHECK(desk.wait([&] { return desk.history().contains(QStringLiteral("to:LINE")); }));
    CHECK(desk.canvas->activeDrawTool() == ToolKind::None);
}

TEST_CASE("One object is enough when a program says so", "[lisp]") {
    Desk desk;
    (void)desk.eval("(command \"_.CIRCLE\" '(0 80) 10)");
    desk.run("(progn (princ (strcat \"jeden:\" (itoa (sslength (ssget \":S\"))))) (princ))");
    REQUIRE(desk.wait([&] { return desk.canvas->isSelectingForTool(); }));
    desk.canvas->selectAll();
    emit desk.canvas->selectionChanged(); // comes with the next painting
    CHECK(desk.wait([&] { return desk.history().contains(QStringLiteral("jeden:1")); }));
}

TEST_CASE("Points go from one coordinate system to another, and parts of blocks are pointed at", "[lisp]") {
    Desk desk;
    auto said = desk.eval("(command \"_.UCS\" '(100 50) '(100 60) \"\")"
                          "(princ (list (trans '(10 0) 1 0) (trans '(100 60) 0 1) (trans '(1 0) 1 0 T) (trans '(7 8) 0 0)))");
    INFO(said.toStdString());
    CHECK(said.contains(QStringLiteral("((100.0 60.0 0.0) (10.0 0.0 0.0) (0.0 1.0 0.0) (7.0 8.0 0.0))")));
    (void)desk.eval("(command \"_.UCS\" \"_W\")"
                    "(entmake '((0 . \"BLOCK\") (2 . \"B\") (70 . 0) (10 0.0 0.0))) (entmake '((0 . \"LINE\") (10 0.0 0.0) (11 9.0 0.0)))"
                    "(entmake '((0 . \"CIRCLE\") (10 0.0 50.0) (40 . 5.0))) (entmake '((0 . \"ENDBLK\")))"
                    "(entmake '((0 . \"INSERT\") (2 . \"B\") (10 100.0 0.0)))");
    desk.run("(progn (setq r (nentsel \"Czesc: \")) (princ (list (cdr (assoc 0 (entget (car r)))) (last (caddr r)) (eq (entlast) (car (last r))) \"koniec\")) (princ))");
    REQUIRE(desk.wait([&] { return desk.canvas->activeDrawTool() == ToolKind::LispQuestion; }));
    desk.canvas->givePoint({105.0, 50.0});
    REQUIRE(desk.wait([&] { return desk.history().contains(QStringLiteral("koniec)")); }));
    CHECK(desk.history().contains(QStringLiteral("(CIRCLE (100.0 0.0 0.0) T koniec)")));
}

TEST_CASE("Curves, areas and texts are measured for programs", "[lisp]") {
    Desk desk;
    const auto gives = [&](const QByteArray& code, const char* wanted) {
        const auto said = desk.eval("(princ \"[\") (prin1 (progn " + code + ")) (princ \"]\")");
        INFO(code.toStdString() << "\n" << said.toStdString());
        CHECK(said.contains(QString::fromUtf8(wanted) + QLatin1Char{']'}));
    };
    gives("(vl-load-com) (command \"_.PLINE\" '(0 0) '(10 0) '(10 20) \"\") (setq e (entlast)) (vlax-curve-getDistAtParam e (vlax-curve-getEndParam e))", "30.0");
    gives("(vlax-curve-getPointAtDist (vlax-ename->vla-object e) 15)", "(10.0 5.0 0.0)");
    gives("(vlax-curve-getClosestPointTo e '(5 3))", "(5.0 0.0 0.0)");
    gives("(list (vlax-curve-getParamAtPoint e '(10 10)) (vlax-curve-getParamAtPoint e '(11 10)) (vlax-curve-isClosed e))", "(1.5 nil nil)");
    gives("(vlax-curve-getFirstDeriv e 0.5)", "(10.0 0.0 0.0)");
    gives("(vlax-curve-getPointAtDist e 31)", "nil");
    gives("(command \"_.RECTANG\" '(0 0) '(10 20)) (command \"_.AREA\" \"_O\" (entlast)) (list (getvar \"AREA\") (getvar \"PERIMETER\"))", "(200.0 60.0)");
    gives("(command \"_.AREA\" '(0 0) '(4 0) '(4 3) \"\") (getvar \"AREA\")", "6.0");
    gives("(setq b (textbox '((1 . \"Ala\") (40 . 10.0)))) (and (> (caadr b) 10.0) (< (caadr b) 40.0) (> (cadadr b) 5.0))", "T");
    gives("(> (getvar \"DIMSCALE\") 0)", "T");
}
