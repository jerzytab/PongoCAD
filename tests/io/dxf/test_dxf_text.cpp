#include "../document_compare.hpp"

#include <microcad/io/dxf/DxfFactory.hpp>
#include <microcad/io/dxf/DxfText.hpp>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

namespace dxf = microcad::io::dxf;
using namespace microcad::test;
using microcad::core::geometry::Ellipse;
using microcad::core::geometry::Text;
using microcad::core::geometry::TextAlignH;
using microcad::core::geometry::TextAlignV;

/// Imports a DXF made of the given ENTITIES groups.
dxf::ImportResult importEntities(const std::string& version, const std::vector<std::string>& groups) {
    // Unique: ctest may run several of these tests at once.
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path()
        / ("microcad_test_text_" + std::to_string(stamp) + ".dxf");
    std::string text = "0\r\nSECTION\r\n2\r\nHEADER\r\n9\r\n$ACADVER\r\n1\r\n" + version
        + "\r\n0\r\nENDSEC\r\n0\r\nSECTION\r\n2\r\nENTITIES\r\n";
    for (const auto& line : groups) {
        text += line + "\r\n";
    }
    text += "0\r\nENDSEC\r\n0\r\nEOF\r\n";
    {
        std::ofstream out{path, std::ios::binary};
        out << text;
    }
    auto result = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(result.has_value());
    return std::move(*result);
}

} // namespace

TEST_CASE("TEXT codes become characters and back", "[io][dxf][text]") {
    CHECK(dxf::plainFromText("%%c20 %%p0,1 45%%d %%uX%%u 5%") == "Ø20 ±0,1 45° X 5%");
    CHECK(dxf::plainFromText("\\U+0105b %%065") == "ąb A");
    CHECK(dxf::plainFromText(dxf::textFromPlain("a%%c %")) == "a%%c %");
}

TEST_CASE("MTEXT formatting is dropped, its text kept", "[io][dxf][text]") {
    CHECK(dxf::plainFromMText("{\\fArial|b0|i0;\\H2.5x;Uwagi:}\\PA\\~B") == "Uwagi:\nA\u00a0B");
    CHECK(dxf::plainFromMText("\\A1;\\S1/2; \\S1^2; \\Lx\\l") == "1/2 1/2 x");
    CHECK(dxf::plainFromMText("C:\\\\temp \\{a\\}") == "C:\\temp {a}");
    const std::string plain = "C:\\Plan {1}\n50%%d";
    CHECK(dxf::plainFromMText(dxf::mtextFromPlain(plain)) == plain);
    CHECK(dxf::plainFromMText("urwane\\") == "urwane\\");
}

TEST_CASE("TEXT alignment picks the right insertion point", "[io][dxf][text]") {
    const auto result = importEntities("AC1021", {
        "0", "TEXT", "8", "0", "10", "1.0", "20", "2.0", "30", "0.0", "40", "3.5", "1", "Lewy", "50", "30.0",
        "0", "TEXT", "8", "0", "10", "1.0", "20", "2.0", "30", "0.0", "40", "3.5", "1", "Srodek",
        "72", "4", "11", "7.0", "21", "8.0", "31", "0.0",
    });
    REQUIRE(result.document.entityCount() == 2);
    const auto& left = std::get<Text>(result.document.entities()[0].geometry);
    CHECK(samePoint(left.position, Vec2{1.0, 2.0}, 1e-9));
    CHECK(isClose(left.rotation.degrees(), 30.0));
    const auto& middle = std::get<Text>(result.document.entities()[1].geometry);
    CHECK(samePoint(middle.position, Vec2{7.0, 8.0}, 1e-9));
    CHECK(middle.alignH == TextAlignH::Center);
    CHECK(middle.alignV == TextAlignV::Middle);
}

