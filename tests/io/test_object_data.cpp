// What the user tells about objects, in both formats.

#include <pongocad/core/geometry/Dimension.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Table.hpp>
#include <pongocad/core/geometry/Text.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/io/dxf/IDxfWriter.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>

namespace dxf = pongocad::io::dxf;
namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace native = pongocad::io::native;

namespace {

/// Longer than one text of extended data, with a letter of two bytes where it is cut.
std::string longText() {
    std::string out(249, 'a');
    for (int i = 0; i < 200; ++i) {
        out += "ż ";
    }
    return out + "end";
}

model::ObjectDataPtr dataOf(const std::string& number) {
    model::ObjectData data;
    data.sets["Działka"] = {{"Numer", number}, {"Uwagi", longText()}, {"Data zakupu", "2026-12-30"}};
    data.sets["Puste"];
    return std::make_shared<const model::ObjectData>(std::move(data));
}

std::vector<model::DataSet> sets() {
    return {
        {"Puste", {{"Coś", model::DataKind::Flag, {}}}},
        {"Działka", {{"Numer", model::DataKind::Text, {}}, {"Uwagi", model::DataKind::Text, {}}, {"Data zakupu", model::DataKind::Date, {}},
                     {"Rodzaj", model::DataKind::Choice, {"rola", "las i łąka"}}, {"Pole", model::DataKind::Number, {}}}},
        {"Bez pól", {}},
    };
}

model::Document drawing() {
    model::Document doc;
    doc.setDataSets(sets());
    model::Entity inside;
    inside.id = model::EntityId{1};
    inside.geometry = geo::Circle{{0, 0}, 1.0};
    inside.data = dataOf("w bloku");
    const auto block = model::makeBlock("Znak", {}, {inside});
    auto table = geo::Table::make(2, 1, 30.0, 10.0);
    table.position = {0, 200};
    geo::Text text;
    text.content = "Napis";
    text.height = 5.0;
    std::vector<model::EntityGeometry> shapes{
        geo::Circle{{0, 0}, 5.0}, geo::Polyline{{{{0, 0}, 0.0}, {{10, 0}, 0.0}, {{10, 10}, 0.5}}, true}, text,
        geo::Dimension{geo::DimensionKind::Aligned, {0, 0}, {100, 0}, {50, 20}}, table, model::Insert{block, {70, 0}, 1.0, 1.0, {}},
    };
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        const auto id = doc.addEntity(std::move(shapes[i]));
        auto entity = *doc.findEntity(id);
        entity.data = dataOf(std::to_string(i));
        doc.updateEntity(entity);
    }
    doc.addEntity(geo::Circle{{300, 0}, 5.0}); // nothing is told about it
    return doc;
}

void check(const model::Document& read) {
    CHECK(read.dataSets() == sets());
    REQUIRE(read.entityCount() == 7);
    for (std::size_t i = 0; i < 6; ++i) {
        INFO(i);
        const auto& entity = read.entities()[i];
        REQUIRE(entity.data);
        CHECK(*entity.data == *dataOf(std::to_string(i)));
    }
    CHECK(read.entities().back().data == nullptr);
    const auto block = read.findBlock("Znak");
    REQUIRE(block);
    REQUIRE(block->entities.front().data);
    CHECK(block->entities.front().data->value("Działka", "Numer") == "w bloku");
}

struct Written {
    std::filesystem::path path;
    explicit Written(const char* name, const model::Document& doc) : path{std::filesystem::temp_directory_path() / name} {
        REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path));
    }
    ~Written() { std::filesystem::remove(path); }
    [[nodiscard]] std::string text() const {
        std::ifstream in{path, std::ios::binary};
        return {std::istreambuf_iterator<char>{in}, {}};
    }
};

} // namespace

TEST_CASE("Data of objects are kept in the native format", "[io][native][data]") {
    const auto text = native::serialize(drawing());
    CHECK(text.contains("\"schema_version\": 63"));
    const auto read = native::deserialize(text);
    REQUIRE(read);
    check(*read);

    model::Document plain;
    plain.addEntity(geo::Circle{{0, 0}, 5.0});
    CHECK_FALSE(native::serialize(plain).contains("\"schema_version\": 63"));
}

TEST_CASE("Data of objects are kept in DXF", "[io][dxf][data]") {
    const Written file{"pongocad_data.dxf", drawing()};
    const auto read = dxf::makeDxfReader()->readFile(file.path);
    REQUIRE(read);
    check(read->document);

    model::Document plain;
    plain.addEntity(geo::Circle{{0, 0}, 5.0});
    CHECK_FALSE(Written("pongocad_plain.dxf", plain).text().contains("PONGOCAD_DATA"));
}

