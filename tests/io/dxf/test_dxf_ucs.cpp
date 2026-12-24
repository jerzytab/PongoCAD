// UCS through DXF: the current one, the named ones and what dimensions keep of it.

#include <microcad/core/geometry/Dimension.hpp>
#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/core/model/Ucs.hpp>
#include <microcad/io/dxf/DxfFactory.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <string>
#include <variant>

namespace {

namespace dxf = microcad::io::dxf;
namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;

const std::filesystem::path kPath = std::filesystem::temp_directory_path() / "microcad_test_ucs.dxf";

bool same(const model::Ucs& a, const model::Ucs& b) {
    return geo::areClose(a.origin, b.origin, 1e-9) && geo::isClose(a.angle.degrees(), b.angle.degrees(), 1e-9);
}

dxf::ImportResult imported() {
    auto result = dxf::makeDxfReader()->readFile(kPath);
    std::filesystem::remove(kPath);
    REQUIRE(result.has_value());
    return std::move(*result);
}

dxf::ImportResult readText(std::initializer_list<const char*> lines) {
    {
        std::ofstream out{kPath, std::ios::binary};
        for (const auto* line : lines) {
            out << line << '\n';
        }
    }
    return imported();
}

std::string written(const model::Document& doc) {
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, kPath).has_value());
    std::ifstream in{kPath, std::ios::binary};
    return {std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
}

geo::Dimension measured(double level) {
    geo::Dimension out;
    out.second = {100.0, 40.0};
    out.linePoint = {150.0, 20.0};
    out.rotation = geo::Angle::fromDegrees(level + 90.0);
    out.level = geo::Angle::fromDegrees(level);
    return out;
}

} // namespace

TEST_CASE("DXF keeps the current and the named systems", "[io][dxf][ucs]") {
    model::Document doc;
    const model::Ucs hall{{10.5, -20.0}, geo::Angle::fromDegrees(30.0)};
    doc.setUcsState({hall, {}, {{"Główna hala", hall}, {"Plac", {{5.0, 5.0}, {}}}}});
    static_cast<void>(written(doc));
    const auto result = imported();
    const auto& state = result.document.ucsState();
    CHECK(same(state.current, hall));
    REQUIRE(state.named.size() == 2);
    CHECK(state.named[0].name == "Główna hala");
    CHECK(same(state.named[0].ucs, hall));
    CHECK(state.named[1].name == "Plac");
    CHECK(same(state.named[1].ucs, {{5.0, 5.0}, {}}));
    CHECK(state.previous.empty());
    CHECK(result.report.skippedEntities == 0);
}

TEST_CASE("The world system stays the world through DXF", "[io][dxf][ucs]") {
    static_cast<void>(written(model::Document{}));
    const auto state = imported().document.ucsState();
    CHECK(state.current.isWorld());
    CHECK(state.named.empty());
}

TEST_CASE("DXF keeps the direction a dimension is read from", "[io][dxf][ucs]") {
    model::Document doc;
    model::BlockDefinition block;
    block.name = "Wymiar";
    block.entities = {model::Entity{.geometry = measured(60.0)}};
    doc.defineBlock(std::make_shared<const model::BlockDefinition>(block));
    model::Insert insert;
    insert.block = doc.findBlock("Wymiar");
    doc.addEntity(insert);
    doc.addEntity(measured(30.0));
    doc.addEntity(measured(0.0));
    static_cast<void>(written(doc));
    const auto back = imported().document;
    const auto level = [](const model::Entity& entity) { return std::get<geo::Dimension>(entity.geometry).level; };
    REQUIRE(back.entityCount() == 3);
    CHECK(geo::isClose(level(back.entities()[1]).degrees(), 30.0, 1e-9));
    CHECK(geo::isClose(std::get<geo::Dimension>(back.entities()[1].geometry).parts().text.rotation.degrees(), 120.0, 1e-9));
    CHECK(level(back.entities()[2]).radians() == 0.0);
    // libdxfrw loses the handle of the first object of a block.
    CHECK(geo::isClose(level(back.findBlock("Wymiar")->entities[0]).degrees(), 60.0, 1e-9));
}

TEST_CASE("DXF keeps the turn of the view", "[io][dxf][ucs]") {
    model::Document doc;
    doc.setViewRotation(geo::Angle::fromDegrees(30.0));
    static_cast<void>(written(doc));
    CHECK(geo::isClose(imported().document.viewRotation().degrees(), 30.0, 1e-9));
}

