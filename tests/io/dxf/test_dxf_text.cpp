#include "../document_compare.hpp"

#include <opencad2d/io/dxf/DxfFactory.hpp>
#include <opencad2d/io/dxf/DxfText.hpp>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

namespace dxf = opencad2d::io::dxf;
using namespace opencad2d::test;
using opencad2d::core::geometry::Ellipse;
using opencad2d::core::geometry::Text;
using opencad2d::core::geometry::TextAlignH;
using opencad2d::core::geometry::TextAlignV;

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
