// Scripts run by a real Python; skipped where there is none.

#include <microcad/automation/PythonFinder.hpp>
#include <microcad/automation/ScriptLibrary.hpp>
#include <microcad/automation/ScriptRun.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTimer>

#include <algorithm>
#include <deque>

namespace automation = microcad::automation;
namespace commands = microcad::core::commands;
namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;

namespace {

constexpr int kTimeoutMs = 20000;

QString python() {
    const auto found = automation::findPython();
    if (!found) {
        SKIP("no Python 3.11+");
    }
    return *found;
}

struct Bench {
    model::Document drawing;
    commands::UndoStack undo;
    QStringList printed;
    std::vector<QJsonObject> questions;
    std::deque<QJsonValue> answers;
    QString failure;
    std::vector<model::EntityId> selection;
    bool finished{false};

    void run(const char* text, const QString& command = {}) {
        const QString exe = python();
        automation::ScriptRun run{drawing, "SKRYPT"};
        QEventLoop loop;
        QObject::connect(&run, &automation::ScriptRun::printed, [&](const QString& line) { printed.append(line); });
        QObject::connect(&run, &automation::ScriptRun::asked, [&](const QJsonObject& question) {
            questions.push_back(question);
            REQUIRE_FALSE(answers.empty());
            run.answer(answers.front());
            answers.pop_front();
        });
        QObject::connect(&run, &automation::ScriptRun::failed, [&](const QString& why) {
            failure = why;
            loop.quit();
        });
        QObject::connect(&run, &automation::ScriptRun::finished, [&] {
            finished = true;
            if (auto changes = run.takeChanges()) {
                undo.executeAndPush(std::move(changes), drawing);
            }
            loop.quit();
        });
        QTimer::singleShot(kTimeoutMs, &loop, &QEventLoop::quit);
        run.start(exe, {QStringLiteral("skrypt.py"), QByteArray{text}}, command, selection);
        loop.exec();
        INFO(failure.toStdString());
        REQUIRE((finished || !failure.isEmpty()));
    }
    template <class Geometry>
    [[nodiscard]] const Geometry& at(std::size_t index) const {
        return std::get<Geometry>(drawing.entities().at(index).geometry);
    }
};

std::vector<automation::ScriptFile> inspected(automation::ScriptLibrary& library, std::vector<automation::ScriptSource> sources) {
    std::vector<automation::ScriptFile> out;
    QEventLoop loop;
    QTimer::singleShot(kTimeoutMs, &loop, &QEventLoop::quit);
    library.inspect(std::move(sources), [&](std::vector<automation::ScriptFile> files) {
        out = std::move(files);
        loop.quit();
    });
    if (out.empty()) {
        loop.exec();
    }
    return out;
}

QByteArray commandNamed(const char* name) {
    return QByteArray{"import microcad as mc\n@mc.command('"} + name + "', title='Tytuł')\ndef f():\n    mc.add_point((1, 2))\n";
}

} // namespace