TEST_CASE("Other programs open the drawing with all of it in view", "[io][dxf][ucs]") {
    model::Document doc;
    // 200 by 10 along a line turned by 90 degrees, seen level.
    doc.addEntity(geo::LineSegment{{1000.0, 2000.0}, {1010.0, 2200.0}});
    doc.setViewRotation(geo::Angle::fromDegrees(90.0));
    const auto text = written(doc);
    std::filesystem::remove(kPath);
    const auto view = text.substr(text.find("AcDbViewportTableRecord"));
    const auto value = [&](const std::string& code) {
        const auto at = view.find("\n" + code + "\n");
        REQUIRE(at != std::string::npos);
        return std::stod(view.substr(at + code.size() + 2));
    };
    CHECK(geo::isClose(value(" 12"), 2100.0, 1e-9));
    CHECK(geo::isClose(value(" 22"), -1005.0, 1e-9));
    CHECK(value(" 40") * value(" 41") > 200.0);
    CHECK(value(" 40") * value(" 41") < 240.0);
}

TEST_CASE("Only the first active view counts, and only one from above", "[io][dxf][ucs]") {
    const auto turnOf = [](const char* x, const char* name) {
        return readText({
            "0", "SECTION", "2", "TABLES", "0", "TABLE", "2", "VPORT", "70", "3",
            "0", "VPORT", "2", "Other", "16", "0.0", "26", "0.0", "36", "1.0", "51", "10.0",
            "0", "VPORT", "2", name, "16", x, "26", "0.0", "36", "1.0", "51", "270.0",
            "0", "VPORT", "2", name, "16", "0.0", "26", "0.0", "36", "1.0", "51", "20.0",
            "0", "ENDTAB", "0", "ENDSEC", "0", "SECTION", "2", "ENTITIES", "0", "ENDSEC", "0", "EOF",
        }).document.viewRotation().degrees();
    };
    CHECK(geo::isClose(turnOf("0.0", "*Active"), 90.0, 1e-9));
    CHECK(geo::isClose(turnOf("0.0", "*ACTIVE"), 90.0, 1e-9));
    CHECK(turnOf("1.0", "*Active") == 0.0);
}

TEST_CASE("Systems of an AutoCAD 2000 file; one that is not flat is left out", "[io][dxf][ucs]") {
    const auto result = readText({
        "0", "SECTION", "2", "HEADER", "9", "$ACADVER", "1", "AC1015", "9", "$DWGCODEPAGE", "3", "ANSI_1250",
        "9", "$UCSORG", "10", "10.0", "20", "20.0", "30", "0.0", "9", "$UCSXDIR", "10", "0.0", "20", "1.0", "30", "0.0",
        "9", "$UCSYDIR", "10", "-1.0", "20", "0.0", "30", "0.0", "0", "ENDSEC",
        "0", "SECTION", "2", "TABLES", "0", "TABLE", "2", "UCS", "70", "2",
        "0", "UCS", "2", "G\xB3\xF3wna", "70", "0", "10", "1.0", "20", "2.0", "30", "0.0",
        "11", "0.0", "21", "-1.0", "31", "0.0", "12", "1.0", "22", "0.0", "32", "0.0",
        "0", "UCS", "2", "Front", "70", "0", "10", "0.0", "20", "0.0", "30", "0.0",
        "11", "1.0", "21", "0.0", "31", "0.0", "12", "0.0", "22", "0.0", "32", "1.0",
        "0", "ENDTAB", "0", "ENDSEC", "0", "SECTION", "2", "ENTITIES", "0", "ENDSEC", "0", "EOF",
    });
    const auto& state = result.document.ucsState();
    CHECK(same(state.current, {{10.0, 20.0}, geo::Angle::fromDegrees(90.0)}));
    REQUIRE(state.named.size() == 1);
    CHECK(state.named[0].name == "Główna");
    CHECK(same(state.named[0].ucs, {{1.0, 2.0}, geo::Angle::fromDegrees(270.0)}));
    CHECK(result.report.skippedEntities == 1);
}

TEST_CASE("Named views of the model go through DXF", "[io][dxf][view]") {
    model::Document doc;
    doc.addEntity(geo::LineSegment{{0, 0}, {100, 50}});
    const auto sheet = doc.makeLayout();
    doc.setLayouts({sheet});
    doc.setNamedViews({
        {"Łazienka 2", {}, {{1000, 2000}, 400, 300, geo::Angle::fromDegrees(30.0)}},
        {"Hala", {}, {{5, 6}, 40, 30, {}}},
        {"Tabelka", sheet.id, {{200, 30}, 150, 60, {}}},
    });
    const auto text = written(doc);
    CHECK(text.contains("AcDbViewTableRecord"));
    const auto read = imported();
    const auto& views = read.document.namedViews();
    REQUIRE(views.size() == 2);
    CHECK(views[0].name == "Łazienka 2");
    CHECK(geo::areClose(views[0].area.center, {1000, 2000}, 1e-6));
    CHECK(geo::isClose(views[0].area.width, 400.0));
    CHECK(geo::isClose(views[0].area.height, 300.0));
    CHECK(geo::isClose(views[0].area.level.degrees(), 30.0, 1e-9));
    CHECK(geo::areClose(views[1].area.center, {5, 6}));
}
