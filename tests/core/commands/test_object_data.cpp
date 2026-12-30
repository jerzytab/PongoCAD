// What the user tells about objects, and the sets of fields for it.

#include <pongocad/core/commands/Audit.hpp>
#include <pongocad/core/commands/Compare.hpp>
#include <pongocad/core/commands/DataCommands.hpp>
#include <pongocad/core/commands/Paste.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/tools/EntityProperties.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>

using namespace pongocad;
using namespace pongocad::core::commands;
namespace geo = core::geometry;
namespace model = core::model;
using model::DataKind;

namespace {

model::DataSet plot() {
    return {"Plot", {{"Number", DataKind::Text, {}}, {"Area", DataKind::Number, {}}, {"Bought", DataKind::Date, {}},
                     {"Use", DataKind::Choice, {"field", "house"}}, {"Fenced", DataKind::Flag, {}}}};
}

model::ObjectDataPtr told(model::ObjectData::Values values, const char* set = "Plot") {
    model::ObjectData data;
    data.sets.emplace(set, std::move(values));
    return std::make_shared<const model::ObjectData>(std::move(data));
}

void tell(model::Document& doc, model::EntityId id, model::ObjectDataPtr data) {
    auto entity = *doc.findEntity(id);
    entity.data = std::move(data);
    doc.updateEntity(entity);
}

/// Two circles and a block, all with data.
struct Drawing {
    model::Document doc;
    model::EntityId a{};
    model::EntityId b{};

    Drawing() {
        doc.setDataSets({plot()});
        a = doc.addEntity(geo::Circle{{0, 0}, 5.0});
        b = doc.addEntity(geo::Circle{{50, 0}, 5.0});
        tell(doc, a, told({{"Number", "12/3"}, {"Area", "450.5"}}));
        tell(doc, b, told({{"Number", "7"}}));
        model::Entity inside;
        inside.id = model::EntityId{1};
        inside.geometry = geo::Circle{{0, 0}, 1.0};
        inside.data = told({{"Number", "in"}});
        doc.defineBlock(model::makeBlock("Sign", {}, {inside}));
    }

    std::string value(model::EntityId id, const char* field, const char* set = "Plot") const {
        const auto& data = doc.findEntity(id)->data;
        return data ? std::string{data->value(set, field)} : std::string{};
    }
};

std::vector<EditedDataSet> asTheyAre(const model::Document& doc) {
    std::vector<EditedDataSet> out;
    for (const auto& set : doc.dataSets()) {
        auto& edited = out.emplace_back(set, set.name);
        std::ranges::transform(set.fields, std::back_inserter(edited.fieldsWere), [](const auto& f) { return std::optional{f.name}; });
    }
    return out;
}

} // namespace

TEST_CASE("Values of fields are checked and kept in one way", "[core][data]") {
    const auto set = plot();
    const auto value = [&](const char* field, const char* text) { return model::dataValueFrom(*set.find(field), text); };
    CHECK(value("Number", "  12\n3 ") == "12 3");
    CHECK(value("Area", "450,50") == "450.5");
    CHECK(value("Area", "-0") == "0");
    CHECK_FALSE(value("Area", "450 m2"));
    CHECK_FALSE(value("Area", "inf"));
    CHECK(value("Bought", "3.2.2026") == "2026-02-03");
    CHECK(value("Bought", "2024-02-29") == "2024-02-29");
    CHECK_FALSE(value("Bought", "2026-02-29"));
    CHECK_FALSE(value("Bought", "2026-02"));
    CHECK_FALSE(value("Bought", "yesterday"));
    CHECK(value("Use", "house") == "house");
    CHECK_FALSE(value("Use", "castle"));
    CHECK_FALSE(value("Fenced", "maybe"));
    for (const char* field : {"Number", "Area", "Bought", "Use", "Fenced"}) {
        CHECK(value(field, " ") == "");
    }
}

TEST_CASE("Wrong and repeated names of sets and fields are left out", "[core][data]") {
    model::Document doc;
    doc.setDataSets({{"A", {{"x"}, {"x"}, {""}, {"a\nb"}}}, {"A", {}}, {" B", {}}, {std::string(500, 'c'), {}}});
    REQUIRE(doc.dataSets().size() == 1);
    CHECK(doc.dataSets().front().fields.size() == 1);
}