TEST_CASE("A script adds objects of every kind in one undo step", "[automation]") {
    Bench b;
    b.run(R"(
import microcad as mc
red = mc.layers.ensure("Otwory", color="red")
mc.add_line((0, 0), (10, 0))
mc.add_circle(mc.Point(1, 2) + (3, 0), 4, layer=red)
mc.add_arc((0, 0), 5, 0, 90, color=(1, 2, 3))
mc.add_polyline([(0, 0), (4, 0), (4, 3)], closed=True, bulges=[1])
mc.add_rectangle((0, 0), 6, 2)
mc.add_point((7, 8))
mc.add_ellipse((0, 0), (0, 2), 2)
mc.add_text("Zażółć", (1, 1), height=5, rotation=30)
print("gotowe", len(mc.entities()))
)");
    CHECK(b.failure.toStdString().empty());
    REQUIRE(b.drawing.entities().size() == 8);
    CHECK(b.printed == QStringList{QStringLiteral("gotowe 8")});
    CHECK(geo::areClose(b.at<geo::LineSegment>(0).end, {10, 0}));
    CHECK(geo::areClose(b.at<geo::Circle>(1).center, {4, 2}));
    const auto* layer = b.drawing.findLayerByName("Otwory");
    REQUIRE(layer != nullptr);
    CHECK(layer->color == model::ColorRgb{255, 0, 0});
    CHECK(b.drawing.entities()[1].layerId == layer->id);
    CHECK(b.drawing.entities()[2].color == model::ColorRgb{1, 2, 3});
    CHECK(b.at<geo::Arc>(2).endAngle.degrees() == Catch::Approx(90));
    CHECK(b.at<geo::Polyline>(3).vertices.front().bulge == Catch::Approx(1));
    CHECK(b.at<geo::Polyline>(4).vertices.size() == 4);
    CHECK(b.at<geo::Ellipse>(6).majorRadius() == Catch::Approx(4)); // the longer axis is the major one
    CHECK(b.at<geo::Text>(7).content == "Zażółć");

    b.undo.undo(b.drawing);
    CHECK(b.drawing.entities().empty());
    CHECK(b.drawing.findLayerByName("Otwory") == nullptr);
    CHECK_FALSE(b.undo.canUndo());
    b.undo.redo(b.drawing);
    CHECK(b.drawing.entities().size() == 8);
}

TEST_CASE("A script reads, changes and deletes objects", "[automation]") {
    Bench b;
    const auto line = b.drawing.addEntity(geo::LineSegment{{0, 0}, {3, 4}});
    const auto circle = b.drawing.addEntity(geo::Circle{{0, 0}, 1});
    b.selection = {circle};
    b.run(R"(
import microcad as mc
line, = mc.entities("line")
print(line.length, line.end.x, line.layer, line.color, line.bounds)
line.end = line.end * 2
line.color = "blue"
twin = line.copy((0, 100))
print(twin.start, len(mc.entities()))
circle, = mc.selection()
circle.radius *= 3
circle.move((5, 5)).scale((5, 5), 2)
print(round(circle.area, 2), hasattr(circle, "end"))
line.delete()
)");
    CHECK(b.failure.toStdString().empty());
    CHECK(b.printed == QStringList{
        QStringLiteral("5.0 3.0 0 None (Point(x=0.0, y=0.0), Point(x=3.0, y=4.0))"),
        QStringLiteral("Point(x=0.0, y=100.0) 3"),
        QStringLiteral("113.1 False"),
    });
    CHECK(b.drawing.findEntity(line) == nullptr);
    const auto& made = std::get<geo::Circle>(b.drawing.findEntity(circle)->geometry);
    CHECK(made.radius == Catch::Approx(6));
    CHECK(geo::areClose(made.center, {5, 5}));
    CHECK(b.drawing.entities().back().color == model::ColorRgb{0, 0, 255});
    b.undo.undo(b.drawing);
    CHECK(b.drawing.entities().size() == 2);
    CHECK(std::get<geo::Circle>(b.drawing.findEntity(circle)->geometry).radius == Catch::Approx(1));
}

