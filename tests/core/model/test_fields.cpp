// Fields: parts of texts and cells of tables that tell about the drawing.

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/commands/DataCommands.hpp>
#include <pongocad/core/commands/Paste.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Fields.hpp>
#include <pongocad/core/model/ObjectData.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <memory>

namespace {

namespace commands = pongocad::core::commands;
namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
using Kind = geo::TextFieldKind;
using Value = geo::TextObjectValue;

/// "Area: <field> m2"
geo::Text about(const geo::TextField& field, const std::string& letters = "?") {
    geo::Text text;
    text.content = "Area: " + letters + " m2";
    geo::TextFormat format;
    format.field = field;
    text.setRuns({{6, 6 + letters.size(), std::move(format)}});
    return text;
}

geo::TextField areaOf(model::EntityId id, int decimals = 2) {
    geo::TextField field{Kind::Object};
    field.object = id.value;
    field.decimals = decimals;
    return field;
}

struct Desk {
    model::Document doc;
    commands::UndoStack undo;

    model::EntityId add(model::EntityGeometry geometry) {
        undo.executeAndPush(std::make_unique<commands::AddEntityCommand>(std::move(geometry), "ADD"), doc);
        return doc.entities().back().id;
    }
    void change(model::EntityId id, model::EntityGeometry geometry) {
        auto after = *doc.findEntity(id);
        after.geometry = std::move(geometry);
        undo.executeAndPush(
            std::make_unique<commands::ModifyEntitiesCommand>(std::vector{*doc.findEntity(id)}, std::vector{after}, "CHANGE"), doc
        );
    }
    [[nodiscard]] const geo::Text& text(model::EntityId id) const { return std::get<geo::Text>(doc.findEntity(id)->geometry); }
};

const geo::Polyline kSquare = [] {
    geo::Polyline out;
    for (const auto& p : {geo::Vec2{0, 0}, {10, 0}, {10, 10}, {0, 10}}) {
        out.vertices.emplace_back(p);
    }
    out.closed = true;
    return out;
}();

geo::Polyline scaled(double factor) {
    auto out = kSquare;
    for (auto& v : out.vertices) {
        v.position = v.position * factor;
    }
    return out;
}

} // namespace

TEST_CASE("A field keeps its letters together", "[field][text]") {
    auto text = about(areaOf({7}), "12.00");
    CHECK(text.writeFields([](const auto&) { return "1234.50"; }));
    CHECK(text.content == "Area: 1234.50 m2");
    REQUIRE(text.runs.size() == 1);
    CHECK(text.runs[0].from == 6);
    CHECK(text.runs[0].to == 13);
    CHECK_FALSE(text.writeFields([](const auto&) { return std::nullopt; }));

    SECTION("letters around it change") {
        text.setContent("The area: 1234.50 m2");
        REQUIRE(text.runs.size() == 1);
        CHECK(text.content.substr(text.runs[0].from, text.runs[0].to - text.runs[0].from) == "1234.50");
        CHECK(text.runs[0].format.field);
    }
    SECTION("letters right after it are not a part of it") {
        text.setContent("Area: 1234.50X m2");
        REQUIRE(text.runs.size() == 1);
        CHECK(text.runs[0].to == 13);
    }
    SECTION("a changed value is plain text") {
        text.setContent("Area: 1299.50 m2");
        CHECK_FALSE(model::hasFields(text));
    }
    SECTION("equal neighbours stay two fields") {
        geo::TextFormat format;
        format.field = geo::TextField{Kind::Title};
        text.content = "abab";
        text.setRuns({{0, 2, format}, {2, 4, format}});
        CHECK(text.runs.size() == 2);
    }
}

TEST_CASE("Dates and names of files", "[field]") {
    const model::FieldTime time{2026, 3, 7, 9, 5};
    CHECK(model::formatTime(time, "dd.MM.yyyy HH:mm") == "07.03.2026 09:05");
    CHECK(model::formatTime(time, "d/M/yy H") == "7/3/26 9");

    const model::Document doc;
    model::FieldFacts facts;
    facts.now = time;
    geo::TextField file{Kind::FileName};
    const auto shown = [&](const geo::TextField& field) { return model::fieldValue(doc, model::SpaceId::model(), field, &facts); };
    CHECK(shown(file) == "----");
    facts.file = "C:\\Projects\\House 1.2.pongo";
    CHECK(shown(file) == "House 1.2.pongo");
    file.extension = false;
    CHECK(shown(file) == "House 1.2");
    file.kind = Kind::FilePath;
    CHECK(shown(file) == "C:\\Projects\\House 1.2");

    geo::TextField saved{Kind::SaveDate, "yyyy-MM-dd"};
    CHECK_FALSE(shown(saved)); // only when it is saved
    facts.saving = true;
    CHECK(shown(saved) == "2026-03-07");
    CHECK_FALSE(model::fieldValue(doc, model::SpaceId::model(), saved, nullptr));
}

