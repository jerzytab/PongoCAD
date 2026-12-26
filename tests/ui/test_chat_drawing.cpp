// What the model of the AI chat can do with a drawing.

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/ChatPanel.hpp>
#include <pongocad/ui/DrawingDraft.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPixmap>
#include <QTabBar>

using namespace pongocad;
using core::geometry::LineSegment;

namespace {

QJsonObject json(const char* text) {
    const auto document = QJsonDocument::fromJson(text);
    REQUIRE(document.isObject());
    return document.object();
}

assistant::ToolCall callOf(const char* name, const char* arguments) {
    return {QStringLiteral("1"), QString::fromLatin1(name), json(arguments)};
}

constexpr const char* kLine = R"({"objects":[{"type":"line","start":[0,0],"end":[10,0]}]})";

struct Desk {
    core::model::Document document;
    core::commands::UndoStack undo;
    ui::CanvasWidget canvas;
    bool open{true};
    ui::DrawingDraft draft{{document, undo, canvas, [this] { return open; }}};

    Desk() {
        canvas.resize(400, 300);
        canvas.setDocumentAndUndoStack(&document, &undo);
        undo.setChangeListener([this] { draft.drawingChanged(); });
        draw({{0.0, 50.0}, {10.0, 50.0}});
        (void)draft.beginTurn();
    }
    core::model::EntityId draw(const LineSegment& line) {
        undo.executeAndPush(
            std::make_unique<core::commands::AddEntitiesCommand>(std::vector<core::commands::AddEntitiesCommand::NewEntitySpec>{{line}}), document
        );
        return document.entities().back().id;
    }
    assistant::ToolResult run(const char* name, const char* arguments) { return draft.run(callOf(name, arguments), true); }
    QJsonObject done(const char* name, const char* arguments) {
        const auto result = run(name, arguments);
        INFO(result.text.toStdString());
        REQUIRE_FALSE(result.failed);
        return QJsonDocument::fromJson(result.text.toUtf8()).object();
    }
};

} // namespace

TEST_CASE("The tools have schemas that the providers take", "[ui][chat][draft]") {
    Desk desk;
    const auto specs = desk.draft.specs();
    CHECK(specs.size() == 8);
    for (const auto& spec : specs) {
        CAPTURE(spec.name.toStdString());
        CHECK_FALSE(spec.description.isEmpty());
        CHECK(spec.parameters.value(QStringLiteral("type")).toString() == QStringLiteral("object"));
        CHECK_FALSE(spec.parameters.value(QStringLiteral("properties")).toObject().isEmpty());
        CHECK(desk.draft.title(spec.name) != spec.name);
    }
}

