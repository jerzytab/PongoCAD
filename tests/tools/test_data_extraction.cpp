// DATAEXTRACTION: lists of blocks, lengths and areas.

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/BlockParameters.hpp>
#include <pongocad/tools/DataExtraction.hpp>

#include <catch2/catch_test_macros.hpp>

#include <vector>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
using namespace pongocad::tools;
using Role = DataColumn::Role;

namespace {

std::vector<const model::Entity*> everything(const model::Document& document) {
    std::vector<const model::Entity*> out;
    for (const auto& entity : document.entities()) {
        out.push_back(&entity);
    }
    return out;
}

std::string text(const DataCell& cell) { return std::get<std::string>(cell); }
double number(const DataCell& cell) { return std::get<double>(cell); }

model::Document windows() {
    model::Entity frame;
    frame.geometry = geo::Polyline::makeRectangle({0, 0}, {100, 10});
    model::Entity tag;
    geo::Text letters;
    letters.content = "TYP";
    letters.attribute = geo::AttributeDefinition{.prompt = {}, .defaultValue = "O1"};
    tag.geometry = letters;
    const auto window = model::makeBlock("Okno", {}, {frame, tag});
    model::Entity inner;
    inner.geometry = model::Insert{.block = window};
    const auto wall = model::makeBlock("Sciana", {}, {inner});

    model::Document doc;
    const auto second = doc.addLayer("Pietro", model::ColorRgb{255, 0, 0});
    model::Insert insert{.block = window};
    doc.addEntity(insert);
    doc.addEntity(insert, second);
    model::setAttributeValue(insert, "TYP", "O2");
    doc.addEntity(insert);
    doc.addEntity(model::Insert{.block = wall});
    doc.addEntity(geo::Circle{{0, 0}, 5});
    return doc;
}

} // namespace

TEST_CASE("Blocks are counted by names and attributes", "[tools][data]") {
    const auto doc = windows();
    const auto sheet = extractData(doc, everything(doc), {});
    REQUIRE(sheet.columns == std::vector<DataColumn>{{Role::Block, ""}, {Role::Value, "TYP"}, {Role::Count, ""}});
    REQUIRE(sheet.rows.size() == 4);
    CHECK(text(sheet.rows[0][1]) == "O1");
    CHECK(number(sheet.rows[0][2]) == 2.0);
    CHECK(text(sheet.rows[1][1]) == "O2");
    CHECK(number(sheet.rows[1][2]) == 1.0);
    CHECK(text(sheet.rows[2][0]) == "Sciana"); // the window in it does not count
    CHECK(std::holds_alternative<std::monostate>(sheet.rows[2][1]));
    REQUIRE(sheet.total);
    CHECK(number(sheet.rows[3][2]) == 4.0);
    CHECK(std::holds_alternative<std::monostate>(sheet.rows[3][0]));

    const auto plain = extractData(doc, everything(doc), {.values = false, .total = false});
    REQUIRE(plain.rows.size() == 2);
    CHECK(number(plain.rows[0][1]) == 3.0);
    const auto layered = extractData(doc, everything(doc), {.layers = true, .values = false, .total = false});
    CHECK(layered.rows.size() == 3);
    CHECK(layered.columns[1].role == Role::Layer);
    CHECK(extractData(doc, {}, {}).rows.empty());
}

TEST_CASE("Blocks of other lengths are counted separately", "[tools][data]") {
    model::Entity frame;
    frame.geometry = geo::LineSegment{{0, 0}, {100, 0}};
    model::BlockTraits traits;
    traits.behavior.parameters = {{.name = "Szerokosc", .start = {0, 0}, .end = {100, 0}}};
    traits.behavior.parameters[0].actions = {{.frame = {{90, -10}, {110, 10}}}};
    const auto block = model::makeBlock("Okno", {}, {frame}, traits);
    model::Document doc;
    doc.addEntity(model::Insert{.block = block});
    doc.addEntity(model::Insert{.block = model::withLengths(block, {150})});
    doc.addEntity(model::Insert{.block = model::withLengths(block, {150})});
    const auto sheet = extractData(doc, everything(doc), {.total = false});
    REQUIRE(sheet.rows.size() == 2);
    CHECK(sheet.columns[1].name == "Szerokosc");
    CHECK(number(sheet.rows[0][1]) == 100.0);
    CHECK(number(sheet.rows[1][1]) == 150.0);
    CHECK(number(sheet.rows[1][2]) == 2.0);
}