TEST_CASE("An error leaves the drawing alone and tells the line", "[automation]") {
    Bench b;
    SECTION("of Python") {
        b.run("import microcad as mc\nmc.add_line((0, 0), (1, 1))\nx = 1 / 0\n");
        CHECK(b.failure == QStringLiteral("Błąd skryptu w wierszu 3: ZeroDivisionError: division by zero"));
    }
    SECTION("of the syntax") {
        b.run("a = 1\ndef f(:\n");
        CHECK(b.failure.startsWith(QStringLiteral("Błąd skryptu w wierszu 2: Błąd składni")));
    }
    SECTION("of a value") {
        b.run("import microcad as mc\nmc.add_circle((0, 0), -1)\n");
        CHECK(b.failure == QStringLiteral("Błąd skryptu w wierszu 2: „radius” ma być większe od zera"));
    }
    SECTION("not a number") {
        b.run("import microcad as mc\nmc.add_circle((0, float('nan')), 1)\n");
        CHECK(b.failure.contains(QStringLiteral("w wierszu 2: Nieprawidłowa wartość")));
    }
    SECTION("a locked layer") {
        b.drawing.addEntity(geo::Circle{{0, 0}, 1});
        auto layer = b.drawing.layers().front();
        layer.locked = true;
        b.drawing.updateLayer(layer);
        b.run("import microcad as mc\nmc.entities()[0].delete()\n");
        CHECK(b.failure.contains(QStringLiteral("jest zablokowana")));
        CHECK(b.drawing.entities().size() == 1);
        return;
    }
    SECTION("the process dies") {
        b.run("import os\nos._exit(3)\n");
        CHECK(b.failure.startsWith(QStringLiteral("Skrypt zakończył się nieoczekiwanie")));
    }
    CHECK_FALSE(b.finished);
    CHECK(b.drawing.entities().empty());
}

TEST_CASE("Other output of a script does not break the protocol", "[automation]") {
    Bench b;
    b.run("import os, sys, subprocess\nos.write(1, b'{\"done\": 1}\\n')\nsubprocess.run([sys.executable, '-c', 'print(5)'])\nprint('a\\nb', end='')\n");
    CHECK(b.failure.toStdString().empty());
    CHECK(b.printed == QStringList{QStringLiteral("a"), QStringLiteral("b")});
}

TEST_CASE("The parameters of a command are asked for by their types", "[automation]") {
    Bench b;
    b.answers = {2.5, 3, QStringLiteral("abc"), 0, 1, QJsonArray{1, 2}, QJsonArray{5, 6}};
    b.run(R"(
import microcad as mc
from typing import Literal
@mc.command("Test", labels={"count": "Ile sztuk"})
def f(count: int = 5, name: str = "x", mirrored: bool = False, size: Literal["M6", "M8"] = "M8", at: mc.Point = None):
    end = mc.ask_point("Koniec:", base=at)
    print(count, name, mirrored, size, at, end)
)", QStringLiteral("TEST"));
    CHECK(b.failure.toStdString().empty());
    REQUIRE(b.questions.size() == 7);
    const auto prompt = [&](std::size_t i) { return b.questions[i][QStringLiteral("prompt")].toString(); };
    CHECK(prompt(0) == QStringLiteral("Ile sztuk <5>:")); // and again: 2.5 is no count
    CHECK(prompt(1) == prompt(0));
    CHECK(prompt(2) == QStringLiteral("Name <x>:"));
    CHECK(prompt(3) == QStringLiteral("Mirrored [Tak (T)/Nie (N)] <Nie>:"));
    CHECK(prompt(4) == QStringLiteral("Size [M6 (A)/M8 (B)] <M8>:"));
    CHECK(prompt(6) == QStringLiteral("Koniec:"));
    CHECK(b.questions[6][QStringLiteral("base")].toArray() == QJsonArray{1, 2});
    CHECK(b.printed.back() == QStringLiteral("3 abc True M8 Point(x=1.0, y=2.0) Point(x=5.0, y=6.0)"));
}

