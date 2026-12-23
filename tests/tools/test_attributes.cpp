// Block attributes: defining them, asking for values, changing them later.

#include "fake_host.hpp"

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/tools/EntityProperties.hpp>
#include <microcad/tools/ToolInput.hpp>

#include <algorithm>
#include <array>

using namespace microcad::test;

namespace {

geo::Text attribute(const char* tag, const char* prompt, const char* value, geo::Vec2 at = {}) {
    geo::Text text{at, 2.5, {}, tag};
    text.attribute = geo::AttributeDefinition{prompt, value, false};
    return text;
}

model::Entity made(model::EntityGeometry geometry) {
    model::Entity entity;
    entity.geometry = std::move(geometry);
    entity.layerId = model::LayerId{1};
    return entity;
}

/// A room label: a circle, the number and the use of the room.
model::BlockPtr room() {
    return model::makeBlock("Pokój", {}, {
        made(geo::Circle{{0, 0}, 5}), made(attribute("NUMER", "Numer pomieszczenia", "")),
        made(attribute("FUNKCJA", "", "Biuro", {0, -4})),
    });
}

std::vector<std::string> textsOf(const model::Entity& insert) {
    std::vector<std::string> out;
    for (const auto& part : model::partsOf(insert)) {
        if (const auto* text = std::get_if<geo::Text>(&part.geometry)) {
            CHECK_FALSE(text->attribute.has_value());
            out.push_back(text->content);
        }
    }
    return out;
}

const PropertyRow* rowOf(const PropertySheet& sheet, std::string_view key) {
    const auto it = std::ranges::find(sheet.rows, key, &PropertyRow::key);
    return it != sheet.rows.end() ? &*it : nullptr;
}

using Texts = std::vector<std::string>;

} // namespace

TEST_CASE("An insert shows the values of its attributes", "[model][attribute]") {
    model::Insert insert{room(), {100, 0}, 2.0, 2.0, {}, {}};
    CHECK(textsOf(made(insert)) == Texts{"Biuro"}); // nothing to show for an empty value
    model::setAttributeValue(insert, "numer", "1.12");
    model::setAttributeValue(insert, "NUMER", "1.13");
    REQUIRE(insert.attributes.size() == 1);
    CHECK(textsOf(made(insert)) == Texts{"1.13", "Biuro"});

    const auto pieces = model::explodeEntity(made(insert));
    REQUIRE(pieces.size() == 3);
    const auto& number = geometryOf<geo::Text>(pieces[1]);
    CHECK(number.content == "1.13");
    CHECK_FALSE(number.attribute.has_value());
    CHECK(geo::isClose(number.height, 5.0));
    CHECK(geo::areClose(number.position, geo::Vec2{100, 0}));
}

TEST_CASE("A hidden attribute keeps its value out of sight", "[model][attribute]") {
    auto hidden = attribute("CENA", "", "15");
    hidden.attribute->hidden = true;
    const model::Insert insert{model::makeBlock("Śruba", {}, {made(hidden)}), {}, 1, 1, {}, {}};
    CHECK(textsOf(made(insert)).empty());
    CHECK(model::explodeEntity(made(insert)).empty());
    const auto all = model::attributeTextsOf(made(insert));
    REQUIRE(all.size() == 1);
    CHECK(geometryOf<geo::Text>(all[0]).content == "15");
}

TEST_CASE("Values of nested inserts belong to them", "[model][attribute]") {
    model::Insert inner{room(), {}, 1, 1, {}, {{"NUMER", "7"}}};
    const auto floor = model::makeBlock("Piętro", {}, {made(inner)});
    CHECK(model::attributesOf(*floor).empty());
    CHECK(textsOf(made(model::Insert{floor, {}, 1, 1, {}, {}})) == Texts{"7", "Biuro"});
}

TEST_CASE("DEFATR asks for the name, the question and the default value", "[tools][attribute]") {
    FakeHost host;
    auto tool = started(ToolKind::DefineAttribute, host);
    REQUIRE(tool->wantsText());
    tool->onText(host, "Nr pokoju");
    CHECK(host.doc.entityCount() == 0);
    tool->onText(host, "NUMER");
    tool->onText(host, "Numer pomieszczenia");
    tool->onText(host, ""); // no default
    REQUIRE_FALSE(tool->wantsText());
    REQUIRE(applyTypedInput(*tool, host, "S", {}));
    REQUIRE(applyTypedInput(*tool, host, "U", {}));
    tool->onPoint(host, {10, 20});
    REQUIRE(tool->onNumber(host, 5.0, {}));
    tool->finish(host); // rotation <0>
    REQUIRE(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 1);
    const auto& text = geometryOf<geo::Text>(host.doc.entities()[0]);
    CHECK(text.content == "NUMER");
    CHECK(text.alignH == geo::TextAlignH::Center);
    CHECK(geo::isClose(text.height, 5.0));
    REQUIRE(text.attribute.has_value());
    CHECK(text.attribute->prompt == "Numer pomieszczenia");
    CHECK(text.attribute->defaultValue.empty());
    CHECK(text.attribute->hidden);
}