TEST_CASE("MTEXT from AutoCAD 2018 ignores its embedded object", "[io][dxf][text]") {
    const auto result = importEntities("AC1032", {
        "0", "MTEXT", "8", "0", "10", "100.0", "20", "200.0", "30", "0.0", "40", "2.5", "41", "12.0",
        "71", "5", "1", "jeden dwa trzy",
        "101", "Embedded Object", "70", "1", "10", "1.0", "20", "0.0", "30", "0.0",
        "11", "5.0", "21", "6.0", "31", "0.0", "40", "99.0", "41", "0.0",
        "0", "LINE", "8", "0", "10", "0.0", "20", "0.0", "30", "0.0", "11", "4.0", "21", "0.0", "31", "0.0",
    });
    REQUIRE(result.document.entityCount() == 2);
    const auto& text = std::get<Text>(result.document.entities()[0].geometry);
    CHECK(samePoint(text.position, Vec2{100.0, 200.0}, 1e-9));
    CHECK(isClose(text.height, 2.5));
    CHECK(isClose(text.rotation.radians(), 0.0));
    CHECK(text.alignH == TextAlignH::Center);
    CHECK(text.alignV == TextAlignV::Middle);
    CHECK(text.content == "jeden\ndwa\ntrzy"); // wrapped to the 12 unit column
}

TEST_CASE("ELLIPSE drawn from below keeps its world position", "[io][dxf]") {
    // Normal (0,0,-1): the parameter runs clockwise, centre and axis do not change.
    const auto result = importEntities("AC1021", {
        "0", "ELLIPSE", "8", "0", "10", "1.0", "20", "2.0", "30", "0.0", "11", "5.0", "21", "0.0", "31", "0.0",
        "210", "0.0", "220", "0.0", "230", "-1.0", "40", "0.5", "41", "0.0", "42", "1.5707963267948966",
    });
    REQUIRE(result.document.entityCount() == 1);
    const auto& arc = std::get<Ellipse>(result.document.entities()[0].geometry);
    CHECK(samePoint(arc.endPoint(), Vec2{6.0, 2.0}, 1e-9));
    CHECK(samePoint(arc.startPoint(), Vec2{1.0, -0.5}, 1e-9));
}

TEST_CASE("Text without visible characters is reported as skipped", "[io][dxf][text]") {
    const auto result = importEntities("AC1021", {
        "0", "MTEXT", "8", "0", "10", "0.0", "20", "0.0", "30", "0.0", "40", "2.5", "71", "1", "1", "\\P ",
    });
    CHECK(result.document.entityCount() == 0);
    CHECK(result.report.skippedByType.at("MTEXT") == 1);
}

TEST_CASE("MTEXT starts with its width factor and slant", "[io][dxf][text]") {
    const auto shape = dxf::shapeFromMText("{\\fArial|b0;\\W0.8;\\Q-15;Uwagi}");
    CHECK(isClose(shape.widthFactor.value(), 0.8));
    CHECK(isClose(shape.obliqueDegrees.value(), -15.0));
    CHECK_FALSE(dxf::shapeFromMText("a \\W0.8;b").widthFactor.has_value());
    CHECK_FALSE(dxf::shapeFromMText("{\\W0.8;a} b").widthFactor.has_value());
    CHECK(dxf::mtextFromShape(shape) == "\\W0.8;\\Q-15;");
    CHECK(dxf::mtextFromShape({}).empty());
}

