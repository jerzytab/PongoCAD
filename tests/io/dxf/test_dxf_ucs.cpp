// UCS through DXF: the current one, the named ones and what dimensions keep of it.

#include <pongocad/core/geometry/Dimension.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Ucs.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <string>
#include <variant>

namespace {

namespace dxf = pongocad::io::dxf;
namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;

const std::filesystem::path kPath = std::filesystem::temp_directory_path() / "pongocad_test_ucs.dxf";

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

TEST_CASE("Parts of the screen go through DXF", "[io][dxf][view]") {
    model::Document doc;
    doc.addEntity(geo::LineSegment{{0, 0}, {100, 50}});
    const model::ScreenPart left{{{0, 0}, {0.4, 1}}, {{1000, 2000}, 400, 300, geo::Angle::fromDegrees(30.0)}};
    const model::ScreenPart right{{{0.4, 0}, {1, 1}}, {{5, 6}, 40, 30, {}}};
    doc.setViewRotation(left.area.level);
    doc.setScreenParts({left, right});
    doc.setNamedScreenParts({{"Całość i łuk", {right, left}}, {"Jedna", {{{{0, 0}, {1, 1}}, right.area}}}});
    static_cast<void>(written(doc));
    const auto read = imported();
    const auto same = [](const std::vector<model::ScreenPart>& a, const std::vector<model::ScreenPart>& b) {
        return model::haveSameFrames(a, b) && std::ranges::equal(a, b, [](const auto& one, const auto& other) {
            return geo::areClose(one.area.center, other.area.center, 1e-6) && geo::isClose(one.area.width, other.area.width, 1e-6)
                && geo::isClose(one.area.height, other.area.height, 1e-6) && geo::isClose(one.area.level.degrees(), other.area.level.degrees(), 1e-9);
        });
    };
    CHECK(same(read.document.screenParts(), doc.screenParts()));
    REQUIRE(read.document.namedScreenParts().size() == 2);
    CHECK(read.document.namedScreenParts()[0].name == "Całość i łuk");
    CHECK(same(read.document.namedScreenParts()[0].parts, {right, left}));
    CHECK(read.document.namedScreenParts()[1].parts.size() == 1);
    CHECK(geo::isClose(read.document.viewRotation().degrees(), 30.0, 1e-9));
}

TEST_CASE("Parts of the screen with a view from the side are not read", "[io][dxf][view]") {
    const auto partsOf = [](const char* x) {
        return readText({
            "0", "SECTION", "2", "TABLES", "0", "TABLE", "2", "VPORT", "70", "2",
            "0", "VPORT", "2", "*Active", "10", "0.0", "20", "0.0", "11", "0.5", "21", "1.0", "12", "1.0", "22", "2.0",
            "16", "0.0", "26", "0.0", "36", "1.0", "17", "10.0", "27", "20.0", "40", "5.0", "41", "2.0", "51", "0.0",
            "0", "VPORT", "2", "*Active", "10", "0.5", "20", "0.0", "11", "1.0", "21", "1.0", "12", "1.0", "22", "2.0",
            "16", x, "26", "0.0", "36", "1.0", "40", "5.0", "41", "2.0", "51", "0.0",
            "0", "ENDTAB", "0", "ENDSEC", "0", "SECTION", "2", "ENTITIES", "0", "ENDSEC", "0", "EOF",
        }).document.screenParts();
    };
    const auto parts = partsOf("0.0");
    REQUIRE(parts.size() == 2);
    CHECK(geo::areClose(parts[0].area.center, {11, 22}));
    CHECK(geo::isClose(parts[0].area.width, 10.0));
    CHECK(partsOf("1.0").empty());
}

TEST_CASE("Hyperlinks go through DXF", "[io][dxf][hyperlink]") {
    model::Document doc;
    const auto link = [](std::string address, std::string place, std::string description) {
        return std::make_shared<const model::Hyperlink>(model::Hyperlink{std::move(address), std::move(place), std::move(description)});
    };
    const auto add = [&](model::EntityGeometry shape, std::shared_ptr<const model::Hyperlink> opens) {
        auto entity = *doc.findEntity(doc.addEntity(std::move(shape)));
        entity.hyperlink = std::move(opens);
        doc.updateEntity(entity);
    };
    model::Entity part;
    part.geometry = geo::Circle{{0, 0}, 1.0};
    part.hyperlink = link("czesc.pdf", "", "");
    const auto block = model::makeBlock("ŚRUBA", {0, 0}, {part});
    add(geo::LineSegment{{0, 0}, {10, 0}}, link("https://example.com/%20a?b=1&c=%C5%82", "", ""));
    add(geo::Polyline{{{{0, 0}, 0}, {{5, 5}, 0}}, false}, link("rysunki/Łazienka.pongo", "Widok 1", ""));
    add(geo::Circle{{0, 0}, 3.0}, nullptr);
    geo::Text label;
    label.setContent("abc");
    add(label, link("", "Układ1", "Opis z \"cudzysłowem\""));
    add(model::Insert{block, {15, 12}, 1.0, 1.0, {}}, link("C:\\Dane\\karta.pdf", "", "Karta"));
    add(geo::Dimension{measured(0.0)}, link("a", "b", "c"));
    std::string letters;
    for (int i = 0; i < 200; ++i) {
        letters += "ż";
    }
    add(geo::Circle{{9, 9}, 3.0}, link(letters, "", "")); // too long for the format
    add(geo::Circle{{9, 9}, 4.0}, link("a", "", 'x' + letters));
    const auto text = written(doc);
    CHECK(text.contains("PE_URL"));
    const auto read = imported();
    const auto before = doc.entities();
    const auto after = read.document.entities();
    REQUIRE(after.size() == before.size());
    CHECK(after[after.size() - 2].hyperlink == nullptr);
    REQUIRE(after.back().hyperlink);
    CHECK(after.back().hyperlink->description == 'x' + letters.substr(0, 254));
    for (std::size_t i = 0; i + 2 < before.size(); ++i) {
        CAPTURE(i);
        REQUIRE((after[i].hyperlink != nullptr) == (before[i].hyperlink != nullptr));
        if (before[i].hyperlink) {
            CHECK(after[i].hyperlink->address == before[i].hyperlink->address);
            CHECK(after[i].hyperlink->place == before[i].hyperlink->place);
            CHECK(after[i].hyperlink->description == before[i].hyperlink->description);
        }
    }
    const auto definition = read.document.findBlock("ŚRUBA");
    REQUIRE(definition);
    REQUIRE(definition->entities.front().hyperlink);
    CHECK(definition->entities.front().hyperlink->address == "czesc.pdf");
}