TEST_CASE("What the model draws waits and is one step to undo", "[ui][chat][draft]") {
    Desk desk;
    desk.done("set_layer", R"({"name":"Shoe","color":"#ff0000","current":true})");
    desk.done("add_objects", kLine);
    const auto arc = desk.done(
        "add_objects", R"({"objects":[{"type":"arc","center":[0,0],"radius":5,"start_angle":0,"end_angle":180,"layer":"","color":"bylayer"}]})"
    );
    desk.done("add_objects", R"({"objects":[{"type":"dimension","kind":"linear","first":[0,0],"second":[10,0],"line_point":[5,-8]}]})");
    CHECK(arc.value(QStringLiteral("ids")).toArray().size() == 1);
    CHECK(desk.draft.waiting().contains(QStringLiteral("3")));
    CHECK(desk.document.entities().size() == 1);

    REQUIRE(desk.draft.canApply());
    desk.draft.apply();
    CHECK(desk.draft.waiting().isEmpty());
    REQUIRE(desk.document.entities().size() == 4);
    const auto* layer = desk.document.findLayerByName("Shoe");
    REQUIRE(layer != nullptr);
    CHECK(desk.document.entities()[2].layerId == layer->id);
    CHECK(desk.document.entities()[2].id.value == static_cast<std::uint64_t>(arc.value(QStringLiteral("ids"))[0].toInteger()));
    CHECK(desk.draft.beginTurn().contains(QStringLiteral("has taken")));

    desk.undo.undo(desk.document);
    CHECK(desk.document.entities().size() == 1);
    CHECK(desk.document.findLayerByName("Shoe") == nullptr);
}

TEST_CASE("The model changes and removes objects of the user", "[ui][chat][draft]") {
    Desk desk;
    const auto second = desk.draw({{0.0, 60.0}, {10.0, 60.0}});
    const auto first = desk.document.entities().front().id;
    desk.canvas.setSelection(std::array{first});
    const auto selected = desk.done("read_drawing", R"({"selected":true})");
    CHECK(selected.value(QStringLiteral("found")).toInt() == 1);
    const auto near = desk.done("read_drawing", R"({"area":[0,55,10,65]})").value(QStringLiteral("objects"));
    CHECK(near[0][QStringLiteral("id")].toInteger() == static_cast<qint64>(second.value));

    const auto ids = [](core::model::EntityId id, QJsonObject more) {
        more.insert(QStringLiteral("ids"), QJsonArray{static_cast<qint64>(id.value)});
        return more;
    };
    const auto moved = desk.draft.run({{}, QStringLiteral("transform_objects"), ids(first, json(R"({"kind":"move","by":[5,0]})"))}, true);
    CHECK_FALSE(moved.failed);
    CHECK_FALSE(desk.draft.run({{}, QStringLiteral("remove_objects"), ids(second, {})}, true).failed);
    CHECK(desk.document.entities().size() == 2);
    desk.draft.apply();
    REQUIRE(desk.document.entities().size() == 1);
    CHECK(std::get<LineSegment>(desk.document.entities().front().geometry).start.x == Catch::Approx(5.0));
}

TEST_CASE("Mistakes are told to the model and change nothing", "[ui][chat][draft]") {
    Desk desk;
    CHECK(desk.run("add_objects", R"({"objects":[{"type":"line","start":[0,0],"end":[1,1]},{"type":"circle","center":[0,0],"radius":-1}]})").failed);
    CHECK(desk.run("add_objects", R"({"objects":[]})").failed);
    CHECK(desk.run("remove_objects", R"({"ids":[999]})").failed);
    CHECK(desk.run("run_script", "{}").failed);
    CHECK(desk.draft.waiting().isEmpty());
    CHECK(desk.done("calculate", R"({"expressions":["sqrt(16)*2"]})").value(QStringLiteral("sqrt(16)*2")).toString() == QStringLiteral("8"));
}

TEST_CASE("The user is told what came of each step", "[ui][chat][draft]") {
    Desk desk;
    const auto told = [&](const char* tool, const char* arguments) {
        const auto call = callOf(tool, arguments);
        return desk.draft.detail(call, desk.draft.run(call, true));
    };
    CHECK(told("add_objects", R"({"objects":[{"type":"line","start":[0,0],"end":[1,0]},{"type":"circle","center":[0,0],"radius":1},{"type":"line","start":[0,0],"end":[0,1]}]})")
          == QStringLiteral("2 \u00d7 linia, okr\u0105g"));
    CHECK(told("read_drawing", "{}") == QStringLiteral("obiekty: 4"));
    CHECK(told("calculate", R"({"expressions":["2+3"]})") == QStringLiteral("2+3 = 5"));
    CHECK(told("set_layer", R"({"name":"Osie"})") == QStringLiteral("Osie"));
    CHECK(told("look_at_drawing", "{}").isEmpty());
}

TEST_CASE("The model sees what it has drawn", "[ui][chat][draft]") {
    Desk desk;
    desk.done("add_objects", R"({"objects":[{"type":"circle","center":[1000,1000],"radius":50}]})");
    const auto seen = desk.run("look_at_drawing", "{}");
    REQUIRE_FALSE(seen.failed);
    const auto picture = QImage::fromData(seen.picture, "PNG");
    REQUIRE(picture.width() == 1024);
    int dark = 0;
    for (int x = 0; x < picture.width(); ++x) {
        dark += qGray(picture.pixel(x, picture.height() / 2)) < 128 ? 1 : 0;
    }
    CHECK(dark >= 2); // both sides of the circle, which is in the middle
    CHECK(dark < 20);
    CHECK(desk.draft.run(callOf("look_at_drawing", "{}"), false).failed); // for a model that sees no pictures
}

TEST_CASE("The program counts the sums in coordinates", "[ui][chat][draft]") {
    Desk desk;
    desk.done("add_objects", R"j({"objects":[
        {"type":"polyline","points":["0,0","80-2*5, 0","[70, 100/2]"],"bulges":["tan(90/4)","0"],"closed":true},
        {"type":"circle","center":"-10, 5*sin(30)","radius":"1e1/4"},
        {"type":"line","start":["0", 1],"end":[2.5, 1]}
    ]})j");
    const auto id = [&](std::size_t index) { return static_cast<qint64>(desk.document.entities()[index].id.value); };
    desk.draft.apply();
    REQUIRE(desk.document.entities().size() == 4);
    const auto& shape = std::get<core::geometry::Polyline>(desk.document.entities()[1].geometry);
    CHECK(shape.vertices[1].position.x == Catch::Approx(70.0));
    CHECK(shape.vertices[2].position.y == Catch::Approx(50.0));
    CHECK(shape.vertices[0].bulge == Catch::Approx(0.41421356));
    const auto& circle = std::get<core::geometry::Circle>(desk.document.entities()[2].geometry);
    CHECK(circle.center.x == Catch::Approx(-10.0));
    CHECK(circle.center.y == Catch::Approx(2.5));
    CHECK(circle.radius == Catch::Approx(2.5));

    const auto about = [&](qint64 object, const char* more) {
        auto out = json(more);
        out.insert(QStringLiteral("ids"), QJsonArray{object});
        return out;
    };
    CHECK_FALSE(desk.draft.run({{}, QStringLiteral("change_objects"), about(id(2), R"({"set":{"radius":"2*3"}})")}, true).failed);
    CHECK_FALSE(desk.draft.run({{}, QStringLiteral("transform_objects"), about(id(2), R"({"kind":"move","by":"5+5, 0","more":true})")}, true).failed);
    desk.draft.apply();
    CHECK(std::get<core::geometry::Circle>(desk.document.entities()[2].geometry).center.x == Catch::Approx(0.0).margin(1e-9));
    CHECK(std::get<core::geometry::Circle>(desk.document.entities()[2].geometry).radius == Catch::Approx(6.0));

    const auto wrong = desk.run("add_objects", R"({"objects":[{"type":"line","start":"0,0","end":"5"}]})");
    CHECK(wrong.failed);
    CHECK(wrong.text.contains(QStringLiteral("\"end\"")));
}

