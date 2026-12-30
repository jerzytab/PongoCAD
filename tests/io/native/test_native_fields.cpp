// Fields of texts and tables in .pongo and .dxf files.

#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/model/Fields.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <variant>

namespace {

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
using Kind = geo::TextFieldKind;

geo::Text about(const geo::TextField& field) {
    geo::Text text;
    text.content = "R = 2.500 m";
    geo::TextFormat format;
    format.field = field;
    format.bold = true;
    text.setRuns({{4, 9, std::move(format)}});
    return text;
}

} // namespace

TEST_CASE("Fields are kept in the file", "[field][native]") {
    namespace native = pongocad::io::native;
    model::Document doc;
    const auto circle = doc.addEntity(geo::Circle{{}, 2500.0});
    const auto plain = native::serialize(doc);
    CHECK(plain.find("48,") == std::string::npos); // older programs open it

    geo::TextField radius{Kind::Object};
    radius.object = circle.value;
    radius.value = geo::TextObjectValue::Radius;
    radius.decimals = 3;
    radius.factor = 0.001;
    const auto text = doc.addEntity(about(radius));
    const auto dated = doc.addEntity(about(geo::TextField{Kind::Date, "MM.yyyy"}));
    auto table = geo::Table::make(2, 2, 30.0, 8.0);
    table.setField(1, 1, geo::TextField{Kind::FileName, {}, false});
    const auto cells = doc.addEntity(table);

    auto written = native::serialize(doc);
    const auto back = native::deserialize(written);
    REQUIRE(back);
    for (const auto id : {text, dated}) {
        const auto& before = std::get<geo::Text>(doc.findEntity(id)->geometry);
        const auto& read = std::get<geo::Text>(back->findEntity(id)->geometry);
        CHECK(read.content == before.content);
        CHECK(read.runs == before.runs);
    }
    CHECK(std::get<geo::Table>(back->findEntity(cells)->geometry).fields == table.fields);
    CHECK(model::textsWithNewFields(*back).empty());

    written.replace(written.find("\"radius\""), 8, "\"weight\"");
    CHECK_FALSE(native::deserialize(written));
}

TEST_CASE("DXF gets the letters of fields", "[field][dxf]") {
    namespace dxf = pongocad::io::dxf;
    model::Document doc;
    doc.addEntity(about(geo::TextField{Kind::Title}));
    auto table = geo::Table::make(2, 2, 30.0, 8.0);
    table.cell(0, 0) = "House";
    table.setField(0, 0, geo::TextField{Kind::Title});
    doc.addEntity(table);
    const auto path = std::filesystem::temp_directory_path() / "pongocad_test_fields.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto back = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(back.has_value());
    REQUIRE(back->document.entityCount() == 2);
    int seen = 0;
    for (const auto& entity : back->document.entities()) {
        CHECK_FALSE(model::hasFields(entity.geometry));
        if (const auto* text = std::get_if<geo::Text>(&entity.geometry)) {
            CHECK(text->content == "R = 2.500 m");
            ++seen;
        } else if (const auto* read = std::get_if<geo::Table>(&entity.geometry)) {
            CHECK(read->cell(0, 0) == "House");
            ++seen;
        }
    }
    CHECK(seen == 2);
}

TEST_CASE("Fields of the data of an object are kept in the file", "[field][native][data]") {
    model::Document doc;
    doc.setDataSets({{"Działka", {{"Numer", model::DataKind::Text, {}}}}});
    geo::TextField field{geo::TextFieldKind::Object};
    field.object = doc.addEntity(geo::Circle{{0, 0}, 5.0}).value;
    field.value = geo::TextObjectValue::Data;
    field.dataSet = "Działka";
    field.dataField = "Numer";
    geo::Text text;
    text.content = "12";
    geo::TextFormat format;
    format.field = field;
    text.setRuns({{0, 2, std::move(format)}});
    const auto id = doc.addEntity(text);
    const auto written = pongocad::io::native::serialize(doc);
    CHECK(written.contains("\"schema_version\": 64"));
    const auto read = pongocad::io::native::deserialize(written);
    REQUIRE(read);
    CHECK(std::get<geo::Text>(read->findEntity(id)->geometry).runs.at(0).format.field == field);
}
