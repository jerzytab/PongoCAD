// Scripts run by a real Python; skipped where there is none.

#include <pongocad/automation/PythonFinder.hpp>
#include <pongocad/automation/ScriptLibrary.hpp>
#include <pongocad/automation/ScriptRun.hpp>
#include <pongocad/core/text/Language.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTimer>

#include <algorithm>
#include <deque>
#include <map>

namespace automation = pongocad::automation;
namespace commands = pongocad::core::commands;
namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;

namespace {

constexpr int kTimeoutMs = 20000;

struct InEnglish {
    InEnglish() { pongocad::core::text::setLanguage(pongocad::core::text::Language::English); }
    ~InEnglish() { pongocad::core::text::setLanguage(pongocad::core::text::Language::Polish); }
    InEnglish(const InEnglish&) = delete;
    InEnglish& operator=(const InEnglish&) = delete;
};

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
    automation::ScriptFiles files{};
    automation::ScriptRun::Place place{};
    QStringList written;

    void run(const char* text, const QString& command = {}) {
        const QString exe = python();
        automation::ScriptRun run{drawing, "SKRYPT"};
        run.setFiles(files, place);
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
        written = run.written();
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
    return QByteArray{"import pongocad as pc\n@pc.command('"} + name + "', title='Tytuł')\ndef f():\n    pc.add_point((1, 2))\n";
}

} // namespace