TEST_CASE("Data follow the new names of sets and fields", "[core][data]") {
    Drawing d;
    auto sets = asTheyAre(d.doc);
    sets[0].now.name = "Parcel";
    sets[0].now.fields[0].name = "No";
    const auto change = changeDataSets(d.doc, sets);
    REQUIRE(change.command);
    CHECK(change.losing == 0);
    change.command->execute(d.doc);
    CHECK(d.doc.dataSets().front().name == "Parcel");
    CHECK(d.value(d.a, "No", "Parcel") == "12/3");
    CHECK(d.value(d.a, "Area", "Parcel") == "450.5");
    CHECK(d.doc.findBlock("Sign")->entities.front().data->value("Parcel", "No") == "in");
    change.command->undo(d.doc);
    CHECK(d.doc.dataSets().front() == plot());
    CHECK(d.value(d.a, "Number") == "12/3");
    CHECK(d.doc.findBlock("Sign")->entities.front().data->value("Plot", "Number") == "in");
}

TEST_CASE("Two fields can change names with each other", "[core][data]") {
    Drawing d;
    auto sets = asTheyAre(d.doc);
    std::swap(sets[0].now.fields[0].name, sets[0].now.fields[1].name);
    changeDataSets(d.doc, sets).command->execute(d.doc);
    CHECK(d.value(d.a, "Area") == "12/3");
    CHECK(d.value(d.a, "Number") == "450.5");
}

TEST_CASE("Values go with deleted fields and with kinds that cannot have them", "[core][data]") {
    Drawing d;
    auto sets = asTheyAre(d.doc);
    sets[0].now.fields[0].kind = DataKind::Number; // "7" stays, "12/3" and "in" do not
    auto change = changeDataSets(d.doc, sets);
    CHECK(change.losing == 2);
    change.command->execute(d.doc);
    CHECK(d.value(d.a, "Number").empty());
    CHECK(d.value(d.a, "Area") == "450.5");
    CHECK(d.value(d.b, "Number") == "7");
    change.command->undo(d.doc);

    change = changeDataSets(d.doc, {});
    CHECK(change.losing == 3);
    change.command->execute(d.doc);
    CHECK(d.doc.dataSets().empty());
    CHECK(d.doc.findEntity(d.a)->data == nullptr);
    change.command->undo(d.doc);
    CHECK(d.value(d.a, "Number") == "12/3");

    CHECK(changeDataSets(d.doc, asTheyAre(d.doc)).command == nullptr);
}

TEST_CASE("Pasted objects bring their data and sets", "[core][data][paste]") {
    Drawing d;
    const auto objects = std::make_shared<const model::Document>(copyOfObjects(d.doc, std::array{d.a}));
    model::Document other;
    SECTION("to a drawing without the set") {}
    SECTION("to one where the set has other fields") {
        other.setDataSets({{"Plot", {{"Number", DataKind::Number, {}}, {"Owner", DataKind::Text, {}}}}});
    }
    const auto before = other.dataSets();
    PasteCommand paste{objects, {10, 0}};
    paste.execute(other);
    const auto after = other.dataSets();
    REQUIRE(after.size() == 1);
    CHECK(after.front().find("Area")->kind == DataKind::Number);
    CHECK(after.front().find("Number") != nullptr);
    if (!before.empty()) {
        CHECK(after.front().find("Owner") != nullptr);
        CHECK(after.front().find("Number")->kind == DataKind::Number); // that of the drawing
    }
    CHECK(other.entities().front().data->value("Plot", "Number") == "12/3");
    paste.undo(other);
    CHECK(other.dataSets() == before);
    paste.execute(other);
    CHECK(other.dataSets() == after);
    CHECK(other.entities().front().data->value("Plot", "Number") == "12/3");
}

