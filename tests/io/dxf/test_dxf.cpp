#include "../document_compare.hpp"

#include <opencad2d/io/dxf/DxfFactory.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace {

namespace dxf = opencad2d::io::dxf;
using opencad2d::test::Arc;
using opencad2d::test::Circle;
using opencad2d::test::ColorRgb;
using opencad2d::test::isClose;
using opencad2d::test::LineSegment;
using opencad2d::test::makeSampleDrawing;
using opencad2d::test::Polyline;
using opencad2d::test::requireSameDrawing;

// DXF stores numbers as text with 16 significant digits and angles in degrees.
constexpr double kDxfEps = 1e-9;

std::filesystem::path tempPath(const std::u8string& name) {
    return std::filesystem::temp_directory_path() / (u8"microcad_test_" + name);
}

void writeText(const std::filesystem::path& path, const std::string& text) {
    std::ofstream out{path, std::ios::binary};
    out << text;
}

// A hand-written AutoCAD R12 file, independent of our writer: layers with
// flags, a block definition, supported and unsupported entities, and an entity
// on a layer missing from the layer table.
std::string r12Drawing() {
    const char* const pairs[] = {
        "0", "SECTION", "2", "HEADER", "9", "$ACADVER", "1", "AC1009", "0", "ENDSEC",
        "0", "SECTION", "2", "TABLES",
        "0", "TABLE", "2", "LAYER", "70", "3",
        "0", "LAYER", "2", "0", "70", "0", "62", "7", "6", "CONTINUOUS",
        "0", "LAYER", "2", "OSIE", "70", "4", "62", "1", "6", "CONTINUOUS",
        "0", "LAYER", "2", "UKRYTA", "70", "1", "62", "-5", "6", "CONTINUOUS",
        "0", "ENDTAB", "0", "ENDSEC",
        "0", "SECTION", "2", "BLOCKS",
        "0", "BLOCK", "8", "0", "2", "SRUBA", "70", "0", "10", "0.0", "20", "0.0", "30", "0.0", "3", "SRUBA",
        "0", "LINE", "8", "0", "10", "0.0", "20", "0.0", "30", "0.0", "11", "1.0", "21", "1.0", "31", "0.0",
        "0", "ENDBLK", "8", "0",
        "0", "ENDSEC",
        "0", "SECTION", "2", "ENTITIES",
        "0", "LINE", "8", "OSIE", "10", "1.5", "20", "2.5", "30", "0.0", "11", "11.5", "21", "-2.5", "31", "0.0",
        "0", "CIRCLE", "8", "0", "62", "3", "10", "5.0", "20", "5.0", "30", "0.0", "40", "2.5",
        "0", "ARC", "8", "UKRYTA", "10", "0.0", "20", "0.0", "30", "0.0", "40", "10.0", "50", "0.0", "51", "90.0",
        "0", "TEXT", "8", "0", "10", "0.0", "20", "0.0", "30", "0.0", "40", "2.5", "1", "Opis",
        "0", "INSERT", "8", "0", "2", "SRUBA", "10", "3.0", "20", "3.0", "30", "0.0",
        "0", "LINE", "8", "NIEZDEFINIOWANA", "10", "0.0", "20", "0.0", "30", "0.0", "11", "0.0", "21", "5.0", "31", "0.0",
        "0", "ENDSEC",
        "0", "EOF",
    };
    std::string text;
    for (const char* line : pairs) {
        text += line;
        text += "\r\n";
    }
    return text;
}

} // namespace

TEST_CASE("DXF export and import keep geometry, layers and colours", "[io][dxf]") {
    const auto path = tempPath(u8"roundtrip.dxf");
    const auto original = makeSampleDrawing();

    REQUIRE(dxf::makeDxfWriter()->writeFile(original, path).has_value());
    const auto imported = dxf::makeDxfReader()->readFile(path);

    REQUIRE(imported.has_value());
    requireSameDrawing(original, imported->document, false, kDxfEps);
    CHECK(imported->report.importedEntities == original.entityCount());
    CHECK(imported->report.skippedEntities == 0);
    std::filesystem::remove(path);
}

TEST_CASE("DXF files in folders with Polish characters work", "[io][dxf]") {
    const auto path = tempPath(u8"rysunek żółć.dxf");
    const auto original = makeSampleDrawing();

    REQUIRE(dxf::makeDxfWriter()->writeFile(original, path).has_value());
    REQUIRE(std::filesystem::exists(path));
    const auto imported = dxf::makeDxfReader()->readFile(path);

    REQUIRE(imported.has_value());
    CHECK(imported->document.entityCount() == original.entityCount());
    std::filesystem::remove(path);
}