TEST_CASE("A script adds objects of every kind in one undo step", "[automation]") {
    Bench b;
    b.run(R"(
import pongocad as pc
red = pc.layers.ensure("Otwory", color="red")
pc.add_line((0, 0), (10, 0))
pc.add_circle(pc.Point(1, 2) + (3, 0), 4, layer=red)
pc.add_arc((0, 0), 5, 0, 90, color=(1, 2, 3))
pc.add_polyline([(0, 0), (4, 0), (4, 3)], closed=True, bulges=[1])
pc.add_rectangle((0, 0), 6, 2)
pc.add_point((7, 8))
pc.add_ellipse((0, 0), (0, 2), 2)
pc.add_text("Zażółć", (1, 1), height=5, rotation=30)
print("gotowe", len(pc.entities()))
)");
    CHECK(b.failure.toStdString() == "");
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

TEST_CASE("What a script copies is tied as the original is", "[automation][constraints]") {
    Bench b;
    const auto line = b.drawing.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    model::BlockBehavior ties;
    ties.constraints = {{model::ConstraintKind::Horizontal, {{line}}}};
    b.drawing.setTies(ties);
    b.run(R"(
import pongocad as pc
line, = pc.entities("line")
twin = line.copy((0, 100))
twin.end = (20, 130)
)");
    CHECK(b.failure.toStdString() == "");
    REQUIRE(b.drawing.ties().constraints.size() == 2);
    CHECK(b.at<geo::LineSegment>(1).start.y == Catch::Approx(b.at<geo::LineSegment>(1).end.y));
    b.undo.undo(b.drawing);
    CHECK(b.drawing.ties() == ties);
}

TEST_CASE("A script reads, changes and deletes objects", "[automation]") {
    Bench b;
    const auto line = b.drawing.addEntity(geo::LineSegment{{0, 0}, {3, 4}});
    const auto circle = b.drawing.addEntity(geo::Circle{{0, 0}, 1});
    b.selection = {circle};
    b.run(R"(
import pongocad as pc
line, = pc.entities("line")
print(line.length, line.end.x, line.layer, line.color, line.bounds)
line.end = line.end * 2
line.color = "blue"
twin = line.copy((0, 100))
print(twin.start, len(pc.entities()))
circle, = pc.selection()
circle.radius *= 3
circle.move((5, 5)).scale((5, 5), 2)
print(round(circle.area, 2), hasattr(circle, "end"))
line.delete()
)");
    CHECK(b.failure.toStdString() == "");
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

TEST_CASE("A script places a picture", "[automation][images]") {
    Bench b;
    model::RasterImage image;
    image.file = "C:/skan.png";
    image.pixelsWide = 200;
    image.pixelsHigh = 100;
    image.u = {20, 0};
    image.v = {0, 10};
    b.drawing.addEntity(image);
    b.run(R"(
import pongocad as pc
image, = pc.entities("image")
print(image.file, image.width, image.height)
image.position = (5, 6)
image.width = 40
image.rotation = 90
image.fade = 70
)");
    CHECK(b.failure.toStdString() == "");
    CHECK(b.printed == QStringList{QStringLiteral("C:/skan.png 20.0 10.0")});
    const auto& made = b.at<model::RasterImage>(0);
    CHECK(geo::areClose(made.position, {5, 6}));
    CHECK(geo::areClose(made.u, {0, 40}));
    CHECK(geo::areClose(made.v, {-20, 0}));
    CHECK(made.fade == 70);
}

TEST_CASE("An error leaves the drawing alone and tells the line", "[automation]") {
    Bench b;
    SECTION("of Python") {
        b.run("import pongocad as pc\npc.add_line((0, 0), (1, 1))\nx = 1 / 0\n");
        CHECK(b.failure == QStringLiteral("Błąd skryptu w wierszu 3: ZeroDivisionError: division by zero"));
    }
    SECTION("of the syntax") {
        b.run("a = 1\ndef f(:\n");
        CHECK(b.failure.startsWith(QStringLiteral("Błąd skryptu w wierszu 2: Błąd składni")));
    }
    SECTION("of a value") {
        b.run("import pongocad as pc\npc.add_circle((0, 0), -1)\n");
        CHECK(b.failure == QStringLiteral("Błąd skryptu w wierszu 2: „radius” ma być większe od zera"));
    }
    SECTION("not a number") {
        b.run("import pongocad as pc\npc.add_circle((0, float('nan')), 1)\n");
        CHECK(b.failure == QStringLiteral("Błąd skryptu w wierszu 2: „center” ma być liczbą"));
    }
    SECTION("a locked layer") {
        b.drawing.addEntity(geo::Circle{{0, 0}, 1});
        auto layer = b.drawing.layers().front();
        layer.locked = true;
        b.drawing.updateLayer(layer);
        b.run("import pongocad as pc\npc.entities()[0].delete()\n");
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

TEST_CASE("Scripts get errors and questions in the language of the program", "[automation][language]") {
    const InEnglish english;
    Bench b;
    SECTION("from the library") {
        b.run("import pongocad as pc\npc.add_circle((0, 0), -1)\n");
        CHECK(b.failure.toStdString() == "Script error in line 2: “radius” has to be greater than zero");
    }
    SECTION("from the program") {
        b.run("import pongocad as pc\npc.define_block('a|b', [pc.add_point((0, 0))])\n");
        CHECK(b.failure.toStdString() == "Script error in line 2: “a|b” cannot be the name of a block");
    }
    SECTION("questions") {
        b.answers = {0, QJsonArray{1, 2}};
        b.run("import pongocad as pc\nprint(pc.ask_yes_no('Czy', default=False))\npc.ask_point()\n");
        CHECK(b.failure.toStdString() == "");
        REQUIRE(b.questions.size() == 2);
        CHECK(b.questions[0][QStringLiteral("prompt")].toString().toStdString() == "Czy [Yes (Y)/No (N)] <No>:");
        CHECK(b.questions[1][QStringLiteral("prompt")].toString().toStdString() == "Pick a point:");
        CHECK(b.printed.front() == QStringLiteral("True"));
    }
}

TEST_CASE("Other output of a script does not break the protocol", "[automation]") {
    Bench b;
    b.run("import os, sys, subprocess\nos.write(1, b'{\"done\": 1}\\n')\nsubprocess.run([sys.executable, '-c', 'print(5)'])\nprint('a\\nb', end='')\n");
    CHECK(b.failure.toStdString() == "");
    CHECK(b.printed == QStringList{QStringLiteral("a"), QStringLiteral("b")});
}

TEST_CASE("The parameters of a command are asked for by their types", "[automation]") {
    Bench b;
    b.answers = {2.5, 3, QStringLiteral("abc"), 0, 1, QJsonArray{1, 2}, QJsonArray{5, 6}};
    b.run(R"(
import pongocad as pc
from typing import Literal
@pc.command("Test", labels={"count": "Ile sztuk"})
def f(count: int = 5, name: str = "x", mirrored: bool = False, size: Literal["M6", "M8"] = "M8", at: pc.Point = None):
    end = pc.ask_point("Koniec:", base=at)
    print(count, name, mirrored, size, at, end)
)", QStringLiteral("TEST"));
    CHECK(b.failure.toStdString() == "");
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
        {QStringLiteral("b.py"), "from pongocad import command as c\nimport click\n@click.command('NIE')\ndef g(): pass\n@c('Tak')\ndef f():\n    '''Opis.\n\n    dalej'''\n"},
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
    CHECK(library.trouble(files[2], QStringLiteral("LINIA")).contains(QStringLiteral("należy do polecenia PongoCAD-a")));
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
    b.run("import pongocad as pc\nfor i in range(20000):\n    pc.add_line((i, 0), (i, 1))\n");
    CHECK(b.failure.toStdString() == "");
    CHECK(b.drawing.entities().size() == 20000);
    const auto added = timer.restart();
    b.undo.undo(b.drawing);
    CHECK(b.drawing.entities().empty());
    INFO("20000 lines: " << added << " ms, undo " << timer.elapsed() << " ms");
    CHECK(timer.elapsed() < 5000);
}

TEST_CASE("A script adds dimensions that follow what they measure", "[automation]") {
    Bench b;
    b.run(R"(
import pongocad as pc
line = pc.add_line((0, 0), (30, 40))
circle = pc.add_circle((100, 0), 5)
flat = pc.add_linear_dimension((0, 0), (30, 40), (15, -10))
tall = pc.add_linear_dimension((0, 0), (30, 40), (-10, 20))
long = pc.add_aligned_dimension(line.start, line.end, (0, 30), text="L=<>")
r = pc.add_radius_dimension(circle, (110, 0))
d = pc.add_diameter_dimension(circle, (100, 10))
a = pc.add_angular_dimension((0, 0), (10, 0), (0, 10), (5, 5))
print([round(x.value, 6) for x in (flat, tall, long, r, d, a)], tall.rotation, long.text, r.kind)
level = pc.add_linear_dimension((200, 0), (220, 0), (0, -10))
print(level.value, level.rotation)
level.delete()
circle.radius = 8
print(r.value, d.value)
circle.move((0, 50))
)");
    CHECK(b.failure.toStdString() == "");
    CHECK(b.printed.value(0) == QStringLiteral("[30.0, 40.0, 50.0, 5.0, 10.0, 90.0] 90.0 L=<> radius"));
    REQUIRE(b.drawing.entities().size() == 8);
    CHECK(b.at<geo::Dimension>(4).displayedText() == "L=50");
    CHECK(b.at<geo::Dimension>(5).value() == Catch::Approx(8)); // the circle changed later
    CHECK(b.printed.value(1) == QStringLiteral("20.0 0.0"));
    CHECK(b.printed.value(2) == QStringLiteral("8.0 16.0"));
    CHECK(geo::areClose(b.at<geo::Dimension>(5).first, {100, 50}));

    // And so does a change made by hand.
    auto before = b.drawing.entities()[0];
    auto after = before;
    after.geometry = geo::LineSegment{{0, 0}, {60, 80}};
    b.undo.executeAndPush(std::make_unique<commands::ModifyEntitiesCommand>(std::vector{before}, std::vector{after}), b.drawing);
    CHECK(b.at<geo::Dimension>(2).value() == Catch::Approx(60));
    b.undo.undo(b.drawing);
    b.undo.undo(b.drawing);
    CHECK(b.drawing.entities().empty());
}

TEST_CASE("A script sets the lengths of an insert", "[automation][lengths]") {
    Bench b;
    model::Entity frame;
    frame.geometry = geo::Polyline::makeRectangle({0, 0}, {100, 20});
    model::BlockParameter width{"Szer", {0, 0}, {100, 0}};
    width.step = 10;
    width.actions = {{{{90, -5}, {110, 25}}, 1.0, false}};
    model::BlockTraits traits;
    traits.behavior.parameters = {width};
    REQUIRE(b.drawing.defineBlock(model::makeBlock("Okno", {}, {frame}, traits)));
    b.run(R"(
import pongocad as pc
window = pc.insert_block("Okno", (0, 0))
print(window.parameters)
window.parameters = {"Szer": 158}
print(window.parameters)
try:
    window.parameters = {"Wys": 5}
except pc.Error as error:
    print(error)
)");
    CHECK(b.failure.toStdString() == "");
    REQUIRE(b.printed.size() == 3);
    CHECK(b.printed[0].startsWith(QStringLiteral("{'Szer': 100")));
    CHECK(b.printed[1].startsWith(QStringLiteral("{'Szer': 160")));
    CHECK(b.printed[2].contains(QStringLiteral("Wys")));
    CHECK(b.drawing.entities()[0].boundingBox().width() == Catch::Approx(160));
}

TEST_CASE("A script sets every kind of parameter", "[automation][lengths]") {
    using Kind = model::BlockParameterKind;
    Bench b;
    model::Entity line;
    line.geometry = geo::LineSegment{{0, 0}, {100, 0}};
    model::BlockTraits traits;
    model::BlockParameter width{"Width", {0, 0}, {100, 0}};
    width.actions = {{{{90, -5}, {110, 5}}, 1.0, false}};
    traits.behavior.parameters = {width};
    for (const auto kind : {Kind::Turn, Kind::Flip, Kind::Place}) {
        model::BlockParameter p{kind == Kind::Turn ? "Turn" : kind == Kind::Flip ? "Side" : "Label", {0, 0}, {0, 100}};
        p.kind = kind;
        p.actions = {{model::BlockAction::everything(), 1.0, false, model::BlockActionKind::Move}};
        traits.behavior.parameters.push_back(p);
    }
    traits.behavior.choices = {{"Size", {}, {"Width"}, {{"S", {100}, {"P-1"}}, {"L", {250}, {"P-2"}}}}};
    traits.behavior.choices[0].texts = {"Part"};
    REQUIRE(b.drawing.defineBlock(model::makeBlock("Bar", {}, {line}, traits)));
    b.run(R"(
import pongocad as pc
bar = pc.insert_block("Bar", (0, 0))
own = bar.parameters
own["Size"] = "L"
own["Side"] = True
own["Label"] = (5, 7)
bar.parameters = own
print(bar.parameters["Width"], bar.parameters["Size"], bar.parameters["Side"], bar.parameters["Label"], bar.parameters["Part"])
bar.parameters = {"Turn": 90, "Width": 40}
print(round(bar.parameters["Turn"]), bar.parameters["Size"])
try:
    bar.parameters = {"Size": "XL"}
except pc.Error as error:
    print(error)
try:
    bar.parameters = {"Part": "P-1"}
except pc.Error as error:
    print(error)
)");
    CHECK(b.failure.toStdString() == "");
    REQUIRE(b.printed.size() == 4);
    CHECK(b.printed[0].startsWith(QStringLiteral("250")));
    CHECK(b.printed[0].contains(QStringLiteral("P-2")));
    CHECK(b.printed[3].contains(QStringLiteral("Part")));
    CHECK(b.printed[0].contains(QStringLiteral("L True")));
    CHECK(b.printed[1].startsWith(QStringLiteral("90 None")));
    CHECK(b.printed[2].contains(QStringLiteral("XL")));
}

TEST_CASE("A script chooses the look of an insert", "[automation][lengths][looks]") {
    Bench b;
    model::Entity line;
    line.geometry = geo::LineSegment{{0, 0}, {100, 0}};
    auto front = line;
    front.geometry = geo::LineSegment{{0, 0}, {0, 200}};
    front.hiddenIn = 1;
    model::BlockTraits traits;
    traits.behavior.looks = {"View", {}, {{"Top", 1}, {"Front", 2}}};
    REQUIRE(b.drawing.defineBlock(model::makeBlock("Door", {}, {line, front}, traits)));
    b.run(R"(
import pongocad as pc
door = pc.insert_block("Door", (0, 0))
print(door.parameters["View"])
door.parameters = {"View": "Front"}
print(door.parameters["View"])
try:
    door.parameters = {"View": "Back"}
except pc.Error as error:
    print(error)
)");
    CHECK(b.failure.toStdString() == "");
    REQUIRE(b.printed.size() == 3);
    CHECK(b.printed[0].startsWith(QStringLiteral("Top")));
    CHECK(b.printed[1].startsWith(QStringLiteral("Front")));
    CHECK(b.printed[2].contains(QStringLiteral("Back")));
}

TEST_CASE("A script defines a block and inserts it with attributes", "[automation]") {
    Bench b;
    b.run(R"(
import pongocad as pc
frame = pc.add_rectangle((10, 10), 20, 8)
tag = pc.add_attribute("NUMER", (12, 12), 3, default="?", prompt="Numer")
pc.define_block("Tabliczka", [frame, tag], (10, 10))
print(pc.blocks(), len(pc.entities()))
for i in range(3):
    pc.insert_block("tabliczka", (0, i * 10), attributes={"numer": i + 1})
plain = pc.insert_block("Tabliczka", (50, 0), scale=(2, 1), rotation=90)
print(plain.attributes, plain.scale_x, plain.block, plain.rotation)
plain.attributes = {"NUMER": "X"}
try:
    pc.insert_block("Tabliczka", (0, 0), attributes={"KOLOR": 1})
except pc.Error as error:
    print(error)
)");
    CHECK(b.failure.toStdString() == "");
    CHECK(b.printed == QStringList{
        QStringLiteral("[Block(name='Tabliczka', attributes=('NUMER',))] 0"),
        QStringLiteral("{'NUMER': '?'} 2.0 Tabliczka 90.0"),
        QStringLiteral("Blok „Tabliczka” nie ma atrybutu „KOLOR”"),
    });
    REQUIRE(b.drawing.entities().size() == 4);
    const auto& second = b.at<model::Insert>(1);
    CHECK(second.block == b.drawing.findBlock("Tabliczka"));
    const auto shown = model::attributeTextsOf(b.drawing.entities()[1]);
    REQUIRE(shown.size() == 1);
    CHECK(std::get<geo::Text>(shown[0].geometry).content == "2");
    CHECK(geo::areClose(std::get<geo::Text>(shown[0].geometry).position, {2, 12}));
    b.undo.undo(b.drawing);
    CHECK(b.drawing.entities().empty());
    CHECK(b.drawing.findBlock("Tabliczka") == nullptr);
}

TEST_CASE("A script adds a table with numbers and a formula", "[automation]") {
    Bench b;
    b.run(R"py(
import pongocad as pc
t = pc.add_table([["Nazwa", "Sztuk"], ["Bardzo długa nazwa części", 2.5], ["B", 3], ["Razem", "=SUMA(B3:B4)"], [None]],
                 (5, 50), title="Zestawienie")
print(t.cells[2], t.position)
cells = t.cells
cells[3][1] = 10
t.cells = cells
pc.add_table([[1, 2]], (0, 0), header=False, column_widths=[10, 20], scale=2)
)py");
    CHECK(b.failure.toStdString() == "");
    CHECK(b.printed.value(0) == QStringLiteral("['Bardzo długa nazwa części', '2,5'] Point(x=5.0, y=50.0)"));
    const auto& table = b.at<geo::Table>(0);
    CHECK(table.isValid());
    CHECK((table.title && table.header));
    CHECK(table.shownCells().at(4 * 2 + 1) == "12,5");
    CHECK(table.columns[0] > table.columns[1]);
    CHECK(geo::isClose(table.rowHeight(2), table.rowHeight(3))); // the long name fits in one line
    CHECK(b.at<geo::Table>(1).width() == Catch::Approx(30));
}

TEST_CASE("A script hatches objects and the area around a point", "[automation]") {
    Bench b;
    b.run(R"(
import pongocad as pc
outer = pc.add_rectangle((0, 0), 100, 50)
hole = pc.add_circle((50, 25), 10)
h = pc.add_hatch([outer, hole], scale=2, rotation=45)
print(h.pattern, h.pattern_scale, round(h.area, 1))
solid = pc.add_hatch((50, 25), "SOLID", color="gray")
print(round(solid.area, 1))
for bad in (lambda: pc.add_hatch((500, 0)), lambda: pc.add_hatch(outer, "NIC"), lambda: pc.add_hatch(outer, scale=1e-5)):
    try:
        bad()
    except pc.Error as error:
        print(error)
outer.move((10, 0)); hole.move((10, 0))
)");
    CHECK(b.failure.toStdString() == "");
    REQUIRE(b.printed.size() == 5);
    CHECK(b.printed[0] == QStringLiteral("ANSI31 2.0 4685.8"));
    CHECK(b.printed[1] == QStringLiteral("314.2"));
    CHECK(b.printed[3] == QStringLiteral("Nie ma wzoru kreskowania „NIC”"));
    REQUIRE(b.drawing.entities().size() == 4);
    CHECK(b.at<geo::Hatch>(2).contains({105, 5})); // it moved with its objects
    CHECK_FALSE(b.at<geo::Hatch>(2).contains({60, 25}));
}

TEST_CASE("A script's hatch follows only the objects it was given", "[automation]") {
    Bench b;
    b.run(R"(
import pongocad as pc
pc.add_polyline([(0, 2), (1, 0), (0, -2), (-1, 0)], closed=True)
quarter = pc.add_polyline([(0, 0), (0, 2), (1, 0)], closed=True)
h = pc.add_hatch(quarter, "SOLID")
quarter.delete()
print(round(h.area, 3))
)");
    CHECK(b.failure.toStdString() == "");
    REQUIRE(b.printed.size() == 1);
    CHECK(b.printed[0] == QStringLiteral("1.0")); // not the rhombus, which shares an edge
}

TEST_CASE("Objects sent together keep their order, ids and mistakes", "[automation]") {
    Bench b;
    b.run(R"(
import pongocad as pc
made = [pc.add_circle((i, 0), 1) for i in range(2500)]
made[7].radius = 5
made[2400].delete()
print(len({c.id for c in made}), made[2499].center.x, len(pc.entities()))
errors = 0
for bad in (lambda: pc.add_circle((0, 0), 0), lambda: pc.add_line((1, 1), (1, 1)), lambda: pc.add_text("", (0, 0)),
            lambda: pc.add_polyline([(0, 0)]), lambda: pc.add_circle((0, 0), 1, layer="Nie ma"),
            lambda: pc.add_circle((0, 0), 1, color="rozowy"), lambda: pc.add_point((1, "a")), lambda: pc.add_point(3)):
    try:
        bad()
    except pc.Error:
        errors += 1
print(errors)
pc.add_point((9, 9))
raise SystemExit
)");
    CHECK(b.failure.toStdString() == "");
    CHECK(b.printed == QStringList{QStringLiteral("2500 2499.0 2499"), QStringLiteral("8")});
    REQUIRE(b.drawing.entities().size() == 2500);
    CHECK(b.at<geo::Circle>(7).radius == Catch::Approx(5));
    CHECK(b.at<geo::Circle>(8).center.x == Catch::Approx(8));
    CHECK(std::holds_alternative<geo::Point>(b.drawing.entities().back().geometry));
}

TEST_CASE("A script makes sheets with views and draws on them", "[automation]") {
    Bench b;
    b.run(R"py(
import pongocad as pc
pc.add_rectangle((0, 0), 1000, 500)
first = pc.add_layout("Rzut", "A3", margin=5)
with first:
    print([(e.type, round(e.view_scale, 4)) for e in pc.entities()])
    low, high = first.printable
    pc.add_text("Rysunek 1", low + (5, 5), 5)
    view = pc.add_view((10, 10), 100, 50, scale="1:20", view_center=(500, 250))
    view.view_scale = 0.1
print(len(pc.entities()), first.width, first.height, high)
second = pc.add_layout(paper=(300, 200), view=False)
second.update(name="Detal", monochrome=True)
third = pc.add_layout()
third.delete()
print([(l.name, l.monochrome) for l in pc.layouts()])
for bad in (lambda: pc.add_layout("rzut"), lambda: pc.add_layout("A/B"), lambda: pc.add_layout(paper="B9"),
            lambda: pc.add_layout(margin=200), lambda: pc.add_view((0, 0), 10, 10), lambda: third.name):
    try:
        bad()
    except pc.Error as error:
        print(error)
)py");
    CHECK(b.failure.toStdString() == "");
    REQUIRE(b.printed.size() == 9);
    CHECK(b.printed[0] == QStringLiteral("[('sheet_view', 0.2)]"));
    CHECK(b.printed[1] == QStringLiteral("1 420.0 297.0 Point(x=415.0, y=292.0)"));
    CHECK(b.printed[2] == QStringLiteral("[('Rzut', False), ('Detal', True)]"));
    CHECK(b.printed[3] == QStringLiteral("Układ „rzut” już istnieje"));
    REQUIRE(b.drawing.layouts().size() == 2);
    CHECK(b.drawing.currentSpace().isModel());
    REQUIRE(b.drawing.entities().size() == 4);
    CHECK(b.drawing.entities()[2].space == b.drawing.layouts()[0].id);
    CHECK(b.at<model::SheetView>(3).scale == Catch::Approx(0.1));
    CHECK(geo::areClose(b.at<model::SheetView>(3).center, {60, 35}));
    b.undo.undo(b.drawing);
    CHECK(b.drawing.layouts().empty());
    CHECK(b.drawing.entities().empty());
}

TEST_CASE("A script works on many files", "[automation]") {
    Bench b;
    std::map<QString, model::Document> disk;
    const auto withLine = [](double length) {
        model::Document document;
        document.addEntity(geo::LineSegment{{0, 0}, {length, 0}});
        return document;
    };
    disk[QStringLiteral("a.pongo")] = withLine(10);
    disk[QStringLiteral("b.dxf")] = withLine(20);
    const auto nameOf = [](const QString& path) { return QFileInfo{path}.fileName(); };
    std::vector<automation::ScriptFiles::Page> printed;
    b.files.open = [&](const QString& path) -> std::expected<automation::ScriptFiles::Opened, QString> {
        const auto at = disk.find(nameOf(path));
        if (at == disk.end()) {
            return std::unexpected{QStringLiteral("nie ma pliku")};
        }
        return automation::ScriptFiles::Opened{at->second, path.endsWith(QStringLiteral("dxf")) ? 3 : 0};
    };
    b.files.save = [&](const model::Document& document, const QString& path) -> std::expected<void, QString> {
        disk[nameOf(path)] = document;
        return {};
    };
    b.files.pdf = [&](const model::Document&, const QString&, auto pages) -> std::expected<void, QString> {
        printed.assign(pages.begin(), pages.end());
        return {};
    };
    b.place = {.name = QStringLiteral("glowny"), .path = QStringLiteral("C:/rysunki/glowny.pongo")};
    b.drawing.addEntity(geo::Circle{{0, 0}, 1});
    b.run(R"py(
import pongocad as pc
main = pc.drawing()
circle = pc.entities()[0]
total = 0
for name in ("a.pongo", "b.dxf", "c.pongo"):
    try:
        with pc.open_drawing(name) as drawing:
            layer = pc.layers.ensure("Nowa")
            line, = pc.entities("line")
            total += line.length
            pc.add_circle((5, 5), 2, layer="Nowa")
            line.update(layer=layer)
            try:
                circle.radius = 9
            except pc.Error as error:
                print(error)
            with pc.add_layout("Arkusz"):
                pc.add_point((1, 1))
            drawing.export_pdf("x.pdf", [pc.layouts()[0], pc.model], scale="1:2", paper="A3", monochrome=True)
            drawing.save()
    except pc.Error as error:
        print(error)
print(total, main.path, pc.drawing() is main, len(pc.entities()))
with pc.new_drawing() as made:
    pc.add_line((0, 0), (1, 1))
    made.save("nowy.pongo")
circle.radius = 4
main.save("kopia.pongo")
)py");
    CHECK(b.failure.toStdString() == "");
    REQUIRE(b.printed.size() == 5);
    CHECK(b.printed[0].contains(QStringLiteral("z innego rysunku")));
    CHECK(b.printed[2].startsWith(QStringLiteral("b.dxf: zapis usunąłby")));
    CHECK(b.printed[3] == QStringLiteral("c.pongo: nie ma pliku"));
    CHECK(b.printed[4].startsWith(QStringLiteral("30.0 ")));
    CHECK(b.printed[4].endsWith(QStringLiteral(" True 1")));
    CHECK(b.written.size() == 5);
    CHECK(QFileInfo{b.written.back()} == QFileInfo{QStringLiteral("C:/rysunki/kopia.pongo")});

    CHECK(disk[QStringLiteral("a.pongo")].entities().size() == 4); // with the view and the point
    CHECK(disk[QStringLiteral("a.pongo")].layouts().size() == 1);
    CHECK(disk[QStringLiteral("b.dxf")].entities().size() == 1);
    CHECK(disk[QStringLiteral("nowy.pongo")].entities().size() == 1);
    CHECK(std::get<geo::Circle>(disk[QStringLiteral("kopia.pongo")].entities()[0].geometry).radius == Catch::Approx(4));
    REQUIRE(printed.size() == 2);
    CHECK_FALSE(printed[0].model);
    CHECK((printed[0].sheet.monochrome && printed[1].sheet.monochrome));
    CHECK(printed[1].model);
    CHECK(printed[1].scale == 0.5);
    CHECK(printed[1].sheet.width == Catch::Approx(420));

    // Only the drawing shown has changed, in one step.
    REQUIRE(b.drawing.entities().size() == 1);
    CHECK(b.at<geo::Circle>(0).radius == Catch::Approx(4));
    b.undo.undo(b.drawing);
    CHECK(b.at<geo::Circle>(0).radius == Catch::Approx(1));
}

TEST_CASE("A failed script leaves no drawing open and tells its files", "[automation]") {
    Bench b;
    b.files.save = [](const model::Document&, const QString&) -> std::expected<void, QString> { return {}; };
    b.run(R"py(
import pongocad as pc
try:
    with pc.new_drawing() as made:
        pc.new_drawing()
        1 / 0
except ZeroDivisionError:
    print(pc.drawing() is made, len(pc.entities()))
with pc.new_drawing() as made:
    made.save("C:/x/y.pongo" if __import__("os").name == "nt" else "/x/y.pongo")
pc.drawing().save("z.pongo")
)py");
    CHECK(b.printed.value(0) == QStringLiteral("False 0"));
    CHECK(b.failure.contains(QStringLiteral("w wierszu 11: Podaj pełną ścieżkę")));
    CHECK(b.written.size() == 1);
}

TEST_CASE("Script sets the line width of a layer", "[scripts]") {
    Bench bench;
    bench.run(R"py(
import pongocad as pc
layer = pc.layers.ensure("Cienka")
print(layer.lineweight)
layer.lineweight = 0.18
print(layer.lineweight)
try:
    layer.lineweight = 0.19
except pc.Error as error:
    print("nie:", error)
pc.layers.ensure("Zwykła").lineweight = 0.5
pc.layers.ensure("Zwykła").lineweight = None
)py");
    REQUIRE(bench.finished);
    REQUIRE(bench.printed.size() == 3);
    CHECK(bench.printed[0] == "None");
    CHECK(bench.printed[1] == "0.18");
    CHECK(bench.printed[2].startsWith("nie: Nie ma takiej"));
    REQUIRE(bench.drawing.findLayerByName("Cienka") != nullptr);
    CHECK(bench.drawing.findLayerByName("Cienka")->lineweight == model::Lineweight{18});
    CHECK(bench.drawing.findLayerByName("Zwykła")->lineweight == model::Lineweight::standard());
}

TEST_CASE("A script defines linetypes, patterns and signs of the Library", "[automation][signs]") {
    Bench b;
    b.run(R"(
import pongocad as pc
pc.define_linetype("WODA", [20, -4], [pc.LineMark(22, "w", 1.5)], description="wodociąg")
pc.define_linetype("STRZALKI", [20], [pc.LineMark(10, strokes=[[(-1, 1), (0, 0)]], offset=0.5)], from_ends=True)
layer = pc.layers.ensure("SUWP", "blue")
layer.linetype = "WODA"
line = pc.add_line((0, 0), (100, 0), layer=layer)
print(layer.linetype, line.linetype, line.linetype_scale, "WODA" in pc.linetypes())
line.update(linetype="STRZALKI", linetype_scale=0.5)
area = pc.add_rectangle((0, 0), 40, 40, layer="0")
grass = pc.HatchPattern("TRAWNIK", [pc.HatchLine(90, (0, 0), (0, 10), (1.5, -8.5))])
fill = pc.add_hatch(area, grass)
print(fill.pattern)
pc.define_block("OTZT trawnik", [area, fill], sign="area")
for wrong in (
    lambda: pc.define_linetype("woda", [1, -1]), lambda: pc.define_linetype("X", [-1, 1]),
    lambda: pc.define_linetype("X", [1], [pc.LineMark(0)]), lambda: line.update(linetype="BRAK"),
    lambda: pc.define_block("Y", [pc.add_circle((0, 0), 1)], sign="line"),
):
    try:
        wrong()
    except pc.Error as error:
        print(error)
)");
    CHECK(b.failure.toStdString() == "");
    CHECK(b.printed == QStringList{
        QStringLiteral("WODA None 1.0 True"), QStringLiteral("TRAWNIK"),
        QStringLiteral("Rodzaj linii „woda” już istnieje"),
        QStringLiteral("Wzór linii zaczyna się od kreski albo kropki i ma jakąś długość"),
        QStringLiteral("Znaczek w linii potrzebuje tekstu albo kresek"), QStringLiteral("Nie ma rodzaju linii „BRAK”"),
        QStringLiteral("Znak liniowy lub powierzchniowy potrzebuje polilinii, która pokaże, jak go rysować"),
    });
    REQUIRE(!b.drawing.entities().empty());
    const auto& linetype = b.drawing.resolveEntityLinetype(b.drawing.entities()[0]);
    CHECK(linetype.name == "STRZALKI");
    CHECK(linetype.pattern.fromEnds);
    REQUIRE(linetype.pattern.marks.size() == 1);
    CHECK(geo::isClose(linetype.pattern.marks[0].offset, 0.5));
    const auto block = b.drawing.findBlock("OTZT trawnik");
    REQUIRE(block);
    CHECK(block->traits.sign == model::SignKind::Area);
    CHECK(block->entities.size() == 2);
}

TEST_CASE("A script makes a sign of a slope", "[automation][slope]") {
    Bench b;
    b.run(R"(
import pongocad as pc
edges = [pc.add_polyline([(0, y), (24, y)], layer="0") for y in (8, 0)]
try:
    pc.define_block("Zła", edges, sign="slope")
except pc.Error as error:
    print(error)
pc.define_block("Skarpa", [*edges, pc.add_line((0, 8), (0, 0), layer="0")], sign="slope")
)");
    CHECK(b.failure.toStdString() == "");
    REQUIRE(b.printed.size() == 1);
    CHECK(b.printed[0].contains(QStringLiteral("dwóch polilinii")));
}

TEST_CASE("A script changes the text of a line", "[automation][linetext]") {
    Bench b;
    b.run(R"(
import pongocad as pc
pc.define_linetype("WODA w", [46, -4], [pc.LineMark(48, "w", 1.5)])
pipes = [pc.add_line((0, i), (100, i)) for i in range(3)]
for pipe, size in zip(pipes, (100, 200, 100)):
    pipe.linetype = "WODA w"
    pipe.line_text = f"w{size}"
print([(pipe.line_text, pipe.linetype) for pipe in pipes])
try:
    pc.add_line((0, 0), (1, 1)).update(line_text="x")
except pc.Error as error:
    print(error)
)");
    CHECK(b.failure.toStdString() == "");
    CHECK(b.printed == QStringList{
        QStringLiteral("[('w100', 'WODA w100'), ('w200', 'WODA w200'), ('w100', 'WODA w100')]"),
        QStringLiteral("Rodzaj linii „Continuous” nie przyjmie opisu „x”"),
    });
}