TEST_CASE("A field follows its object", "[field][undo]") {
    Desk desk;
    const auto square = desk.add(kSquare);
    const auto text = desk.add(about(areaOf(square)));
    CHECK(desk.text(text).content == "Area: 100.00 m2"); // written at once

    desk.change(square, scaled(2.0));
    CHECK(desk.text(text).content == "Area: 400.00 m2");
    desk.undo.undo(desk.doc);
    CHECK(desk.text(text).content == "Area: 100.00 m2"); // one step
    desk.undo.redo(desk.doc);
    CHECK(desk.text(text).content == "Area: 400.00 m2");

    desk.undo.executeAndPush(std::make_unique<commands::RemoveEntitiesCommand>(std::vector{square}, "ERASE"), desk.doc);
    CHECK(desk.text(text).content == "Area: #### m2");
    desk.undo.undo(desk.doc);
    CHECK(desk.text(text).content == "Area: 400.00 m2");

    auto metres = areaOf(square, 4);
    metres.factor = 0.01;
    const auto other = desk.add(about(metres));
    CHECK(desk.text(other).content == "Area: 4.0000 m2");
    metres.value = Value::Radius; // a square has none
    CHECK(model::fieldValue(desk.doc, model::SpaceId::model(), metres, nullptr) == "####");
    CHECK_FALSE(model::hasFieldValue(kSquare, Value::Radius));
    CHECK(model::hasFieldValue(geo::Circle{{}, 2.0}, Value::Radius));
}

TEST_CASE("A field tells the title and the sheet", "[field]") {
    Desk desk;
    const auto text = desk.add(about(geo::TextField{Kind::Title}));
    CHECK(desk.text(text).content == "Area: ---- m2");
    desk.undo.executeAndPush(std::make_unique<commands::SetProjectCommand>(model::ProjectSettings{.title = "House"}), desk.doc);
    CHECK(desk.text(text).content == "Area: House m2");

    auto layout = desk.doc.makeLayout();
    layout.name = "Ground floor";
    desk.undo.executeAndPush(commands::addLayout(desk.doc, layout), desk.doc);
    const auto sheet = desk.doc.layouts().front().id;
    CHECK(model::fieldValue(desk.doc, sheet, {Kind::SheetName}, nullptr) == "Ground floor");
    CHECK(model::fieldValue(desk.doc, sheet, {Kind::SheetNumber}, nullptr) == "1");
    CHECK(model::fieldValue(desk.doc, sheet, {Kind::SheetCount}, nullptr) == "1");
    CHECK(model::fieldValue(desk.doc, model::SpaceId::model(), {Kind::SheetName}, nullptr) == "----");
}

TEST_CASE("Copies of a field tell about the copies", "[field][copy]") {
    Desk desk;
    const auto square = desk.add(kSquare);
    const auto text = desk.add(about(areaOf(square)));
    using Spec = commands::AddEntitiesCommand::NewEntitySpec;
    const auto copyOf = [&](model::EntityId id) { return Spec::like(*desk.doc.findEntity(id), desk.doc.findEntity(id)->geometry); };
    const auto fieldOf = [&](model::EntityId id) { return model::EntityId{desk.text(id).runs.at(0).format.field->object}; };

    SECTION("twice at once") {
        auto command = std::make_unique<commands::AddEntitiesCommand>(
            std::vector{copyOf(square), copyOf(text), copyOf(square), copyOf(text)}, "COPY"
        );
        const auto* made = command.get();
        desk.undo.executeAndPush(std::move(command), desk.doc);
        const auto& copies = made->createdEntities();
        REQUIRE(copies.size() == 4);
        CHECK(fieldOf(copies[1].id) == copies[0].id);
        CHECK(fieldOf(copies[3].id) == copies[2].id);
        desk.change(copies[2].id, scaled(3.0));
        CHECK(desk.text(copies[3].id).content == "Area: 900.00 m2");
        CHECK(desk.text(copies[1].id).content == "Area: 100.00 m2");
    }
    SECTION("the text alone") {
        desk.undo.executeAndPush(std::make_unique<commands::AddEntitiesCommand>(std::vector{copyOf(text)}, "COPY"), desk.doc);
        CHECK(fieldOf(desk.doc.entities().back().id) == square);
    }
    SECTION("through the clipboard") {
        const auto both = std::make_shared<const model::Document>(commands::copyOfObjects(desk.doc, std::array{square, text}));
        Desk other;
        other.add(geo::Circle{{}, 1.0}); // so that the ids differ
        other.undo.executeAndPush(std::make_unique<commands::PasteCommand>(both, geo::Vec2{5, 5}, "PASTE"), other.doc);
        const auto pasted = other.doc.entities().back().id;
        const model::EntityId object{other.text(pasted).runs.at(0).format.field->object};
        other.change(object, scaled(2.0));
        CHECK(other.text(pasted).content == "Area: 400.00 m2");

        const auto alone = commands::copyOfObjects(desk.doc, std::array{text});
        CHECK_FALSE(model::hasFields(alone.entities().front().geometry));
        CHECK(std::get<geo::Text>(alone.entities().front().geometry).content == "Area: 100.00 m2");
    }
    SECTION("in a block they are letters") {
        const auto block = model::makeBlock("B", {}, {*desk.doc.findEntity(square), *desk.doc.findEntity(text)});
        CHECK_FALSE(model::hasFields(block->entities.back().geometry));
    }
}