TEST_CASE("DXF import reads an AutoCAD R12 drawing", "[io][dxf]") {
    const auto path = tempPath(u8"r12.dxf");
    writeText(path, r12Drawing());

    const auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);

    REQUIRE(imported.has_value());
    const auto& doc = imported->document;

    SECTION("layers with flags; ACI colours; off = negative colour") {
        const auto* osie = doc.findLayerByName("OSIE");
        const auto* ukryta = doc.findLayerByName("UKRYTA");
        REQUIRE(osie != nullptr);
        REQUIRE(ukryta != nullptr);
        CHECK(osie->color == ColorRgb{255, 0, 0});
        CHECK(osie->locked);
        CHECK(osie->visible);
        CHECK(ukryta->frozen);
        CHECK_FALSE(ukryta->visible);
        CHECK(ukryta->color == ColorRgb{0, 0, 255});
        CHECK(doc.findLayerByName("NIEZDEFINIOWANA") != nullptr);
    }

    SECTION("supported entities in order, block contents ignored") {
        REQUIRE(doc.entityCount() == 5);
        const auto& line = std::get<LineSegment>(doc.entities()[0].geometry);
        CHECK(isClose(line.start.x, 1.5));
        CHECK(isClose(line.end.y, -2.5));
        CHECK(doc.findLayer(doc.entities()[0].layerId)->name == "OSIE");
        CHECK(doc.entities()[0].color.byLayer);

        CHECK(isClose(std::get<Circle>(doc.entities()[1].geometry).radius, 2.5));
        CHECK(doc.entities()[1].color == ColorRgb{0, 255, 0});

        const auto& arc = std::get<Arc>(doc.entities()[2].geometry);
        CHECK(isClose(arc.startPoint().x, 10.0, kDxfEps));
        CHECK(isClose(arc.endPoint().y, 10.0, kDxfEps));
    }

    SECTION("unsupported entities are reported") {
        const auto& report = imported->report;
        CHECK(report.importedEntities == 5);
        CHECK(report.skippedEntities == 1);
        CHECK(report.skippedByType.at("INSERT") == 1);
    }
}

TEST_CASE("DXF polylines keep bulges and the closed flag", "[io][dxf]") {
    const auto path = tempPath(u8"poly.dxf");
    opencad2d::core::model::Document doc;
    Polyline open;
    open.vertices = {{{0.0, 0.0}, 1.0}, {{4.0, 0.0}, 0.0}, {{4.0, 4.0}, -0.5}, {{8.0, 4.0}, 0.0}};
    doc.addEntity(open);

    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);

    REQUIRE(imported.has_value());
    requireSameDrawing(doc, imported->document, false, kDxfEps);
    CHECK_FALSE(std::get<Polyline>(imported->document.entities()[0].geometry).closed);
}

TEST_CASE("DXF import of a missing or broken file reports an error", "[io][dxf]") {
    CHECK_FALSE(dxf::makeDxfReader()->readFile(tempPath(u8"missing.dxf")).has_value());

    const auto path = tempPath(u8"broken.dxf");
    writeText(path, "this is not a dxf file");
    CHECK_FALSE(dxf::makeDxfReader()->readFile(path).has_value());
    std::filesystem::remove(path);
}

TEST_CASE("DXF dimensions carry a picture block and valid subclasses", "[io][dxf][dimension]") {
    const auto path = tempPath(u8"wymiary.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(makeSampleDrawing(), path).has_value());
    std::ifstream in{path, std::ios::binary};
    std::string text{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    in.close();
    std::filesystem::remove(path);
    std::erase(text, '\r');

    CHECK(text.find("*D6\n") != std::string::npos);
    CHECK(text.find("*D7\n") == std::string::npos);
    CHECK(text.find("AcDb3PointAngularDimension\n") != std::string::npos);
    // Names where the format wants handles would make the file invalid.
    const auto styles = text.find("AcDbDimStyleTableRecord");
    REQUIRE(styles != std::string::npos);
    CHECK(text.substr(styles, text.find("ENDTAB", styles) - styles).find("\n340\n") == std::string::npos);
}

TEST_CASE("DXF import of dimensions written by other programs", "[io][dxf][dimension]") {
    const auto path = tempPath(u8"obce_wymiary.dxf");
    writeText(path,
        "0\nSECTION\n2\nTABLES\n0\nTABLE\n2\nDIMSTYLE\n70\n2\n"
        "0\nDIMSTYLE\n105\n27\n100\nAcDbDimStyleTableRecord\n2\nStandard\n70\n0\n140\n0.18\n"
        "0\nDIMSTYLE\n105\n28\n100\nAcDbDimStyleTableRecord\n2\nBUDOWA\n70\n0\n40\n50.0\n41\n2.0\n140\n3.0\n142\n1.5\n"
        "78\n8\n271\n0\n278\n44\n0\nENDTAB\n0\nENDSEC\n"
        "0\nSECTION\n2\nENTITIES\n"
        // Angle between two lines, its arc in the sector of 45 degrees.
        "0\nDIMENSION\n8\n0\n100\nAcDbDimension\n2\n*D1\n10\n50.0\n20\n50.0\n11\n0.0\n21\n0.0\n70\n34\n3\nBUDOWA\n"
        "100\nAcDb2LineAngularDimension\n13\n10.0\n23\n0.0\n14\n50.0\n24\n0.0\n15\n10.0\n25\n10.0\n16\n30.0\n26\n10.0\n"
        "0\nDIMENSION\n8\n0\n100\nAcDbDimension\n2\n*D2\n10\n0.0\n20\n500.0\n11\n0.0\n21\n0.0\n70\n32\n1\n<>\n3\nBUDOWA\n"
        "100\nAcDbAlignedDimension\n13\n0.0\n23\n0.0\n14\n1200.0\n24\n0.0\n50\n0.0\n100\nAcDbRotatedDimension\n"
        "0\nENDSEC\n0\nEOF\n"
    );
    const auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(imported.has_value());
    const auto& doc = imported->document;
    REQUIRE(doc.entityCount() == 2);
    // The unused "Standard" stays out.
    REQUIRE(doc.dimensionStyles().styles.size() == 1);

    using opencad2d::core::geometry::Dimension;
    using opencad2d::core::geometry::DimensionArrow;
    CHECK(std::get<Dimension>(doc.entities()[0].geometry).measuredText() == "45°");
    const auto& linear = std::get<Dimension>(doc.entities()[1].geometry);
    CHECK(linear.text.empty());
    CHECK(linear.measuredText() == "1200");
    CHECK(isClose(linear.parts().text.height, 150.0));
    CHECK(linear.style.arrow == DimensionArrow::Oblique);
}