TEST_CASE("Commands are found without running the file", "[automation]") {
    python();
    QTemporaryDir folder;
    automation::ScriptLibrary library{folder.filePath(QStringLiteral("own")), [](const QString& name) { return name == QStringLiteral("LINIA"); }};
    const QString trace = folder.filePath(QStringLiteral("trace"));
    const auto files = inspected(library, {
        {QStringLiteral("a.py"), "open(r'" + trace.toUtf8() + "', 'w')\n" + commandNamed("otwory")},
        {QStringLiteral("b.py"), "from microcad import command as c\nimport click\n@click.command('NIE')\ndef g(): pass\n@c('Tak')\ndef f():\n    '''Opis.\n\n    dalej'''\n"},
        {QStringLiteral("c.py"), "print(1)\n"},
        {QStringLiteral("d.py"), "def f(:\n"},
    });
    REQUIRE(files.size() == 4);
    CHECK_FALSE(QFile::exists(trace));
    REQUIRE(files[0].commands.size() == 1);
    CHECK(files[0].commands[0].name == QStringLiteral("OTWORY"));
    CHECK(files[0].commands[0].title == QStringLiteral("Tytuł"));
    REQUIRE(files[1].commands.size() == 1);
    CHECK(files[1].commands[0].name == QStringLiteral("TAK"));
    CHECK(files[1].commands[0].title == QStringLiteral("Opis."));
    CHECK((files[2].commands.empty() && files[2].error.isEmpty()));
    CHECK(files[3].error.contains(QStringLiteral("w wierszu 1")));
}

TEST_CASE("The library keeps names apart and reads its folder", "[automation]") {
    python();
    QTemporaryDir folder;
    const auto builtIn = [](const QString& name) { return name == QStringLiteral("LINIA"); };
    const QString own = folder.filePath(QStringLiteral("own"));
    automation::ScriptLibrary library{own, builtIn};
    QStringList messages;
    QObject::connect(&library, &automation::ScriptLibrary::message, [&](const QString& text) { messages.append(text); });
    const auto files = inspected(library, {
        {folder.filePath(QStringLiteral("a.py")), commandNamed("OTWORY")},
        {folder.filePath(QStringLiteral("b.py")), commandNamed("OTWORY")},
        {folder.filePath(QStringLiteral("c.py")), commandNamed("LINIA")},
        {folder.filePath(QStringLiteral("d.py")), commandNamed("DWA SLOWA")},
    });
    library.add(files[0]);
    CHECK(messages.back() == QStringLiteral("Wczytano polecenie: OTWORY"));
    library.add(files[1]);
    CHECK(messages.back() == QStringLiteral("b.py: polecenie OTWORY jest już w pliku a.py."));
    CHECK(library.trouble(files[2], QStringLiteral("LINIA")).contains(QStringLiteral("należy do polecenia MicroCAD-a")));
    CHECK_FALSE(library.trouble(files[3], files[3].commands[0].name).isEmpty());
    CHECK(library.commands().size() == 1);

    REQUIRE(library.install(files[0]));
    CHECK(library.isInstalled(library.find(QStringLiteral("OTWORY"))->source.path));
    CHECK(library.commands().size() == 1);

    // The next start, and a file changed in an editor.
    automation::ScriptLibrary next{own, builtIn};
    QEventLoop loop;
    QObject::connect(&next, &automation::ScriptLibrary::commandsChanged, &loop, &QEventLoop::quit);
    QTimer::singleShot(kTimeoutMs, &loop, &QEventLoop::quit);
    next.loadFolder();
    loop.exec();
    REQUIRE(next.find(QStringLiteral("OTWORY")));
    QFile file{own + QStringLiteral("/a.py")};
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(commandNamed("NOWE"));
    file.close();
    loop.exec();
    CHECK(next.find(QStringLiteral("NOWE")));
    CHECK_FALSE(next.find(QStringLiteral("OTWORY")));
}

TEST_CASE("Thousands of objects added one by one stay quick", "[automation]") {
    Bench b;
    QElapsedTimer timer;
    timer.start();
    b.run("import microcad as mc\nfor i in range(20000):\n    mc.add_line((i, 0), (i, 1))\n");
    CHECK(b.failure.toStdString().empty());
    CHECK(b.drawing.entities().size() == 20000);
    const auto added = timer.restart();
    b.undo.undo(b.drawing);
    CHECK(b.drawing.entities().empty());
    INFO("20000 lines: " << added << " ms, undo " << timer.elapsed() << " ms");
    CHECK(timer.elapsed() < 5000);
}