TEST_CASE("DEFATR ends on Enter without a name", "[tools][attribute]") {
    FakeHost host;
    auto tool = started(ToolKind::DefineAttribute, host);
    tool->finish(host);
    CHECK(tool->isFinished());
    CHECK(host.doc.entityCount() == 0);
}

TEST_CASE("TEKST knows nothing of the attribute option", "[tools][attribute]") {
    FakeHost host;
    auto tool = started(ToolKind::TextSingle, host);
    CHECK_FALSE(tool->onKeyword(host, "I"));
}

TEST_CASE("WSTAW asks for every value and adds the insert after the last", "[tools][attribute]") {
    FakeHost host;
    REQUIRE(host.doc.defineBlock(room()));
    host.toolSettings.insertBlock = "Pokój";
    auto tool = started(ToolKind::InsertBlock, host);
    tool->onPoint(host, {50, 0});
    REQUIRE(tool->wantsText());
    CHECK(host.prompts.back() == "WSTAW Numer pomieszczenia <brak>:");
    CHECK(host.doc.entityCount() == 0);
    tool->onTextChanged("2.0");
    const auto preview = tool->preview(host.doc, {}, {});
    REQUIRE(preview.shapes.size() == 1);
    CHECK(std::get<model::Insert>(preview.shapes[0].geometry).attributes.at(0).value == "2.0");
    tool->onText(host, " 2.05 ");
    CHECK(host.prompts.back() == "WSTAW FUNKCJA <Biuro>:"); // no question: the name
    SECTION("Enter takes the default") {
        tool->onText(host, "");
        CHECK(textsOf(host.doc.entities().back()) == Texts{"2.05", "Biuro"});
    }
    SECTION("Enter elsewhere keeps the typed value") {
        tool->onTextChanged("Magazyn");
        tool->finish(host);
        CHECK(textsOf(host.doc.entities().back()) == Texts{"2.05", "Magazyn"});
    }
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 1);
    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 0);
}

TEST_CASE("Values are changed in the properties, per insert", "[tools][attribute][properties]") {
    FakeHost host;
    REQUIRE(host.doc.defineBlock(room()));
    const auto block = host.doc.findBlock("Pokój");
    const auto first = host.doc.addEntity(model::Insert{block, {}, 1, 1, {}, {{"NUMER", "1"}}});
    const auto second = host.doc.addEntity(model::Insert{block, {20, 0}, 1, 1, {}, {{"NUMER", "2"}}});
    const std::array both{first, second};

    const auto sheet = describeSelection(host.doc, both);
    const auto* number = rowOf(sheet, "attribute:NUMER");
    const auto* use = rowOf(sheet, "attribute:FUNKCJA");
    REQUIRE(number != nullptr);
    REQUIRE(use != nullptr);
    CHECK_FALSE(number->value.has_value()); // they differ
    CHECK(std::get<std::string>(use->value.value()) == "Biuro");

    CHECK(makePropertyChange(host.doc, both, "attribute:FUNKCJA", std::string{"Biuro"}) == nullptr);
    CHECK(makePropertyChange(host.doc, both, "attribute:BRAK", std::string{"x"}) == nullptr);
    auto change = makePropertyChange(host.doc, std::array{second}, "attribute:NUMER", std::string{"2a"});
    REQUIRE(change != nullptr);
    host.undo.executeAndPush(std::move(change), host.doc);
    CHECK(textsOf(*host.doc.findEntity(first)) == Texts{"1", "Biuro"});
    CHECK(textsOf(*host.doc.findEntity(second)) == Texts{"2a", "Biuro"});
    host.undo.undo(host.doc);
    CHECK(textsOf(*host.doc.findEntity(second)) == Texts{"2", "Biuro"});
}

TEST_CASE("A definition is edited in the properties", "[tools][attribute][properties]") {
    FakeHost host;
    const std::array id{host.doc.addEntity(attribute("NUMER", "Numer?", "1"))};
    const auto sheet = describeSelection(host.doc, id);
    CHECK(sheet.title == "Atrybut bloku");
    CHECK(std::get<std::string>(rowOf(sheet, "attribute_prompt")->value.value()) == "Numer?");
    CHECK(rowOf(sheet, "attribute_hidden") != nullptr);

    CHECK(makePropertyChange(host.doc, id, "content", std::string{"DWA SŁOWA"}) == nullptr);
    for (const auto& [key, value] : std::initializer_list<std::pair<const char*, PropertyValue>>{
             {"content", std::string{"NR"}}, {"attribute_default", std::string{}}, {"attribute_hidden", true}
         }) {
        auto change = makePropertyChange(host.doc, id, key, value);
        REQUIRE(change != nullptr);
        host.undo.executeAndPush(std::move(change), host.doc);
    }
    const auto& text = geometryOf<geo::Text>(host.doc.entities()[0]);
    CHECK(text.content == "NR");
    CHECK(text.attribute == geo::AttributeDefinition{"Numer?", "", true});

    const std::array plain{host.doc.addEntity(geo::Text{{}, 2.5, {}, "zwykły"})};
    CHECK(rowOf(describeSelection(host.doc, plain), "attribute_prompt") == nullptr);
    CHECK(makePropertyChange(host.doc, plain, "attribute_default", std::string{"x"}) == nullptr);
}
