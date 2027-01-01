// A script dropped on the window: consent, its own command, the question for a point.

#include "drag_enter.hpp"

#include <pongocad/automation/PythonFinder.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <QApplication>
#include <QDeadlineTimer>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMimeData>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QToolButton>
#include <QUrl>

using pongocad::tools::ToolKind;
using pongocad::ui::CanvasWidget;
using pongocad::ui::MainWindow;
using Consent = MainWindow::ScriptConsent;

namespace {

QString scriptFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/scripts");
}

const QByteArray kHoles =
    "import pongocad as pc\n"
    "@pc.command('OTWORY', title='Rząd otworów', labels={'count': 'Liczba'})\n"
    "def holes(count: int = 5, spacing: float = 20.0):\n"
    "    start = pc.ask_point('Pierwszy otwór')\n"
    "    for i in range(count):\n"
    "        pc.add_circle(start + (i * spacing, 0), 4, layer=pc.layers.ensure('Otwory', color='red'))\n"
    "    print(f'Wstawiono: {count}')\n";

struct Desk {
    QTemporaryDir folder;
    MainWindow window;
    CanvasWidget* canvas{window.findChild<CanvasWidget*>()};
    pongocad::ui::CommandLineDock* dock{window.findChild<pongocad::ui::CommandLineDock*>()};
    Consent consent{Consent::Once};
    int asked{0};

    Desk() {
        if (!pongocad::automation::findPython()) {
            SKIP("no Python 3.11+");
        }
        window.setScriptConsent([this](const auto&, const QString&) {
            ++asked;
            return consent;
        });
        canvas->resize(600, 400);
        run("NOWY");
    }
    ~Desk() { QDir{scriptFolder()}.removeRecursively(); }

    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    }
    template <class Done>
    bool wait(Done done) {
        const QDeadlineTimer limit{20000};
        while (!done() && !limit.hasExpired()) {
            QApplication::processEvents(QEventLoop::WaitForMoreEvents, 50);
        }
        return done();
    }
    bool waitForText(const char* text) {
        return wait([&] { return dock->history().contains(QString::fromUtf8(text)); });
    }
    [[nodiscard]] QStringList suggested(const char* typed) {
        key(typed);
        const QStringList out = canvas->suggestedCommands();
        esc();
        return out;
    }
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
    void esc() { press(Qt::Key_Escape); }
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
    bool drop(const QString& path) {
        QMimeData data;
        data.setUrls({QUrl::fromLocalFile(path)});
        auto enter = pongocad::test::dragEnter(data);
        enter.ignore();
        QApplication::sendEvent(&window, &enter);
        if (!enter.isAccepted()) {
            return false;
        }
        QDropEvent event{QPointF{10, 10}, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier};
        QApplication::sendEvent(&window, &event);
        return true;
    }
    [[nodiscard]] QString prompt() {
        return dock->prompt().text();
    }
};

} // namespace

TEST_CASE("A dropped script brings a command that asks and draws", "[scripts]") {
    Desk desk;
    CHECK_FALSE(desk.drop(desk.file("a.txt", "x")));
    REQUIRE(desk.drop(desk.file("otwory.py", kHoles)));
    REQUIRE(desk.waitForText("Wczytano polecenie: OTWORY"));
    CHECK(desk.asked == 1);
    CHECK_FALSE(QDir{scriptFolder()}.exists());
    CHECK(desk.suggested("OTWOR").contains(QStringLiteral("OTWORY")));
    CHECK(desk.suggested("OTWORY").front() == QStringLiteral("OTWORY"));
    CHECK(desk.suggested("O").front() != QStringLiteral("OTWORY"));

    desk.key("OTWORY");
    desk.press(Qt::Key_Return);
    CHECK(desk.canvas->activeDrawTool() == ToolKind::Script);
    REQUIRE(desk.wait([&] { return desk.prompt() == QStringLiteral("Liczba <5>:"); }));
    desk.key("3");
    desk.press(Qt::Key_Return);
    REQUIRE(desk.wait([&] { return desk.prompt() == QStringLiteral("Spacing <20>:"); }));
    desk.press(Qt::Key_Return);
    REQUIRE(desk.wait([&] { return desk.prompt() == QStringLiteral("Pierwszy otwór:"); }));
    CHECK(desk.objects() == 0);
    desk.key("100,50");
    desk.press(Qt::Key_Return);
    REQUIRE(desk.waitForText("Wstawiono: 3"));
    REQUIRE(desk.wait([&] { return desk.canvas->activeDrawTool() == ToolKind::None; }));
    CHECK(desk.dock->history().contains(QStringLiteral("Liczba <5>: 3\n")));
    CHECK(desk.dock->history().count(QStringLiteral("Pierwszy otwór:")) == 1);
    CHECK(desk.objects() == 3);
    desk.run("COFNIJ");
    CHECK(desk.objects() == 0);
}