TEST_CASE("What was drawn is shown to the model at once", "[ui][chat][draft]") {
    Desk desk;
    const auto shown = [&](std::vector<assistant::ToolCall> calls) {
        std::vector<assistant::ToolResult> results;
        for (const auto& call : calls) {
            results.push_back(desk.draft.run(call, true));
        }
        desk.draft.showDrawn(calls, results);
        std::string out;
        for (const auto& result : results) {
            out += result.picture.isEmpty() ? '-' : 'P';
        }
        return out;
    };
    const auto line = callOf("add_objects", kLine);
    const auto more = callOf("add_objects", R"({"more":true,"objects":[{"type":"line","start":"0,0","end":"5,5"}]})");
    CHECK(shown({line}) == "P");
    CHECK(shown({line, line, callOf("set_layer", R"({"name":"Osie"})")}) == "-P-"); // once is enough
    CHECK(shown({more}) == "-");
    CHECK(shown({line, callOf("look_at_drawing", "{}")}) == "-P");
    CHECK(shown({callOf("calculate", R"({"expressions":["2+3"]})")}) == "-");
    CHECK(shown({line, callOf("remove_objects", R"({"ids":[999]})")}) == "--"); // it has to be done again anyway
}

TEST_CASE("A draft follows what the user draws meanwhile", "[ui][chat][draft]") {
    Desk desk;
    const auto made = desk.done("add_objects", kLine).value(QStringLiteral("ids"))[0].toInteger();
    const auto own = desk.draw({{0.0, 80.0}, {10.0, 80.0}});
    CHECK(static_cast<qint64>(own.value) == made); // the same number
    CHECK(desk.draft.canApply());

    CHECK(desk.run("read_drawing", "{}").failed); // once, to tell about the new ids
    CHECK(desk.done("read_drawing", "{}").value(QStringLiteral("found")).toInt() == 3);
    desk.draft.apply();
    REQUIRE(desk.document.entities().size() == 3);
    CHECK(std::get<LineSegment>(desk.document.entities().back().geometry).start.y == Catch::Approx(0.0));
}

TEST_CASE("A draft that no longer fits cannot be taken until the user undoes", "[ui][chat][draft]") {
    Desk desk;
    const auto line = desk.document.entities().front().id;
    const QJsonObject wanted{{QStringLiteral("ids"), QJsonArray{static_cast<qint64>(line.value)}}, {QStringLiteral("set"), json(R"({"color":"#00ff00"})")}};
    REQUIRE_FALSE(desk.draft.run({{}, QStringLiteral("change_objects"), wanted}, true).failed);
    desk.undo.executeAndPush(std::make_unique<core::commands::RemoveEntitiesCommand>(std::vector{line}), desk.document);
    CHECK_FALSE(desk.draft.canApply());
    CHECK_FALSE(desk.draft.waiting().isEmpty());
    desk.draft.apply();
    CHECK(desk.document.entities().empty());
    desk.undo.undo(desk.document);
    CHECK(desk.draft.canApply());
    desk.draft.discard();
    CHECK(desk.draft.waiting().isEmpty());
    CHECK(desk.draft.beginTurn().contains(QStringLiteral("discarded")));
}

TEST_CASE("The draft is seen on the drawing", "[ui][chat][draft]") {
    Desk desk;
    desk.canvas.setGridVisible(false);
    const auto before = desk.canvas.grab().toImage();
    desk.done("add_objects", R"({"objects":[{"type":"line","start":[20,20],"end":[90,90]}]})");
    CHECK(desk.canvas.grab().toImage() != before);
    desk.draft.discard();
    CHECK(desk.canvas.grab().toImage() == before);
}

TEST_CASE("Each drawing keeps its own draft", "[ui][chat][draft]") {
    ui::MainWindow window;
    window.show();
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, QString::fromLatin1(command)));
    };
    auto* tools = window.findChild<ui::ChatPanel*>()->tools();
    REQUIRE(tools != nullptr);
    CHECK(tools->run(callOf("add_objects", kLine), true).failed); // no drawing
    run("_NEW");
    (void)tools->beginTurn();
    REQUIRE_FALSE(tools->run(callOf("add_objects", kLine), true).failed);
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("drawingTabs"));
    const int first = tabs->currentIndex();
    run("_NEW");
    CHECK(tools->waiting().isEmpty());
    CHECK(tools->run(callOf("add_objects", kLine), true).failed); // the question was about the other one
    tabs->setCurrentIndex(first);
    CHECK(tools->canApply());
    tools->apply();
    CHECK(tools->waiting().isEmpty());
}
