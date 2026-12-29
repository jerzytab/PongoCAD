#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/commands/FindText.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>

namespace commands = pongocad::core::commands;
namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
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

TEST_CASE("Wildcards stand for characters", "[find]") {
    const auto places = [](std::string content, commands::TextQuery query) {
        model::Document document;
        document.addEntity(text(std::move(content)));
        query.wildcards = true;
        std::vector<std::string> out;
        for (const auto& match : commands::findTexts(document, query)) {
            out.push_back(match.content.substr(match.from, match.to - match.from));
        }
        return out;
    };
    using Places = std::vector<std::string>;
    CHECK(places("DN50, dn100 i PN6", {.text = "DN*"}) == Places{"DN50", "dn100"});
    CHECK(places("(DN2.5).", {.text = "DN*"}) == Places{"DN2.5"});
    CHECK(places("DN50 DN100 PN6", {.text = "DN##"}) == Places{"DN50", "DN10"});
    CHECK(places("DN50 DN100 PN6", {.text = "DN##", .wholeWords = true}) == Places{"DN50"});
    CHECK(places("P-1 P-ż P-", {.text = "P-?"}) == Places{"P-1", "P-ż"});
    CHECK(places("rura 50 i 100", {.text = "*0"}) == Places{"50", "100"});
    CHECK(places("od 5 do 7, od 8 do 9", {.text = "od * do #"}) == Places{"od 5 do 7", "od 8 do 9"});
    CHECK(places("od 5\ndo 7", {.text = "od*do"}).empty()); // two lines
    CHECK(places("a b", {.text = "**"}) == Places{"a", "b"});
    CHECK(places("Łazienka", {.text = "ł*k?"}) == Places{"Łazienka"});
    CHECK(places(std::string(3000, 'a'), {.text = "a*a*a*a*b"}).empty()); // in no time

    model::Document document;
    const auto id = document.addEntity(text("DN50 x 2*3"));
    CHECK(count(document, {.text = "2*3"}) == 1); // ordinary letters otherwise
    CHECK(count(document, {.text = "DN*"}) == 0);
    REQUIRE(replace(document, {.text = "DN##", .wildcards = true}, "DN*"));
    CHECK(contentOf(document, id) == "DN* x 2*3");
}

TEST_CASE("FIND can look only in some objects", "[find]") {
    model::Document document;
    const auto first = document.addEntity(text("oak"));
    const auto second = document.addEntity(text("oak and oak"));
    CHECK(count(document, {.text = "oak", .within = std::vector{second}}) == 2);
    CHECK(count(document, {.text = "oak", .within = std::vector<model::EntityId>{}}) == 0);
    REQUIRE(replace(document, {.text = "oak", .within = std::vector{second}}, "ash"));
    CHECK(contentOf(document, first) == "oak");
    CHECK(contentOf(document, second) == "ash and ash");
}
