// Attributes of blocks: the manager and changes in many inserts; descriptions.

#include <pongocad/core/commands/BlockAttributes.hpp>
#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Document.hpp>

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>

using namespace pongocad::core;
using namespace pongocad::core::commands;

namespace {

model::Entity attribute(std::string tag, std::string value, double y) {
    geometry::Text text;
    text.position = {0, y};
    text.setContent(std::move(tag));
    text.attribute = geometry::AttributeDefinition{"", std::move(value), false};
    model::Entity out;
    out.geometry = std::move(text);
    return out;
}

/// A door with a number and a kind, inserted twice.
struct Drawing {
    model::Document doc;
    UndoStack undo;
    model::EntityId first{};
    model::EntityId second{};

    Drawing() {
        model::Entity line;
        line.geometry = geometry::LineSegment{{0, 0}, {90, 0}};
        doc.defineBlock(model::makeBlock("Drzwi", {}, {attribute("NUMER", "D0", 10), line, attribute("RODZAJ", "zwykłe", 20)}));
        first = add("D1");
        second = add("D2");
    }
    model::EntityId add(std::string number) {
        model::Insert insert{doc.findBlock("Drzwi")};
        model::setAttributeValue(insert, "NUMER", std::move(number));
        return doc.addEntity(insert);
    }
    [[nodiscard]] std::string value(model::EntityId id, std::size_t place) const {
        const auto& insert = std::get<model::Insert>(doc.findEntity(id)->geometry);
        return model::attributeValue(insert, *model::attributesOf(*insert.block).at(place));
    }
    [[nodiscard]] std::vector<AttributeRow> rows() const { return attributeRows(*doc.findBlock("Drzwi")); }
};

} // namespace

TEST_CASE("Values stay when attributes get other tags and another order", "[commands][attributes]") {
    Drawing d;
    auto rows = d.rows();
    REQUIRE(rows.size() == 2);
    rows[0].tag = "NR";
    rows[0].definition.prompt = "Numer drzwi";
    rows[1].definition.hidden = true;
    std::swap(rows[0], rows[1]);
    auto change = changeAttributes(d.doc, "Drzwi", rows);
    REQUIRE(change);
    d.undo.executeAndPush(std::move(*change), d.doc);

    const auto now = d.rows();
    REQUIRE(now.size() == 2);
    CHECK(now[0].tag == "RODZAJ");
    CHECK(now[0].definition.hidden);
    CHECK(now[1].tag == "NR");
    CHECK(now[1].definition.prompt == "Numer drzwi");
    CHECK(d.value(d.first, 1) == "D1");
    CHECK(d.value(d.second, 1) == "D2");
    CHECK(d.doc.findBlock("Drzwi")->entities.size() == 3);

    d.undo.undo(d.doc);
    CHECK(d.rows()[0].tag == "NUMER");
    CHECK(d.value(d.first, 0) == "D1");
    d.undo.redo(d.doc);
    CHECK(d.value(d.first, 1) == "D1");
}

TEST_CASE("Two attributes can trade their tags", "[commands][attributes]") {
    Drawing d;
    auto rows = d.rows();
    std::swap(rows[0].tag, rows[1].tag);
    auto change = changeAttributes(d.doc, "Drzwi", rows);
    REQUIRE(change);
    d.undo.executeAndPush(std::move(*change), d.doc);
    CHECK(d.value(d.first, 0) == "D1"); // of the same text, now called RODZAJ
    CHECK(d.rows()[0].tag == "RODZAJ");
}

TEST_CASE("New tags reach inserts within other blocks", "[commands][attributes]") {
    Drawing d;
    const auto inner = *d.doc.findEntity(d.first);
    d.doc.defineBlock(model::makeBlock("Ściana", {}, {inner}));
    auto rows = d.rows();
    rows[0].tag = "NR";
    auto change = changeAttributes(d.doc, "Drzwi", rows);
    REQUIRE(change);
    d.undo.executeAndPush(std::move(*change), d.doc);
    const auto wall = d.doc.findBlock("Ściana"); // the entities belong to it
    const auto& nested = std::get<model::Insert>(wall->entities.front().geometry);
    CHECK(model::attributeValue(nested, *model::attributesOf(*nested.block).front()) == "D1");
}

TEST_CASE("An attribute can be removed; wrong tags are refused", "[commands][attributes]") {
    Drawing d;
    auto rows = d.rows();
    rows[1].tag = "numer";
    CHECK_FALSE(changeAttributes(d.doc, "Drzwi", rows));
    rows[1].tag = "dwa słowa";
    CHECK_FALSE(changeAttributes(d.doc, "Drzwi", rows));
    CHECK_FALSE(changeAttributes(d.doc, "Okno", d.rows()));
    rows.pop_back();
    auto change = changeAttributes(d.doc, "Drzwi", rows);
    REQUIRE(change);
    d.undo.executeAndPush(std::move(*change), d.doc);
    CHECK(d.rows().size() == 1);
    CHECK(d.doc.findBlock("Drzwi")->entities.size() == 2);
}

TEST_CASE("ATTEDIT replaces a part of many values", "[commands][attributes]") {
    Drawing d;
    CHECK(replaceAttributes(d.doc, {"", "", "D", "DW-"}).values == 2);
    CHECK(replaceAttributes(d.doc, {"Okno", "", "D", "DW-"}).values == 0);
    CHECK(replaceAttributes(d.doc, {"Drzwi", "RODZAJ", "", "ppoż."}).values == 2);
    CHECK(replaceAttributes(d.doc, {"", "", "nie ma", "x"}).change == nullptr);
    auto what = AttributeReplacement{"Drzwi", "numer", "D", "DW-"};
    what.among = {d.second};
    auto done = replaceAttributes(d.doc, what);
    REQUIRE(done.values == 1);
    d.undo.executeAndPush(std::move(done.change), d.doc);
    CHECK(d.value(d.first, 0) == "D1");
    CHECK(d.value(d.second, 0) == "DW-2");
}

TEST_CASE("BLOCKDESC changes only the description", "[commands][attributes]") {
    Drawing d;
    CHECK(describeBlock(d.doc, "Okno", "x") == nullptr);
    d.undo.executeAndPush(describeBlock(d.doc, "Drzwi", "Drzwi jednoskrzydłowe"), d.doc);
    CHECK(d.doc.findBlock("Drzwi")->traits.description == "Drzwi jednoskrzydłowe");
    CHECK(d.value(d.first, 0) == "D1");
    d.undo.undo(d.doc);
    CHECK(d.doc.findBlock("Drzwi")->traits.description.empty());
}