TEST_CASE("DXF text styles of other programs", "[io][dxf][text]") {
    const auto result = importEntities("AC1021", {
        // The helper opened ENTITIES: close it, put the tables in, open it again.
        "0", "ENDSEC", "0", "SECTION", "2", "TABLES", "0", "TABLE", "2", "STYLE", "70", "4",
        "0", "STYLE", "5", "11", "2", "Standard", "70", "0", "40", "0.0", "41", "1.0", "50", "0.0", "3", "txt",
        "0", "STYLE", "5", "2A", "2", "OPIS", "70", "0", "40", "0.0", "41", "0.7", "50", "350.0",
        "3", "C:\\Fonts\\ISOCPEUR.TTF",
        "0", "STYLE", "5", "2B", "2", "TYTUL", "70", "0", "40", "7.0", "41", "1.0", "50", "0.0", "3", "dziwna.ttf",
        "1001", "ACAD", "1000", "Comic Sans MS", "1071", "34",
        "0", "STYLE", "5", "2C", "2", "KSZTALT", "70", "0", "41", "1.0", "3", "biuro.shx",
        "0", "STYLE", "5", "2D", "2", "", "70", "1", "41", "1.0", "3", "ltypeshp.shx",
        "0", "ENDTAB", "0", "ENDSEC", "0", "SECTION", "2", "ENTITIES",
        "0", "TEXT", "8", "0", "10", "1.0", "20", "2.0", "40", "3.5", "1", "Zwykly", "7", "opis", "41", "0.7", "51", "350.0",
        "0", "TEXT", "8", "0", "10", "1.0", "20", "2.0", "40", "3.5", "1", "Wlasny", "7", "OPIS", "41", "1.2",
        "0", "TEXT", "8", "0", "10", "1.0", "20", "2.0", "40", "3.5", "1", "Zgubiony", "7", "NIE MA",
    });
    const auto& doc = result.document;
    REQUIRE(doc.textStyles().styles.size() == 4);
    CHECK(doc.findTextStyle("STANDARD")->font == "Txt");
    CHECK(doc.findTextStyle("OPIS")->font == "ISOCPEUR");
    CHECK(isClose(doc.findTextStyle("OPIS")->oblique.degrees(), -10.0));
    CHECK(doc.findTextStyle("TYTUL")->font == "Comic Sans MS");
    CHECK(isClose(doc.findTextStyle("TYTUL")->fixedHeight, 7.0));
    CHECK(doc.findTextStyle("KSZTALT")->font == "Simplex");
    REQUIRE(doc.entityCount() == 3);
    const auto& plain = std::get<Text>(doc.entities()[0].geometry);
    CHECK(plain.style.name == "OPIS");
    CHECK_FALSE(plain.widthFactor.has_value());
    CHECK_FALSE(plain.oblique.has_value());
    const auto& own = std::get<Text>(doc.entities()[1].geometry);
    CHECK(isClose(own.shownWidthFactor(), 1.2));
    CHECK(isClose(own.shownOblique().degrees(), 0.0));
    CHECK(std::get<Text>(doc.entities()[2].geometry).style.name == "Standard");
}

namespace {

/// A LEADER of another program: the text stands `gap` away from its end.
dxf::ImportResult importLeader(const char* textX, const char* hook) {
    return importEntities("AC1021", {
        "0", "LEADER", "5", "A1", "8", "0", "3", "Standard", "71", "1", "72", "0", "73", "0", "74", "1", "75", hook,
        "40", "2.5", "41", "10.0", "76", "2", "10", "0.0", "20", "0.0", "30", "0.0",
        "10", "10.0", "20", "10.0", "30", "0.0", "340", "A2",
        "0", "MTEXT", "5", "A2", "8", "0", "10", textX, "20", "10.0", "30", "0.0", "40", "2.5", "71", "4", "1", "Opis",
        "0", "MULTILEADER", "5", "A3", "8", "0", "100", "AcDbMLeader", "170", "1",
    });
}

} // namespace

TEST_CASE("LEADER joins its MTEXT only when the drawing stays the same", "[io][dxf][leader]") {
    const auto close = importLeader("13.125", "1"); // the arrow size and the gap past the end
    REQUIRE(close.document.entityCount() == 1);
    CHECK(std::get<microcad::core::geometry::Leader>(close.document.entities()[0].geometry).text == "Opis");
    CHECK(close.report.skippedByType.at("MULTILEADER") == 1);

    const auto apart = importLeader("40.0", "1");
    REQUIRE(apart.document.entityCount() == 2);
    CHECK(std::get<microcad::core::geometry::Leader>(apart.document.entities()[0].geometry).text.empty());
    CHECK(samePoint(std::get<Text>(apart.document.entities()[1].geometry).position, Vec2{40.0, 10.0}, 1e-9));

    // No line by the text in the file: it is not to appear.
    CHECK(importLeader("13.125", "0").document.entityCount() == 2);
}

