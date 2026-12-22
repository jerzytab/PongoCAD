#include "fake_host.hpp"

#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/tools/EntityProperties.hpp>
#include <microcad/tools/QuickSelect.hpp>

#include <array>

namespace core = microcad::core;
using namespace microcad::test;
using model::Insert;

namespace {

/// Two lines made into a block in their place.
void makeCross(FakeHost& host, const char* name) {
    core::commands::BlockRequest request;
    request.name = name;
    request.base = {5.0, 5.0};
    request.objects = {
        host.doc.addEntity(geo::LineSegment{{0.0, 5.0}, {10.0, 5.0}}), host.doc.addEntity(geo::LineSegment{{5.0, 0.0}, {5.0, 10.0}})
    };
    auto change = core::commands::makeBlockCommand(host.doc, request);
    REQUIRE(change);
    host.execute(std::move(*change));
}

} // namespace

TEST_CASE("Points and objects are picked for a dialog", "[tools][block]") {
    FakeHost host;
    host.toolSettings.pickedPoint = geo::Vec2{1.0, 1.0};
    auto point = started(ToolKind::PickPoint, host);
    CHECK_FALSE(host.toolSettings.pickedPoint);
    point->onPoint(host, {3.0, 4.0});
    CHECK(point->isFinished());
    REQUIRE(host.toolSettings.pickedPoint);
    CHECK(host.toolSettings.pickedPoint->distanceTo({3.0, 4.0}) < 1e-12);

    host.selected = {host.doc.addEntity(geo::Circle{{0.0, 0.0}, 1.0})};
    CHECK(microcad::tools::makeTool(ToolKind::PickObjects)->requiresSelection());
    CHECK(started(ToolKind::PickObjects, host)->isFinished());
    CHECK(host.toolSettings.objectsPicked);
}

TEST_CASE("WSTAW keeps to the unit and the uniform scale of a block", "[tools][block]") {
    FakeHost host;
    auto units = host.doc.units();
    units.insertUnit = 6; // metres
    host.doc.setUnits(units);
    REQUIRE(host.doc.defineBlock(model::makeBlock("Sruba", {}, {}, {.description = {}, .insertUnit = 4, .uniformScale = true})));
    host.toolSettings.insertBlock = "Sruba";
    host.toolSettings.insertScaleX = 2.0;
    host.toolSettings.insertScaleY = -3.0;
    auto tool = started(ToolKind::InsertBlock, host);
    tool->onPoint(host, {0.0, 0.0});
    REQUIRE(host.doc.entityCount() == 1);
    const auto id = host.doc.entities()[0].id;
    CHECK(geo::isClose(geometryOf<Insert>(host.doc.entities()[0]).scaleX, 0.002));
    CHECK(geo::isClose(geometryOf<Insert>(host.doc.entities()[0]).scaleY, -0.002));

    host.execute(makePropertyChange(host.doc, std::array{id}, "scale.x", 5.0));
    CHECK(geometryOf<Insert>(host.doc.entities()[0]).scaleY == -5.0);
}

TEST_CASE("WSTAW places a block with the scale and rotation asked for", "[tools][block]") {
    FakeHost host;
    auto empty = started(ToolKind::InsertBlock, host);
    CHECK(empty->isFinished());

    makeCross(host, "Znak");
    host.toolSettings.insertBlock.clear();
    auto tool = started(ToolKind::InsertBlock, host);
    CHECK(tool->wantsText());
    tool->onText(host, "brak");
    CHECK(tool->wantsText());
    tool->onText(host, "znak");
    CHECK(tool->onKeyword(host, "S"));
    CHECK_FALSE(tool->onNumber(host, 0.0, {}));
    CHECK(tool->onNumber(host, 2.0, {}));
    CHECK(tool->onKeyword(host, "O"));
    CHECK(tool->onNumber(host, 90.0, {}));
    const auto preview = tool->preview(host.doc, {}, {50.0, 50.0});
    REQUIRE(preview.shapes.size() == 1);
    CHECK(std::holds_alternative<Insert>(preview.shapes[0].geometry));
    tool->onPoint(host, {50.0, 50.0});
    CHECK(tool->isFinished());
    const auto& insert = geometryOf<Insert>(host.doc.entities().back());
    CHECK(geo::isClose(insert.boundingBox().max.x, 60.0));
    CHECK(geo::isClose(insert.rotation.degrees(), 90.0));
}