TEST_CASE("Data without their sets in DXF are read as texts", "[io][dxf][data]") {
    auto doc = drawing();
    doc.setDataSets({});
    const Written file{"pongocad_data_alone.dxf", doc};
    const auto read = dxf::makeDxfReader()->readFile(file.path);
    REQUIRE(read);
    const auto* set = model::findDataSet(read->document.dataSets(), "Działka");
    REQUIRE(set != nullptr);
    CHECK(set->fields.size() == 3);
    CHECK(set->find("Data zakupu")->kind == model::DataKind::Text);
}

TEST_CASE("Data too long for DXF are cut by whole values", "[io][dxf][data]") {
    model::Document doc;
    const auto id = doc.addEntity(geo::Circle{{0, 0}, 5.0});
    model::ObjectData data;
    data.sets["Set"] = {{"a", "short"}, {"b", std::string(20000, 'x')}, {"c", "short too"}};
    auto entity = *doc.findEntity(id);
    entity.data = std::make_shared<const model::ObjectData>(data);
    doc.updateEntity(entity);
    const Written file{"pongocad_data_long.dxf", doc};
    const auto read = dxf::makeDxfReader()->readFile(file.path);
    REQUIRE(read);
    const auto& its = read->document.entities().front().data;
    REQUIRE(its);
    CHECK(its->value("Set", "a") == "short");
    CHECK(its->value("Set", "b").empty());
    CHECK(its->value("Set", "c") == "short too");
    CHECK(dxf::objectsWithTooMuchData(doc) == 1); // so the user can be told
    CHECK(dxf::objectsWithTooMuchData(drawing()) == 0);
}

TEST_CASE("Damaged data in the native format are left out", "[io][native][data]") {
    auto text = native::serialize(drawing());
    const auto at = text.find("\"kind\": \"date\"");
    REQUIRE(at != std::string::npos);
    text.replace(at, 14, "\"kind\": \"what\"");
    const auto read = native::deserialize(text);
    REQUIRE(read);
    CHECK(model::findDataSet(read->dataSets(), "Działka")->find("Data zakupu")->kind == model::DataKind::Text);
}

TEST_CASE("The coordinate system of the map is kept in both formats", "[io][native][dxf][map]") {
    auto document = drawing();
    const model::CoordinateSystem system{"EPSG:2178", "ETRF2000-PL / CS2000/21"};
    document.setCoordinateSystem(system);
    const auto text = native::serialize(document);
    CHECK(text.contains("\"schema_version\": 66"));
    CHECK(native::deserialize(text)->coordinateSystem() == system);
    const auto throughDxf = [](const model::Document& doc) {
        const Written file{"pongocad_map.dxf", doc};
        return dxf::makeDxfReader()->readFile(file.path)->document;
    };
    const auto read = throughDxf(document);
    CHECK(read.coordinateSystem() == system);
    check(read);

    // Files of maps under the drawing, and the project area.
    model::MapContents maps;
    const auto folder = (std::filesystem::temp_directory_path().root_path() / "mapy").generic_string(); // a whole path on every system
    maps.layers = {
        {.name = "Działki", .file = folder + "/działki 1.shp", .system = "EPSG:2180", .color = {1, 2, 255}, .visible = false},
        {.name = "Drogi", .file = folder + "/drogi.gpkg", .table = "Drogi główne"},
        {.name = "Orto", .file = "https://mapy.example/wmts?map=a", .table = "ORTO", .source = model::MapLayer::Source::Wmts, .style = "żywy", .fade = 40},
    };
    maps.area = geo::BoundingBox{{7500683.25, 5788489.125}, {7500783.5, 5788589.75}};
    document.setMapContents(maps);
    CHECK(native::serialize(document).contains("\"schema_version\": 67"));
    for (const auto& kept : {*native::deserialize(native::serialize(document)), throughDxf(document)}) {
        CHECK(kept.mapContents().layers == maps.layers);
        const bool area = kept.mapContents().area.has_value();
        REQUIRE(area);
        CHECK(kept.mapContents().area->min.distanceTo(maps.area->min) == 0.0);
        CHECK(kept.mapContents().area->max.distanceTo(maps.area->max) == 0.0);
        CHECK(kept.coordinateSystem() == system);
    }

    model::Document plain;
    plain.setCoordinateSystem(system); // without sets of data
    CHECK(throughDxf(plain).coordinateSystem() == system);
    CHECK_FALSE(throughDxf(model::Document{}).coordinateSystem().isSet());
}