namespace {

using microcad::core::geometry::Leader;

/// A MULTILEADER as AutoCAD writes it; `body`: the content, `arms`: the leaders.
dxf::ImportResult importMultileader(const std::vector<const char*>& body, const std::vector<const char*>& arms) {
    std::vector<std::string> pairs{
        "0", "ENDSEC", "0", "SECTION", "2", "TABLES",
        "0", "TABLE", "2", "STYLE", "70", "1",
        "0", "STYLE", "5", "2A", "2", "OPIS", "70", "0", "40", "0.0", "41", "1.0", "50", "0.0", "3", "arial.ttf",
        "0", "ENDTAB",
        "0", "TABLE", "2", "BLOCK_RECORD", "70", "1", "0", "BLOCK_RECORD", "5", "3B", "2", "NUMER", "0", "ENDTAB",
        "0", "ENDSEC", "0", "SECTION", "2", "BLOCKS",
        "0", "BLOCK", "8", "0", "2", "NUMER", "70", "2", "10", "0.0", "20", "0.0", "30", "0.0", "3", "NUMER",
        "0", "CIRCLE", "8", "0", "10", "0.0", "20", "0.0", "30", "0.0", "40", "5.0",
        "0", "ATTDEF", "5", "3C", "8", "0", "10", "0.0", "20", "0.0", "30", "0.0", "40", "2.5", "1", "", "3", "Numer", "2", "NR", "70", "0",
        "0", "ENDBLK", "8", "0",
        "0", "ENDSEC", "0", "SECTION", "2", "ENTITIES",
        "0", "MULTILEADER", "5", "A3", "330", "1F", "100", "AcDbEntity", "8", "OPISY", "62", "1", "100", "AcDbMLeader", "270", "2",
        "300", "CONTEXT_DATA{", "40", "1.0", "10", "18.0", "20", "10.0", "30", "0.0", "41", "4.0", "140", "3.0", "145", "2.0",
        "174", "1", "175", "1", "176", "0", "177", "0",
    };
    pairs.insert(pairs.end(), body.begin(), body.end());
    pairs.insert(pairs.end(), arms.begin(), arms.end());
    for (const char* p : {"272", "9", "273", "9", "301", "}", "340", "4D", "90", "0", "170", "1", "91", "-1056964608", "341", "14",
                          "171", "-2", "290", "1", "291", "1", "41", "8.0", "42", "4.0", "172", "2", "343", "2A", "173", "1",
                          "330", "3C", "177", "1", "44", "0.0", "302", "17", "294", "0", "178", "0", "179", "1", "45", "1.0",
                          "0", "LINE", "8", "0", "10", "0.0", "20", "0.0", "30", "0.0", "11", "4.0", "21", "0.0", "31", "0.0",
                          "0", "ENDSEC", "0", "SECTION", "2", "OBJECTS",
                          "0", "DICTIONARY", "5", "4C", "330", "C", "100", "AcDbDictionary", "3", "Opisowy", "350", "4D"}) {
        pairs.push_back(p);
    }
    return importEntities("AC1021", pairs);
}

const std::vector<const char*> kArm{
    "302", "LEADER{", "290", "1", "291", "1", "10", "10.0", "20", "10.0", "30", "0.0", "11", "1.0", "21", "0.0", "31", "0.0",
    "90", "0", "40", "8.0",
    "304", "LEADER_LINE{", "10", "0.0", "20", "0.0", "30", "0.0", "91", "0", "305", "}",
    "304", "LEADER_LINE{", "10", "0.0", "20", "20.0", "30", "0.0", "10", "5.0", "20", "15.0", "30", "0.0", "91", "1", "305", "}",
    "271", "0", "303", "}",
};

std::vector<const char*> noteAt(const char* y) {
    return {"290", "1", "304", "{\\fArial|b0;Beton C25}", "11", "0.0", "21", "0.0", "31", "1.0", "340", "2A",
            "12", "20.0", "22", y, "32", "0.0", "13", "1.0", "23", "0.0", "33", "0.0", "42", "0.0", "43", "0.0", "44", "0.0",
            "45", "1.0", "170", "1", "90", "-1056964608", "171", "1", "172", "5"};
}

} // namespace