TEST_CASE("Esc stops a script, waiting or at work, and nothing stays", "[scripts]") {
    Desk desk;
    const bool busy = GENERATE(false, true);
    const QByteArray end = busy ? "print('praca')\nwhile True: pass\n" : "print('praca')\npc.ask_point('Gdzie')\n";
    desk.window.loadScripts({desk.file("a.py", "import pongocad as pc\npc.add_line((0, 0), (1, 1))\n" + end)});
    REQUIRE(desk.waitForText("praca"));
    REQUIRE(desk.wait([&] { return busy || desk.prompt() == QStringLiteral("Gdzie:"); }));
    desk.esc();
    CHECK(desk.canvas->activeDrawTool() == ToolKind::None);
    CHECK(desk.dock->history().contains(QStringLiteral("*Anulowano*")));
    CHECK(desk.objects() == 0);
}

TEST_CASE("A script takes text in the console and objects from the drawing", "[scripts]") {
    Desk desk;
    desk.run("LINIA");
    REQUIRE(desk.canvas->submitToolInput(QStringLiteral("0,0")));
    REQUIRE(desk.canvas->submitToolInput(QStringLiteral("10,0")));
    desk.canvas->cancelActiveTool();
    desk.window.loadScripts({desk.file("a.py",
        "import pongocad as pc\nname = pc.ask_text('Nazwa')\nchosen = pc.ask_selection()\n"
        "print(name, len(chosen), pc.ask_yes_no('Dalej', default=True))\n")});
    REQUIRE(desk.wait([&] { return desk.prompt() == QStringLiteral("Nazwa:"); }));
    desk.key("Zawór b 2");
    CHECK(desk.dock->findChild<QLineEdit*>()->text() == QStringLiteral("Zawór b 2"));
    desk.press(Qt::Key_Return);
    REQUIRE(desk.wait([&] { return desk.prompt() == QStringLiteral("Wybierz obiekty:"); }));
    desk.canvas->selectAll();
    desk.press(Qt::Key_Return);
    REQUIRE(desk.wait([&] { return desk.prompt().startsWith(QStringLiteral("Dalej")); }));
    desk.key("nie");
    desk.press(Qt::Key_Return);
    CHECK(desk.waitForText("Zawór b 2 1 False"));
}

TEST_CASE("The window closes while a script waits for an answer", "[scripts]") {
    Desk desk;
    desk.window.loadScripts({desk.file("a.py", "import pongocad as pc\npc.ask_text('Nazwa')\n")});
    CHECK(desk.wait([&] { return desk.prompt() == QStringLiteral("Nazwa:"); }));
}

TEST_CASE("An error is told in the console and the drawing stays", "[scripts]") {
    Desk desk;
    desk.window.loadScripts({desk.file("a.py", "import pongocad as pc\npc.add_line((0, 0), (1, 1))\nboom\n")});
    REQUIRE(desk.waitForText("Rysunek został bez zmian."));
    CHECK(desk.dock->history().contains(QStringLiteral("w wierszu 3: NameError")));
    CHECK(desk.canvas->activeDrawTool() == ToolKind::None);
    CHECK(desk.objects() == 0);
}

TEST_CASE("A changed file needs consent again, an installed one does not", "[scripts]") {
    Desk desk;
    const QByteArray first = "import pongocad as pc\n@pc.command('ZNAK')\ndef f():\n    print('pierwszy')\n";
    const QByteArray second = QByteArray{first}.replace("pierwszy", "drugi");
    const QString path = desk.file("znak.py", first);
    desk.window.loadScripts({path});
    REQUIRE(desk.waitForText("Wczytano polecenie: ZNAK"));
    desk.file("znak.py", second);
    desk.consent = Consent::Cancel;
    desk.run("ZNAK");
    REQUIRE(desk.wait([&] { return desk.asked == 2; }));
    CHECK(desk.canvas->activeDrawTool() == ToolKind::None);

    desk.consent = Consent::Install;
    desk.run("ZNAK");
    REQUIRE(desk.waitForText("drugi"));
    CHECK(desk.asked == 3);
    CHECK(QFile::exists(scriptFolder() + QStringLiteral("/znak.py")));

    // The next start has it.
    MainWindow next;
    auto* canvas = next.findChild<CanvasWidget*>();
    CHECK(desk.wait([&] {
        canvas->setTypedInput(QString{});
        canvas->setTypedInput(QStringLiteral("ZNAK"));
        return canvas->suggestedCommands().contains(QStringLiteral("ZNAK"));
    }));
}

TEST_CASE("Refusing consent loads nothing", "[scripts]") {
    Desk desk;
    desk.consent = Consent::Cancel;
    desk.window.loadScripts({desk.file("otwory.py", kHoles)});
    REQUIRE(desk.wait([&] { return desk.asked == 1; }));
    desk.run("OTWORY");
    CHECK(desk.dock->history().contains(QStringLiteral("Nieznane polecenie „OTWORY”")));
}