TEST_CASE("Lengths and areas are added up by layers", "[tools][data]") {
    model::Document doc;
    const auto walls = doc.addLayer("Sciany", model::ColorRgb{255, 0, 0});
    doc.addEntity(geo::LineSegment{{0, 0}, {3000, 0}}, walls);
    doc.addEntity(geo::LineSegment{{0, 0}, {0, 1000}}, walls);
    doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {2000, 1000}), walls);
    doc.addEntity(geo::Text{}, walls);
    doc.addEntity(geo::ConstructionLine{{0, 0}, {1, 0}, false}, walls);
    DataOptions options{.kind = DataOptions::Kind::Quantities, .unit = 0.001};
    const auto sheet = extractData(doc, everything(doc), options);
    REQUIRE(sheet.rows.size() == 3);
    CHECK(text(sheet.rows[0][1]) == "Line");
    CHECK(number(sheet.rows[0][2]) == 2.0);
    CHECK(geo::isClose(number(sheet.rows[0][3]), 4.0));
    CHECK(std::holds_alternative<std::monostate>(sheet.rows[0][4]));
    CHECK(geo::isClose(number(sheet.rows[1][3]), 6.0));
    CHECK(geo::isClose(number(sheet.rows[1][4]), 2.0));
    CHECK(geo::isClose(number(sheet.rows[2][3]), 10.0));
    options.objects = false;
    const auto whole = extractData(doc, everything(doc), options);
    REQUIRE(whole.rows.size() == 1);
    CHECK_FALSE(whole.total); // of one row there is no need
    CHECK(number(whole.rows[0][1]) == 3.0);
}

TEST_CASE("Lists become tables and files", "[tools][data]") {
    CHECK(dataNumber(2.5, 2, ',') == "2,5");
    CHECK(dataNumber(100.0, 2, ',') == "100");
    CHECK(dataNumber(100.0, 0, ',') == "100");
    CHECK(dataNumber(-0.001, 2, '.') == "0");

    const DataTexts texts{{"Block", "TYP"}, {{"Okno; duze", "=1+1"}, {"a\"b", "-5,2"}, {"c", "-x"}}};
    CHECK(dataCsv(texts, ',') == "\xEF\xBB\xBF" "Block;TYP\r\n\"Okno; duze\";'=1+1\r\n\"a\"\"b\";-5,2\r\nc;'-x\r\n");
    CHECK(dataCsv(texts, '.').contains("a\"\"b\",\"-5,2\""));

    const auto table = dataTable(texts, "Lista", {}, 2.0);
    CHECK(table.isValid());
    CHECK(table.rows.size() == 5);
    CHECK(table.cell(0, 0) == "Lista");
    CHECK(table.cell(1, 1) == "TYP");
    const auto shown = table.shownCells();
    CHECK(shown[5] == " =1+1"); // not 2
    CHECK(table.columns[0] > table.columns[1]);
}

TEST_CASE("Data of objects are listed one object a row", "[tools][data]") {
    model::Document doc;
    doc.setDataSets({{"Plot", {{"Number", model::DataKind::Text, {}}, {"Size", model::DataKind::Number, {}}, {"Fenced", model::DataKind::Flag, {}}}}});
    const auto add = [&](model::ObjectData::Values values) {
        auto entity = *doc.findEntity(doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {2000, 1000})));
        model::ObjectData data;
        data.sets["Plot"] = std::move(values);
        entity.data = std::make_shared<const model::ObjectData>(std::move(data));
        doc.updateEntity(entity);
    };
    add({{"Number", "10"}, {"Size", "1.125"}});
    add({{"Number", "2/11"}, {"Size", "2"}, {"Fenced", "1"}});
    add({{"Number", "2/2"}});
    add({{"Number", "2/2"}});
    doc.addEntity(geo::Circle{{0, 0}, 5});
    DataOptions options{.kind = DataOptions::Kind::Data, .set = "Plot", .unit = 0.001};
    const auto sheet = extractData(doc, everything(doc), options);
    REQUIRE(sheet.columns == std::vector<DataColumn>{{Role::Value, "Number"}, {Role::Number, "Size"}, {Role::Flag, "Fenced"}});
    REQUIRE(sheet.rows.size() == 5);
    CHECK(text(sheet.rows[0][0]) == "2/2"); // the same ones are not put together
    CHECK(text(sheet.rows[1][0]) == "2/2");
    CHECK(std::holds_alternative<std::monostate>(sheet.rows[0][1]));
    CHECK(text(sheet.rows[0][2]) == "No");
    CHECK(text(sheet.rows[2][0]) == "2/11");
    CHECK(text(sheet.rows[2][2]) == "Yes");
    CHECK(text(sheet.rows[3][0]) == "10");
    REQUIRE(sheet.total);
    CHECK(number(sheet.rows[4][1]) == 3.125);

    options.measures = true;
    const auto measured = extractData(doc, everything(doc), options);
    REQUIRE(measured.columns.size() == 5);
    CHECK(geo::isClose(number(measured.rows[0][3]), 6.0));
    CHECK(geo::isClose(number(measured.rows[4][4]), 8.0));
    options.set = "Pipe";
    CHECK(extractData(doc, everything(doc), options).rows.empty());
}