TEST_CASE("MULTILEADER becomes leaders with one text", "[io][dxf][leader]") {
    const auto result = importMultileader(noteAt("12.0"), kArm);
    const auto& entities = result.document.entities();
    REQUIRE(entities.size() == 3); // two arrows and the line after them
    const auto& first = std::get<Leader>(entities[0].geometry);
    CHECK(first.text == "Beton C25");
    CHECK(samePoint(first.points.front(), Vec2{0.0, 0.0}, 1e-9));
    CHECK(samePoint(first.landingEnd(), Vec2{18.0, 10.0}, 1e-9)); // the landing is 8 long
    CHECK(first.style.name == "Wielolinia Opisowy");
    CHECK(isClose(first.style.arrowSize, 3.0));
    CHECK(isClose(first.parts().text.height, 4.0));
    CHECK(first.parts().text.style.name == "OPIS");
    CHECK(result.document.findLayer(entities[0].layerId)->name == "OPISY");
    CHECK(entities[0].color == ColorRgb{255, 0, 0});
    const auto& second = std::get<Leader>(entities[1].geometry);
    CHECK(second.text.empty());
    REQUIRE(second.points.size() == 4);
    CHECK(samePoint(second.points.front(), Vec2{0.0, 20.0}, 1e-9));
    CHECK(samePoint(second.points.back(), Vec2{18.0, 10.0}, 1e-9));
    CHECK(result.report.skippedEntities == 0);
    CHECK(result.document.currentDimensionStyle().name == "ISO-25");
}

TEST_CASE("MULTILEADER with a text elsewhere keeps it there", "[io][dxf][leader]") {
    const auto result = importMultileader(noteAt("30.0"), kArm);
    const auto& entities = result.document.entities();
    REQUIRE(entities.size() == 4);
    CHECK(std::get<Leader>(entities[0].geometry).text.empty());
    const auto& text = std::get<Text>(entities[2].geometry);
    CHECK(text.content == "Beton C25");
    CHECK(samePoint(text.position, Vec2{20.0, 30.0}, 1e-9));
    CHECK(text.alignV == TextAlignV::Top);
}

TEST_CASE("MULTILEADER may have a block or nothing", "[io][dxf][leader]") {
    const auto result = importMultileader(
        {"290", "0", "296", "1", "341", "3B", "14", "0.0", "24", "0.0", "34", "1.0", "15", "23.0", "25", "10.0", "35", "0.0",
         "16", "2.0", "26", "2.0", "36", "2.0", "46", "0.0", "93", "-1056964608"},
        kArm
    );
    const auto& entities = result.document.entities();
    REQUIRE(entities.size() == 4);
    const auto& insert = std::get<microcad::core::model::Insert>(entities[2].geometry);
    CHECK(insert.blockName() == "NUMER");
    CHECK(samePoint(insert.position, Vec2{23.0, 10.0}, 1e-9));
    CHECK(isClose(insert.scaleX, 2.0));
    REQUIRE(insert.attributes.size() == 1);
    CHECK(insert.attributes.front().value == "17");

    CHECK(importMultileader({"290", "0"}, {}).report.skippedByType.at("MULTILEADER") == 1);
}