TEST_CASE("A script turns a folder of drawings into PDF files", "[scripts]") {
    Desk desk;
    using namespace pongocad;
    for (const char* name : {"a.pongo", "b.dxf"}) {
        core::model::Document document;
        document.addEntity(core::geometry::LineSegment{{0, 0}, {100, 50}});
        REQUIRE(ui::saveDrawing(document, ui::toPath(desk.folder.filePath(QString::fromUtf8(name)))).has_value());
    }
    const QString broken = desk.file("c.pongo", "nic");
    bool chosen = true;
    desk.window.setScriptPaths([&](const QString& kind) {
        CHECK(kind == QStringLiteral("folder"));
        return chosen ? QStringList{desk.folder.path()} : QStringList{};
    });
    REQUIRE(desk.drop(desk.file("pdf.py",
        "import pongocad as pc\n"
        "@pc.command('FOLDERPDF')\n"
        "def go():\n"
        "    folder = pc.ask_folder()\n"
        "    for path in sorted(folder.glob('*.*')):\n"
        "        if path.suffix not in ('.pongo', '.dxf'): continue\n"
        "        try:\n"
        "            with pc.open_drawing(path) as d:\n"
        "                pc.add_layout('Arkusz', 'A3')\n"
        "                d.export_pdf(path.with_suffix('.pdf'), [*pc.layouts(), pc.model])\n"
        "        except pc.Error as error:\n"
        "            print('Pominięto', error)\n"
        "    print('Gotowe')\n"
        "    raise pc.Error('koniec')\n")));
    REQUIRE(desk.wait([&] { return desk.suggested("FOLDERP").contains(QStringLiteral("FOLDERPDF")); }));
    desk.run("FOLDERPDF");
    REQUIRE(desk.waitForText("Pliki zapisane wcześniej przez skrypt zostały (2)."));
    CHECK(desk.dock->history().contains(QStringLiteral("Pominięto c.pongo")));
    for (const char* name : {"a.pdf", "b.pdf"}) {
        QFile pdf{desk.folder.filePath(QString::fromUtf8(name))};
        REQUIRE(pdf.open(QIODevice::ReadOnly));
        const auto content = pdf.readAll();
        CHECK(content.startsWith("%PDF"));
        CHECK(content.contains("/Count 2"));
    }
    CHECK(desk.objects() == 0);

    // Giving up the window ends the command.
    chosen = false;
    desk.run("FOLDERPDF");
    REQUIRE(desk.canvas->activeDrawTool() == ToolKind::Script);
    CHECK(desk.wait([&] { return desk.canvas->activeDrawTool() != ToolKind::Script; }));
}

TEST_CASE("A sheet made by a script gets its tab and open files are safe", "[scripts]") {
    Desk desk;
    using namespace pongocad;
    const QString path = desk.folder.filePath(QStringLiteral("otwarty.pongo"));
    REQUIRE(ui::saveDrawing(core::model::Document{}, ui::toPath(path)).has_value());
    REQUIRE(desk.window.openDrawingFile(path));
    REQUIRE(desk.drop(desk.file("arkusz.py",
        "import pongocad as pc\n"
        "with pc.add_layout('Skryptowy'):\n"
        "    pc.add_text('Na arkuszu', (20, 20))\n"
        "pc.drawing().save('kopia.pongo')\n"
        "try:\n"
        "    pc.drawing().save()\n"
        "except pc.Error as error:\n"
        "    print(error)\n")));
    REQUIRE(desk.waitForText("ten plik jest otwarty"));
    const auto* tab = desk.window.findChild<QToolButton*>(QStringLiteral("layoutTab1"));
    CHECK(desk.wait([&] {
        tab = desk.window.findChild<QToolButton*>(QStringLiteral("layoutTab1"));
        return tab != nullptr && tab->text() == QStringLiteral("Skryptowy");
    }));
    const auto copy = ui::loadDrawing(ui::toPath(desk.folder.filePath(QStringLiteral("kopia.pongo"))));
    REQUIRE(copy.has_value());
    CHECK(copy->document.layouts().size() == 1);
}

TEST_CASE("What a script prints comes below its answered questions", "[scripts]") {
    Desk desk;
    desk.window.loadScripts({desk.file("a.py",
        "import pongocad as pc\npc.ask_point('Gdzie')\npc.ask_yes_no('Dalej', default=True)\nprint('wynik')\n")});
    REQUIRE(desk.wait([&] { return desk.prompt() == QStringLiteral("Gdzie:"); }));
    desk.key("100,50");
    desk.press(Qt::Key_Return);
    REQUIRE(desk.wait([&] { return desk.prompt().startsWith(QStringLiteral("Dalej")); }));
    desk.key("T");
    desk.press(Qt::Key_Return);
    REQUIRE(desk.wait([&] { return desk.canvas->activeDrawTool() == ToolKind::None; }));
    const QStringList said = desk.dock->history().split(QLatin1Char{'\n'});
    const auto last = said.size() - 1;
    REQUIRE(last >= 2);
    CHECK(said[last] == QStringLiteral("wynik"));
    CHECK((said[last - 1].startsWith(QStringLiteral("Dalej")) && said[last - 1].endsWith(QStringLiteral(": T"))));
    CHECK(said[last - 2] == QStringLiteral("Gdzie: 100,50"));
    CHECK(desk.prompt().isEmpty());
}
