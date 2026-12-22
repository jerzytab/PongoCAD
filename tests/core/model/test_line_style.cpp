#include "../../tools/fake_host.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/tools/EntityProperties.hpp>

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <vector>

namespace geo = microcad::core::geometry;
namespace commands = microcad::core::commands;
using namespace microcad::core::model;

TEST_CASE("A new drawing has the metric linetypes", "[model][linestyle]") {
    const Document doc;
    REQUIRE(doc.findLinetypeByName("hidden") != nullptr);
    CHECK(doc.findLinetypeByName("HIDDEN")->pattern.dashes.size() == 2);
    CHECK(doc.findLinetype(LinetypeId::continuous())->name == "Continuous");
    CHECK(doc.findLinetype(LinetypeId::byLayer()) == nullptr);
    // The layers for axes and hidden edges use their usual linetypes.
    CHECK(doc.findLinetype(doc.findLayerByName("Osie")->linetype)->name == "CENTER");
    CHECK(doc.findLinetype(doc.findLayerByName("Ukryte")->linetype)->name == "HIDDEN");
}

TEST_CASE("Defining a linetype twice replaces its pattern", "[model][linestyle]") {
    Document doc;
    const auto count = doc.linetypes().size();
    const auto id = doc.defineLinetype("GAZ", "gaz", {5.0, -1.0});
    CHECK(doc.defineLinetype("gaz", "gaz 2", {8.0, -2.0}) == id);
    CHECK(doc.linetypes().size() == count + 1);
    CHECK(geo::isClose(doc.findLinetype(id)->pattern.dashes[0], 8.0));
    doc.defineLinetype("CONTINUOUS", "", {1.0, -1.0});
    CHECK(doc.findLinetype(LinetypeId::continuous())->pattern.dashes.empty());
}

TEST_CASE("Line style comes from the object or its layer", "[model][linestyle]") {
    Document doc;
    const auto axes = doc.findLayerByName("Osie")->id;
    const auto hidden = doc.findLinetypeByName("HIDDEN")->id;
    const auto byLayer = doc.addEntity(geo::LineSegment{{0.0, 0.0}, {1.0, 0.0}}, axes);
    const auto own = doc.addEntity(
        geo::LineSegment{{0.0, 0.0}, {1.0, 0.0}}, axes, std::nullopt, hidden, Lineweight{50}
    );
    CHECK(doc.resolveEntityLinetype(*doc.findEntity(byLayer)).name == "CENTER");
    CHECK(doc.resolveEntityLineweight(*doc.findEntity(byLayer)) == Lineweight::kDefaultHundredths);
    CHECK(doc.resolveEntityLinetype(*doc.findEntity(own)).name == "HIDDEN");
    CHECK(doc.resolveEntityLineweight(*doc.findEntity(own)) == 50);

    auto layer = *doc.findLayer(axes);
    layer.lineweight = Lineweight{70};
    REQUIRE(doc.updateLayer(layer));
    CHECK(doc.resolveEntityLineweight(*doc.findEntity(byLayer)) == 70);
}

TEST_CASE("New objects take the current line settings, undoably", "[model][linestyle][commands]") {
    Document doc;
    commands::UndoStack undo;
    const auto hidden = doc.findLinetypeByName("HIDDEN")->id;
    undo.executeAndPush(
        std::make_unique<commands::SetLineSettingsCommand>(LineSettings{hidden, Lineweight{35}, 2.0}), doc
    );
    undo.executeAndPush(std::make_unique<commands::AddEntityCommand>(geo::Circle{{0.0, 0.0}, 1.0}), doc);
    CHECK(doc.entities().front().linetype == hidden);
    CHECK(doc.entities().front().lineweight == Lineweight{35});
    undo.undo(doc);
    undo.undo(doc);
    CHECK(doc.lineSettings().linetype.isByLayer());
    CHECK(geo::isClose(doc.lineSettings().linetypeScale, 1.0));
}

TEST_CASE("Copies keep the line style of the original", "[tools][linestyle]") {
    microcad::test::FakeHost host;
    const auto hidden = host.doc.findLinetypeByName("HIDDEN")->id;
    const auto id = host.doc.addEntity(
        geo::LineSegment{{0.0, 0.0}, {10.0, 0.0}}, std::nullopt, std::nullopt, hidden, Lineweight{50}, 0.5
    );
    host.selected = {id};
    auto tool = microcad::tools::makeTool(microcad::tools::ToolKind::Copy);
    tool->start(host);
    tool->onPoint(host, {0.0, 0.0});
    tool->onPoint(host, {0.0, 5.0});
    REQUIRE(host.doc.entityCount() == 2);
    const auto& copy = host.doc.entities().back();
    CHECK(copy.linetype == hidden);
    CHECK(copy.lineweight == Lineweight{50});
    CHECK(geo::isClose(copy.linetypeScale, 0.5));
}

TEST_CASE("The palette edits linetype, scale and lineweight", "[tools][properties][linestyle]") {
    using namespace microcad::tools;
    Document doc;
    const std::vector ids{doc.addEntity(geo::Circle{{0.0, 0.0}, 1.0}), doc.addEntity(geo::Point{{0.0, 0.0}})};
    const auto center = doc.findLinetypeByName("CENTER")->id;
    const auto apply = [&](std::string_view key, const PropertyValue& value) {
        auto command = makePropertyChange(doc, ids, key, value);
        REQUIRE(command != nullptr);
        command->execute(doc);
    };
    apply("linetype", center);
    apply("lineweight", Lineweight{100});
    apply("linetype_scale", 0.25);
    for (const auto& entity : doc.entities()) {
        CHECK(entity.linetype == center);
        CHECK(entity.lineweight == Lineweight{100});
        CHECK(geo::isClose(entity.linetypeScale, 0.25));
    }
    CHECK(makePropertyChange(doc, ids, "linetype", center) == nullptr); // nothing to change
    CHECK(makePropertyChange(doc, ids, "linetype_scale", 0.0) == nullptr);
    CHECK(makePropertyChange(doc, ids, "linetype", LinetypeId{999}) == nullptr);
}
