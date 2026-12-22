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
        "0", "MULTILEADER", "5", "A3", "8", "0", "10", "1.0", "20", "1.0", "30", "0.0",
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
