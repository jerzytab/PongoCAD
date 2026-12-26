#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/commands/Purge.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

namespace commands = pongocad::core::commands;
namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;

namespace {

using Names = std::vector<std::string>;

/// Only layer 0, so that the tests see just what they add.
model::Document plain() {
    model::Document document;
    document.setLayers({document.layers().front()}, model::LayerId{1});
    return document;
}

model::Entity on(model::LayerId layer, model::EntityGeometry geometry) {
    model::Entity entity;
    entity.id = model::EntityId{1};
    entity.layerId = layer;
    entity.geometry = std::move(geometry);
    return entity;
}

} // namespace

TEST_CASE("A new drawing has only its spare layers to purge", "[purge]") {
    CHECK(commands::unusedItems(plain()).count() == 0);
    const model::Document fresh;
    const auto unused = commands::unusedItems(fresh);
    CHECK(unused.layers.size() == fresh.layers().size() - 1);
    CHECK(unused.count() == unused.layers.size());
    CHECK(commands::removeItems(plain(), unused) == nullptr);
}

TEST_CASE("What objects use is not purged", "[purge]") {
    auto document = plain();
    const auto dashes = document.defineLinetype("Fence", "", std::vector<double>{5.0, -2.0});
    const auto seen = document.defineLinetype("Seen", "", std::vector<double>{4.0, -2.0});
    const auto kept = document.defineLinetype("Kept", "", std::vector<double>{3.0, -2.0});
    document.defineLinetype("Spare", "", std::vector<double>{1.0, -2.0});
    const auto walls = document.addLayer("Walls", {});
    const auto spare = document.addLayer("Spare", {});
    auto layer = *document.findLayer(walls);
    layer.linetype = dashes;
    document.updateLayer(layer);
    document.setTextStyles({{{.name = "Standard"}, {.name = "Used"}, {.name = "OfDimensions"}, {.name = "Unused"}}, 0});
    geo::DimensionStyle measures;
    measures.name = "Measures";
    measures.textStyle.name = "OfDimensions";
    auto styles = document.dimensionStyles();
    styles.styles.push_back(measures);
    document.setDimensionStyles(styles);
    geo::Text text;
    text.style.name = "USED"; // case does not matter
    document.addEntity(text, walls);
    geo::Dimension dimension;
    dimension.style = measures;
    document.addEntity(dimension, walls);
    model::SheetView view;
    view.looks = {{.layer = spare, .linetype = seen}};
    document.addEntity(view, walls);
    model::LayerState state = model::captureLayerState(document, "Before");
    state.layers.front().linetype = kept;
    document.setLayerStates({state});

    const auto unused = commands::unusedItems(document);
    CHECK(unused.layers == std::vector{spare});
    CHECK(unused.textStyles == Names{"Unused"});
    CHECK(unused.dimensionStyles.empty()); // ISO-25 is current
    REQUIRE(unused.linetypes.size() == 1);
    CHECK(document.findLinetype(unused.linetypes.front())->name == "Spare");
}

TEST_CASE("What only unused things use is purged with them", "[purge]") {
    auto document = plain();
    const auto dashes = document.defineLinetype("Fence", "", std::vector<double>{5.0, -2.0});
    const auto inside = document.addLayer("Inside", {});
    auto layer = *document.findLayer(inside);
    layer.linetype = dashes;
    document.updateLayer(layer);
    const auto after = document.defineLinetype("After", "", std::vector<double>{2.0, -2.0});
    document.setLineSettings({.linetype = after});
    const auto part = model::makeBlock("Part", {}, {on(inside, geo::Circle{{}, 2.0})});
    REQUIRE(document.defineBlock(part));
    REQUIRE(document.defineBlock(model::makeBlock("Whole", {}, {on(model::LayerId{1}, model::Insert{part})})));

    const auto unused = commands::unusedItems(document);
    CHECK(unused.blocks.size() == 2);
    CHECK(unused.layers == std::vector{inside});
    CHECK(unused.linetypes == std::vector{dashes});

    SECTION("not when their user stays") {
        auto chosen = unused;
        chosen.blocks = {"Part"};
        CHECK(commands::removableItems(document, chosen).count() == 0);
        chosen.blocks = {"Whole"};
        CHECK(commands::removableItems(document, chosen).blocks == Names{"Whole"});
        CHECK(commands::removableItems(document, chosen).layers.empty());
    }
    SECTION("in one step that can be undone") {
        const auto layers = document.layers().size();
        commands::UndoStack stack;
        stack.executeAndPush(commands::removeItems(document, unused), document);
        CHECK(document.blocks().empty());
        CHECK(document.findLayer(inside) == nullptr);
        CHECK(document.findLinetype(dashes) == nullptr);
        CHECK(commands::unusedItems(document).count() == 0);
        // The others keep their numbers, and a new one gets a free one.
        REQUIRE(document.findLinetype(after) != nullptr);
        CHECK(document.findLinetype(after)->name == "After");
        const auto fresh = document.defineLinetype("Fresh", "", std::vector<double>{1.0, -1.0});
        CHECK(document.findLinetype(fresh)->name == "Fresh");
        CHECK(document.defineLinetype("after", "changed", std::vector<double>{9.0, -1.0}) == after);
        CHECK(document.findLinetype(after)->description == "changed");

        stack.undo(document);
        CHECK(document.blocks().size() == 2);
        CHECK(document.layers().size() == layers);
        CHECK(document.findLinetype(dashes)->name == "Fence");
        stack.redo(document);
        CHECK(document.blocks().empty());
        CHECK(document.findLinetype(dashes) == nullptr);
    }
}

TEST_CASE("The current style stays current when others are purged", "[purge]") {
    auto document = plain();
    document.setTextStyles({{{.name = "Standard"}, {.name = "One"}, {.name = "Two"}, {.name = "Three"}}, 2});
    const auto unused = commands::unusedItems(document);
    CHECK(unused.textStyles == Names{"One", "Three"});
    commands::removeItems(document, unused)->execute(document);
    CHECK(document.currentTextStyle().name == "Two");
    CHECK(document.textStyles().styles.size() == 2);
}