TEST_CASE("Comparing notices other data and takes them over", "[core][data][compare]") {
    Drawing d;
    auto later = d.doc;
    auto sets = later.dataSets();
    sets.push_back({"Owner", {{"Name"}}});
    later.setDataSets(sets);
    tell(later, d.b, told({{"Name", "Anna"}}, "Owner"));
    const auto comparison = compareDrawings(d.doc, later);
    REQUIRE(comparison.changes.size() == 1);
    CHECK(comparison.changes.front().data);
    CHECK_FALSE(comparison.changes.front().look);
    const auto command = takeOver(d.doc, comparison, comparison.changes);
    REQUIRE(command);
    command->execute(d.doc);
    CHECK(d.value(d.b, "Name", "Owner") == "Anna");
    CHECK(d.doc.dataSets() == sets);
    command->undo(d.doc);
    CHECK(d.value(d.b, "Number") == "7");
    CHECK(d.doc.dataSets().size() == 1);
}

TEST_CASE("Data are filled in for many objects at once", "[tools][data]") {
    Drawing d;
    const std::array both{d.a, d.b};
    const auto rowOf = [&](std::string_view label) {
        const auto sheet = tools::describeSelection(d.doc, both);
        const auto row = std::ranges::find_if(sheet.rows, [&](const auto& r) { return tools::isDataRow(r) && r.label == label; });
        REQUIRE(row != sheet.rows.end());
        return *row;
    };
    const auto set = [&](std::string_view label, const tools::PropertyValue& value) {
        auto command = tools::makePropertyChange(d.doc, both, rowOf(label).key, value);
        if (command) {
            command->execute(d.doc);
        }
        return command != nullptr;
    };
    CHECK_FALSE(rowOf("Number").value); // they differ
    CHECK(rowOf("Number").group == "Plot");
    CHECK(set("Number", std::string{"5"}));
    CHECK(std::get<std::string>(*rowOf("Number").value) == "5");
    CHECK(set("Area", std::string{"12,25"}));
    CHECK(d.value(d.b, "Area") == "12.25");
    CHECK_FALSE(set("Area", std::string{"much"}));
    CHECK(set("Fenced", true));
    CHECK(std::get<bool>(*rowOf("Fenced").value));
    CHECK(set("Use", std::string{"house"}));
    CHECK_FALSE(set("Use", std::string{"castle"}));
    CHECK(set("Area", std::string{}));
    CHECK(std::get<std::string>(*rowOf("Area").value).empty());
}

TEST_CASE("Sets are given to objects and taken away", "[tools][data]") {
    Drawing d;
    auto sets = d.doc.dataSets();
    sets.push_back({"Pipe", {{"Diameter", DataKind::Number, {}}}});
    d.doc.setDataSets(sets);
    const auto c = d.doc.addEntity(geo::Circle{{100, 0}, 5.0});
    const std::array both{d.a, c};
    const auto offered = [&](std::string_view key) {
        const auto rows = tools::dataSetRows(d.doc, both);
        const auto row = std::ranges::find(rows, key, &tools::PropertyRow::key);
        return row != rows.end() ? row->options : std::vector<std::string>{};
    };
    CHECK(offered(tools::kAddDataSetKey) == std::vector<std::string>{"Plot", "Pipe"});
    CHECK(offered(tools::kRemoveDataSetKey) == std::vector<std::string>{"Plot"});
    // Only one of them has it, so it is not shown.
    CHECK(std::ranges::none_of(tools::describeSelection(d.doc, both).rows, tools::isDataRow));

    const auto add = tools::makePropertyChange(d.doc, both, tools::kAddDataSetKey, std::string{"Plot"});
    REQUIRE(add);
    add->execute(d.doc);
    CHECK(d.value(d.a, "Number") == "12/3");
    CHECK(std::ranges::count_if(tools::describeSelection(d.doc, both).rows, tools::isDataRow) == 5);
    CHECK(offered(tools::kAddDataSetKey) == std::vector<std::string>{"Pipe"});
    CHECK_FALSE(tools::makePropertyChange(d.doc, both, tools::kAddDataSetKey, std::string{"Unknown"}));

    const auto remove = tools::makePropertyChange(d.doc, both, tools::kRemoveDataSetKey, std::string{"Plot"});
    REQUIRE(remove);
    remove->execute(d.doc);
    CHECK(d.doc.findEntity(d.a)->data == nullptr);
    CHECK(d.doc.findEntity(c)->data == nullptr);
}