TEST_CASE("Cells of a table can be fields", "[field][table]") {
    auto table = geo::Table::make(2, 3, 30.0, 8.0);
    table.title = true;
    table.cell(0, 0) = "T";
    table.setField(0, 0, geo::TextField{Kind::Title});
    table.cell(1, 1) = "1";
    table.setField(1, 1, geo::TextField{Kind::Author});

    SECTION("rows and columns come and go") {
        table.insertColumn(0);
        table.insertRow(1);
        CHECK(table.cell(0, 0) == "T");
        CHECK(table.fieldAt(0, 0) != nullptr);
        REQUIRE(table.fieldAt(2, 2) != nullptr);
        CHECK(table.cell(2, 2) == "1");
        table.removeColumn(0);
        REQUIRE(table.fieldAt(0, 0) != nullptr);
        CHECK(table.fieldAt(0, 0)->kind == Kind::Title);
        table.removeRow(2);
        CHECK(table.fields.size() == 1);
    }
    SECTION("merging") {
        table.merge({1, 0, 1, 2}); // nothing else there
        REQUIRE(table.fieldAt(1, 0) != nullptr);
        CHECK(table.fieldAt(1, 1) == nullptr);
        table.cell(2, 0) = "x";
        table.merge({1, 0, 2, 2}); // with other letters
        CHECK(table.fieldAt(1, 0) == nullptr);
        CHECK(table.cell(1, 0) == "1\nx");
    }
    SECTION("a formula counts with it") {
        Desk desk;
        const auto square = desk.add(kSquare);
        table.setField(1, 1, areaOf(square));
        table.cell(2, 1) = "=B2*2";
        const auto id = desk.add(table);
        desk.change(square, scaled(2.0));
        const auto& now = std::get<geo::Table>(desk.doc.findEntity(id)->geometry);
        CHECK(now.cell(1, 1) == "400,00"); // the separator of the table
        CHECK(now.shownCells()[5] == "800");
    }
}

TEST_CASE("Fields tell what is in the data of an object", "[field][data]") {
    Desk desk;
    desk.doc.setDataSets({{"Plot", {{"Number", model::DataKind::Text, {}}, {"Size", model::DataKind::Number, {}},
                                    {"Bought", model::DataKind::Date, {}}, {"Fenced", model::DataKind::Flag, {}}}}});
    const auto id = desk.add(kSquare);
    geo::TextField field{Kind::Object};
    field.object = id.value;
    field.value = Value::Data;
    field.dataSet = "Plot";
    const auto shown = [&](const char* name) {
        field.dataField = name;
        return model::fieldValue(desk.doc, desk.doc.currentSpace(), field, nullptr).value_or("none");
    };
    CHECK(shown("Number") == model::kLostField); // the object does not have the set
    const auto tell = [&](model::ObjectData::Values values) {
        const std::array ids{id};
        desk.undo.executeAndPush(
            commands::changeObjectData(desk.doc, ids, [&](model::ObjectData& data) { data.sets["Plot"] = values; }), desk.doc
        );
    };
    tell({});
    CHECK(shown("Number") == model::kEmptyField);
    CHECK(shown("Owner") == model::kLostField);

    field.dataField = "Number";
    const auto text = desk.add(about(field));
    tell({{"Number", "12/3.5"}, {"Size", "450.5"}, {"Bought", "2026-12-30"}, {"Fenced", "1"}});
    CHECK(desk.text(text).content == "Area: 12/3.5 m2"); // at once
    CHECK(shown("Size") == "450.5");
    CHECK(shown("Bought") == "2026-12-30");
    CHECK(shown("Fenced") != model::kLostField);
    field.format = "d.MM.yyyy";
    CHECK(shown("Bought") == "30.12.2026");
    field.decimals = 2;
    CHECK(shown("Size") == "450.50");

    geo::Table table;
    table.style.decimalSeparator = ',';
    CHECK(model::cellFieldValue(desk.doc, desk.doc.currentSpace(), table, field, nullptr) == "450,50");
    field.dataField = "Number";
    CHECK(model::cellFieldValue(desk.doc, desk.doc.currentSpace(), table, field, nullptr) == "12/3.5"); // not a number

    // The field goes with the new names, and undo brings the old ones back.
    auto sets = desk.doc.dataSets();
    sets[0].name = "Parcel";
    sets[0].fields[0].name = "No";
    const std::vector<commands::EditedDataSet> edited{{sets[0], "Plot", {"Number", "Size", "Bought", "Fenced"}}};
    desk.undo.executeAndPush(commands::changeDataSets(desk.doc, edited).command, desk.doc);
    CHECK(desk.text(text).content == "Area: 12/3.5 m2");
    CHECK(desk.text(text).runs[0].format.field->dataSet == "Parcel");
    CHECK(desk.text(text).runs[0].format.field->dataField == "No");
    desk.undo.undo(desk.doc);
    CHECK(desk.text(text).runs[0].format.field->dataSet == "Plot");
}
