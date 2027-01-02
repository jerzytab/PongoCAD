// The bar with commands for the selected objects.

#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Groups.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/tools/CommandCatalog.hpp>
#include <pongocad/tools/Suggestions.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QFrame>
#include <QTemporaryDir>
#include <QToolButton>

using namespace pongocad;
namespace geo = core::geometry;
namespace model = core::model;

TEST_CASE("Commands fit the kind of the selected objects", "[ui][suggestions]") {
    model::Document document;
    const auto first = [&](std::vector<model::EntityId> ids) { return tools::suggestedCommands(document, ids).front(); };
    const auto line = document.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    const auto other = document.addEntity(geo::LineSegment{{10, 0}, {10, 10}});
    const auto circle = document.addEntity(geo::Circle{{0, 0}, 5});
    const auto point = document.addEntity(geo::Point{{0, 0}});
    const auto insert = document.addEntity(model::Insert{.block = model::makeBlock("Tree", {}, {model::Entity{.geometry = geo::Circle{{0, 0}, 1}}})});
    CHECK(first({line}) == "OFFSET");
    CHECK(first({line, other}) == "JOIN");
    CHECK(first({line, circle}) == "GROUP");
    CHECK(first({insert}) == "BEDIT");
    CHECK(first({point}) == "MOVE");
    CHECK(tools::suggestedCommands(document, {}).empty());

    for (const auto& ids : std::vector<std::vector<model::EntityId>>{{line}, {line, other}, {circle}, {insert}, {point}}) {
        const auto names = tools::suggestedCommands(document, ids);
        CHECK(names.size() <= 7);
        for (const auto name : names) {
            INFO(name);
            CHECK(tools::findCommand(tools::standardCommands(), name) != nullptr);
        }
    }
    auto layers = document.layers();
    layers.front().locked = true;
    document.setLayers(layers, document.activeLayerId());
    CHECK(tools::suggestedCommands(document, std::vector{line}).empty());
}

TEST_CASE("Suggested commands stand by the selected objects", "[ui][suggestions]") {
    model::Document document;
    const auto line = document.addEntity(geo::LineSegment{{0, 0}, {100, 100}});
    const auto other = document.addEntity(geo::LineSegment{{100, 100}, {200, 0}});
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("plan.pongo"));
    REQUIRE(io::native::saveFile(document, ui::toPath(path)));
    ui::MainWindow window;
    REQUIRE(window.openDrawingFile(path));
    auto* canvas = window.findChild<ui::CanvasWidget*>();
    auto* bar = window.findChild<QFrame*>(QStringLiteral("suggestionBar"));
    REQUIRE(bar != nullptr);
    canvas->resize(900, 700);
    const auto settle = [&] {
        for (int i = 0; i < 2; ++i) {
            static_cast<void>(canvas->grab());
            QCoreApplication::processEvents();
        }
    };
    settle();
    canvas->zoomExtents();
    settle();
    CHECK(bar->isHidden());

    canvas->setSelection(std::vector{line, other});
    settle();
    REQUIRE_FALSE(bar->isHidden());
    CHECK(canvas->rect().contains(bar->geometry()));
    auto* join = bar->findChild<QToolButton*>(QStringLiteral("suggestJOIN"));
    REQUIRE(join != nullptr);
    join->click();
    settle();
    canvas->selectAll();
    settle();
    REQUIRE(canvas->selectedEntityIds().size() == 1);

    SECTION("not while something is done") {
        canvas->selectAll();
        settle();
        CHECK_FALSE(bar->isHidden());
        canvas->startDrawTool(ui::ActiveDrawTool::Line);
        settle();
        CHECK(bar->isHidden());
    }
    SECTION("not when it is not wanted") {
        canvas->selectAll();
        QMetaObject::invokeMethod(bar, "unwanted");
        settle();
        CHECK(bar->isHidden());
        CHECK_FALSE(canvas->preferences().suggestions);
    }
}