TEST_CASE("Block properties show and edit the insert", "[tools][block][properties]") {
    FakeHost host;
    makeCross(host, "Znak");
    const std::array ids{host.doc.entities()[0].id};
    const auto sheet = describeSelection(host.doc, ids);
    CHECK(sheet.title == "Odniesienie do bloku");
    const auto row = std::ranges::find(sheet.rows, std::string{"block"}, [](const auto& r) { return std::string{r.key}; });
    REQUIRE(row != sheet.rows.end());
    CHECK(row->readOnly);
    CHECK(std::get<std::string>(*row->value) == "Znak");

    for (const auto& [key, value] : {std::pair{"position.x", 7.0}, {"position.y", 8.0}, {"scale.x", -2.0}, {"scale.y", 3.0}, {"rotation", 30.0}}) {
        INFO(key);
        auto change = makePropertyChange(host.doc, ids, key, value);
        REQUIRE(change);
        host.execute(std::move(change));
    }
    const auto& insert = geometryOf<Insert>(host.doc.entities()[0]);
    CHECK(insert.position.distanceTo({7.0, 8.0}) < 1e-12);
    CHECK(insert.scaleX == -2.0);
    CHECK(insert.scaleY == 3.0);
    CHECK(geo::isClose(insert.rotation.degrees(), 30.0));
    CHECK(makePropertyChange(host.doc, ids, "scale.x", 0.0) == nullptr);

    QuickSelectQuery query;
    query.type = QuickSelectType::Insert;
    CHECK(quickSelect(host.doc, query, {}).size() == 1);
}

TEST_CASE("WSTAW places a block from outside the drawing until Enter", "[tools][block]") {
    model::Document symbol;
    const auto water = symbol.addLayer("Woda", {0, 0, 255, false});
    model::Entity circle;
    circle.geometry = geo::Circle{{}, 1.0};
    circle.layerId = model::LayerId{1};
    symbol.addEntity(Insert{model::makeBlock("Hydrant", {}, {circle}), {}, 1.0, 1.0, {}}, water, model::Entity{}.color);

    FakeHost host;
    const auto layers = host.doc.layers();
    host.toolSettings.insertSource = InsertSource{std::make_shared<const model::Document>(symbol), 0.5};
    auto tool = started(ToolKind::InsertBlock, host);
    CHECK_FALSE(tool->onKeyword(host, "N"));
    tool->onPoint(host, {10.0, 20.0});
    tool->onPoint(host, {30.0, 20.0});
    CHECK_FALSE(tool->isFinished());
    tool->finish(host);
    CHECK(tool->isFinished());

    REQUIRE(host.doc.entityCount() == 2);
    CHECK(host.doc.blocks().size() == 1);
    const auto& first = host.doc.entities()[0];
    CHECK(geometryOf<Insert>(first).position.distanceTo({10.0, 20.0}) < 1e-12);
    CHECK(geo::isClose(geometryOf<Insert>(first).scaleX, 0.5));
    REQUIRE(host.doc.findLayerByName("Woda") != nullptr);
    CHECK(first.layerId == host.doc.findLayerByName("Woda")->id);
    CHECK(host.doc.findLayerByName("Woda")->color == model::ColorRgb{0, 0, 255, false});

    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 1);
    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 0);
    CHECK(host.doc.blocks().empty());
    CHECK(host.doc.layers() == layers);
}

TEST_CASE("WSTAW from outside uses the current layer for a block without its own", "[tools][block]") {
    model::Document symbol;
    symbol.addEntity(Insert{model::makeBlock("Znak", {}, {}), {}, 1.0, 1.0, {}}, model::LayerId{1});

    FakeHost host;
    // The block of the drawing goes first.
    model::Entity line;
    line.geometry = geo::LineSegment{{}, {1.0, 0.0}};
    REQUIRE(host.doc.defineBlock(model::makeBlock("Znak", {}, {line})));
    const auto current = host.doc.addLayer("Bieżąca", {9, 9, 9, false});
    host.doc.setActiveLayerId(current);
    host.toolSettings.insertSource = InsertSource{std::make_shared<const model::Document>(symbol)};
    auto tool = started(ToolKind::InsertBlock, host);
    tool->onPoint(host, {1.0, 1.0});
    REQUIRE(host.doc.entityCount() == 1);
    CHECK(host.doc.entities()[0].layerId == current);
    CHECK(geometryOf<Insert>(host.doc.entities()[0]).block->entities.size() == 1);
}
