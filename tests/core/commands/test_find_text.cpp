#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/core/commands/FindText.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>

namespace commands = microcad::core::commands;
namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
using commands::TextPlace;

namespace {

geo::Text text(std::string content) {
    geo::Text out;
    out.content = std::move(content);
    return out;
}

std::size_t count(const model::Document& document, commands::TextQuery query) {
    return commands::findTexts(document, query).size();
}

bool replace(model::Document& document, const commands::TextQuery& query, std::string_view with) {
    const auto change = commands::replaceTexts(document, commands::findTexts(document, query), with);
    if (change) {
        change->execute(document);
    }
    return change != nullptr;
}

const std::string& contentOf(const model::Document& document, model::EntityId id) {
    return std::get<geo::Text>(document.findEntity(id)->geometry).content;
}

} // namespace

TEST_CASE("FIND passes over case and knows Polish letters", "[find]") {
    model::Document document;
    document.addEntity(text("ŁAZIENKA, łazienka i Łazienki"));
    document.addEntity(text("ŻÓŁĆ Źdźbło"));
    CHECK(count(document, {.text = "łazienk"}) == 3);
    CHECK(count(document, {.text = "Łazienk", .matchCase = true}) == 1);
    CHECK(count(document, {.text = "łazienka", .wholeWords = true}) == 2);
    CHECK(count(document, {.text = "azienka", .wholeWords = true}) == 0);
    CHECK(count(document, {.text = "żółć ź"}) == 1);
    CHECK(count(document, {.text = "zolc"}) == 0);
    CHECK(count(document, {}) == 0);
    const auto found = commands::findTexts(document, {.text = "źdźbło"});
    REQUIRE(found.size() == 1);
    CHECK(found[0].content.substr(found[0].from, found[0].to - found[0].from) == "Źdźbło");
}

TEST_CASE("FIND looks into every kind of object with a text", "[find]") {
    model::Document document;
    document.addEntity(text("Hall"));
    geo::Leader leader;
    leader.points = {{0, 0}, {5, 5}};
    leader.text = "hall door";
    document.addEntity(leader);
    geo::Dimension dimension;
    dimension.first = {0, 0};
    dimension.second = {1234, 0};
    dimension.linePoint = {0, 10};
    document.addEntity(dimension);
    dimension.text = "hall <>";
    document.addEntity(dimension);
    auto table = geo::Table::make(2, 2, 100, 10);
    table.cells = {"Hall", "2", "=B1*600", "hall hall"};
    document.addEntity(table);

    const auto found = commands::findTexts(document, {.text = "hall"});
    REQUIRE(found.size() == 6);
    CHECK(std::ranges::all_of(found, &commands::TextMatch::replaceable));
    CHECK(found[1].place == TextPlace::Leader);
    CHECK(found[2].place == TextPlace::Dimension);
    CHECK(found[5].part == 3);
    for (const char* shown : {"1234", "1200"}) { // measured, and the result of a formula
        const auto calculated = commands::findTexts(document, {.text = shown});
        REQUIRE_FALSE(calculated.empty());
        CHECK_FALSE(calculated[0].replaceable);
    }
    CHECK_FALSE(replace(document, {.text = "1200"}, "7"));

    REQUIRE(replace(document, {.text = "hall"}, "Room"));
    CHECK(count(document, {.text = "hall"}) == 0);
    CHECK(count(document, {.text = "Room", .matchCase = true}) == 6);
}

TEST_CASE("Replacing keeps formats and fields", "[find]") {
    model::Document document;
    auto rich = text("one two one 5.00 one");
    geo::TextFormat bold;
    bold.bold = true;
    geo::TextFormat field;
    field.field = geo::TextField{};
    rich.setRuns({{4, 7, bold}, {12, 16, field}});
    const auto id = document.addEntity(rich);
    CHECK_FALSE(replace(document, {.text = "5.0"}, "6"));
    REQUIRE(replace(document, {.text = "one"}, "three"));
    const auto& after = std::get<geo::Text>(document.findEntity(id)->geometry);
    CHECK(after.content == "three two three 5.00 three");
    REQUIRE(after.runs.size() == 2);
    CHECK(after.content.substr(after.runs[0].from, 3) == "two");
    CHECK(after.runs[1].format.field.has_value());
    CHECK(after.content.substr(after.runs[1].from, 4) == "5.00");
}

TEST_CASE("Only the chosen place is replaced, in one step", "[find]") {
    model::Document document;
    const auto id = document.addEntity(text("a-a-a"));
    const auto found = commands::findTexts(document, {.text = "a"});
    REQUIRE(found.size() == 3);
    const auto change = commands::replaceTexts(document, std::span{&found[1], 1}, "bb");
    change->execute(document);
    CHECK(contentOf(document, id) == "a-bb-a");
    change->undo(document);
    CHECK(contentOf(document, id) == "a-a-a");
}

TEST_CASE("Blocks are searched, their attributes also replaced", "[find]") {
    model::Document document;
    auto tag = text("NAME");
    tag.attribute = geo::AttributeDefinition{.defaultValue = "Oak"};
    auto note = text("Oak wood");
    note.position = {10, 0};
    model::Entity one;
    one.id = model::EntityId{1};
    one.geometry = tag;
    auto two = one;
    two.id = model::EntityId{2};
    two.geometry = note;
    REQUIRE(document.defineBlock(model::makeBlock("Door", {}, {one, two})));
    model::Insert insert;
    insert.block = document.findBlock("Door");
    insert.position = {1000, 0};
    insert.scaleX = insert.scaleY = 2;
    document.addEntity(insert);

    const auto found = commands::findTexts(document, {.text = "oak"});
    REQUIRE(found.size() == 2);
    CHECK(found[0].place == TextPlace::Attribute);
    CHECK(found[0].replaceable);
    CHECK(found[1].place == TextPlace::Block);
    CHECK_FALSE(found[1].replaceable);
    CHECK(found[1].area.min.x == Catch::Approx(1020));
    CHECK(count(document, {.text = "NAME"}) == 0); // no one sees the tag

    REQUIRE(replace(document, {.text = "oak"}, "Pine"));
    CHECK(count(document, {.text = "pine"}) == 1);
    CHECK(count(document, {.text = "oak"}) == 1);
}

TEST_CASE("Hidden layers are passed over and locked ones not changed", "[find]") {
    model::Document document;
    document.addEntity(text("Hall"));
    auto layer = document.layers().front();
    layer.locked = true;
    REQUIRE(document.updateLayer(layer));
    CHECK(count(document, {.text = "hall"}) == 1);
    CHECK_FALSE(replace(document, {.text = "hall"}, "x"));
    layer.visible = false;
    REQUIRE(document.updateLayer(layer));
    CHECK(count(document, {.text = "hall"}) == 0);
}
