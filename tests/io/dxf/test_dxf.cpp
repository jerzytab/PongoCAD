#include "../document_compare.hpp"

#include <pongocad/core/model/SlopeStrokes.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Associations.hpp>
#include <pongocad/core/model/HatchBoundary.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace dxf = pongocad::io::dxf;
using pongocad::test::Arc;
using pongocad::test::Circle;
using pongocad::core::model::Document;
using pongocad::core::model::Entity;
namespace core = pongocad::core;
using pongocad::test::ColorRgb;
using pongocad::test::isClose;
using pongocad::test::LineSegment;
using pongocad::test::makeSampleDrawing;
using pongocad::test::Polyline;
using pongocad::test::requireSameDrawing;
using pongocad::test::samePoint;

// DXF stores numbers as text with 16 significant digits and angles in degrees.
constexpr double kDxfEps = 1e-9;

std::filesystem::path tempPath(const std::u8string& name) {
    return std::filesystem::temp_directory_path() / (u8"pongocad_test_" + name);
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

    SECTION("supported entities in order, with a block") {
        REQUIRE(doc.entityCount() == 6);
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

    SECTION("blocks are inserted") {
        CHECK(imported->report.importedEntities == 6);
        CHECK(imported->report.skippedEntities == 0);
        REQUIRE(doc.blocks().size() == 1);
        const auto& insert = std::get<pongocad::core::model::Insert>(doc.entities()[4].geometry);
        CHECK(insert.blockName() == "SRUBA");
        CHECK(isClose(insert.boundingBox().min.x, 3.0));
        CHECK(isClose(insert.boundingBox().max.x, 4.0));
    }
}

TEST_CASE("DXF polylines keep bulges and the closed flag", "[io][dxf]") {
    const auto path = tempPath(u8"poly.dxf");
    pongocad::core::model::Document doc;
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
    CHECK(text.find("*D13\n") == std::string::npos);
    CHECK(text.find("AcDb3PointAngularDimension\n") != std::string::npos);
    // Dimension styles name the handle of their text style.
    const auto textStyle = text.find("AcDbTextStyleTableRecord\n  2\nKreślarski\n"); // not the header
    REQUIRE(textStyle != std::string::npos);
    const auto at = text.rfind("\n  5\n", textStyle) + 5;
    const auto handle = text.substr(at, text.find('\n', at) - at);
    const auto styles = text.find("AcDbDimStyleTableRecord");
    REQUIRE(styles != std::string::npos);
    const auto table = text.substr(styles, text.find("ENDTAB", styles) - styles);
    CHECK(table.find("\n340\n" + handle + "\n") != std::string::npos);
    CHECK(table.find("Kreślarski") == std::string::npos);
    CHECK(text.find("1001\nACAD\n1000\nISOCPEUR\n") != std::string::npos);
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

    using pongocad::core::geometry::Dimension;
    using pongocad::core::geometry::DimensionArrow;
    CHECK(std::get<Dimension>(doc.entities()[0].geometry).measuredText() == "45°");
    const auto& linear = std::get<Dimension>(doc.entities()[1].geometry);
    CHECK(linear.text.empty());
    CHECK(linear.measuredText() == "1200");
    CHECK(isClose(linear.parts().text.height, 150.0));
    CHECK(linear.style.arrow == DimensionArrow::Oblique);
}

TEST_CASE("DXF import of splines written by other programs", "[io][dxf][spline]") {
    using pongocad::core::geometry::Hatch;
    using pongocad::core::geometry::kPi;
    using pongocad::core::geometry::Spline;
    const auto path = tempPath(u8"obce_splajny.dxf");
    // Half a circle of radius 10 as a weighted curve.
    const std::string half = "40\n0.0\n40\n0.0\n40\n0.0\n40\n1.0\n40\n1.0\n40\n2.0\n40\n2.0\n40\n2.0\n";
    writeText(path, "0\nSECTION\n2\nENTITIES\n"
        "0\nSPLINE\n8\n0\n100\nAcDbSpline\n70\n12\n71\n2\n72\n8\n73\n5\n74\n0\n" + half +
        "41\n1.0\n41\n0.7071067811865476\n41\n1.0\n41\n0.7071067811865476\n41\n1.0\n"
        "10\n10.0\n20\n0.0\n30\n0.0\n10\n10.0\n20\n10.0\n30\n0.0\n10\n0.0\n20\n10.0\n30\n0.0\n"
        "10\n-10.0\n20\n10.0\n30\n0.0\n10\n-10.0\n20\n0.0\n30\n0.0\n"
        // Fit points that do not give this curve: it stays, they go.
        "0\nSPLINE\n8\n0\n70\n8\n71\n3\n72\n8\n73\n4\n74\n3\n"
        "40\n0.0\n40\n0.0\n40\n0.0\n40\n0.0\n40\n1.0\n40\n1.0\n40\n1.0\n40\n1.0\n"
        "10\n0.0\n20\n0.0\n10\n0.0\n20\n9.0\n10\n9.0\n20\n9.0\n10\n9.0\n20\n0.0\n"
        "11\n0.0\n21\n0.0\n11\n4.0\n21\n7.0\n11\n9.0\n21\n0.0\n"
        // Fit points alone.
        "0\nSPLINE\n8\n0\n70\n8\n71\n3\n72\n0\n73\n0\n74\n3\n11\n0.0\n21\n0.0\n11\n5.0\n21\n5.0\n11\n10.0\n21\n0.0\n"
        // Fewer knots than needed.
        "0\nSPLINE\n8\n0\n70\n8\n71\n3\n72\n2\n73\n2\n74\n0\n40\n0.0\n40\n1.0\n10\n0.0\n20\n0.0\n10\n5.0\n20\n5.0\n"
        // A half disc: a spline edge (with fit points after it) and a line.
        "0\nHATCH\n8\n0\n10\n0.0\n20\n0.0\n30\n0.0\n2\nSOLID\n70\n1\n71\n0\n91\n1\n92\n1\n93\n2\n"
        "72\n4\n94\n2\n73\n1\n74\n0\n95\n8\n96\n5\n" + half +
        "10\n10.0\n20\n0.0\n42\n1.0\n10\n10.0\n20\n10.0\n42\n0.7071067811865476\n10\n0.0\n20\n10.0\n42\n1.0\n"
        "10\n-10.0\n20\n10.0\n42\n0.7071067811865476\n10\n-10.0\n20\n0.0\n42\n1.0\n97\n1\n11\n0.0\n21\n10.0\n"
        "72\n1\n10\n-10.0\n20\n0.0\n11\n10.0\n21\n0.0\n97\n0\n75\n0\n76\n1\n98\n0\n"
        "0\nENDSEC\n0\nEOF\n");
    const auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(imported.has_value());
    const auto& doc = imported->document;
    REQUIRE(doc.entityCount() == 4);
    CHECK(imported->report.skippedByType.at("SPLINE") == 1);
    const auto splineAt = [&](std::size_t i) { return std::get<Spline>(doc.entities()[i].geometry); };
    CHECK(isClose(splineAt(0).length(), 10.0 * kPi, 1e-6));
    CHECK(splineAt(1).fitPoints.empty());
    CHECK(splineAt(1).controls.size() == 4);
    CHECK(splineAt(2).fitPoints.size() == 3);
    CHECK(splineAt(2).distanceToPoint({5.0, 5.0}) < 1e-9);
    CHECK(isClose(std::get<Hatch>(doc.entities()[3].geometry).area(), 50.0 * kPi, 1e-3));
}

TEST_CASE("DXF import of gradients written by other programs", "[io][dxf][hatch][gradient]") {
    using namespace pongocad::core::geometry;
    const auto path = tempPath(u8"obcy_gradient.dxf");
    const std::string head = "0\nHATCH\n8\n0\n100\nAcDbHatch\n10\n0.0\n20\n0.0\n30\n0.0\n210\n0.0\n220\n0.0\n230\n1.0\n"
        "2\nSOLID\n70\n1\n71\n0\n91\n1\n92\n3\n72\n0\n73\n1\n93\n3\n10\n0.0\n20\n0.0\n10\n9.0\n20\n0.0\n"
        "10\n0.0\n20\n9.0\n97\n0\n75\n0\n76\n1\n98\n1\n10\n1.0\n20\n1.0\n";
    writeText(path, "0\nSECTION\n2\nENTITIES\n"
        + head + "450\n1\n451\n0\n460\n0.785398163397448\n461\n1.0\n452\n0\n462\n1.0\n453\n2\n"
        "463\n0.0\n63\n5\n421\n255\n463\n1.0\n63\n2\n421\n16776960\n470\nINVCYLINDER\n"
        // Only indexed colours, no true ones; a name nobody knows.
        + head + "450\n1\n451\n0\n460\n0.0\n461\n0.0\n452\n0\n462\n0.0\n453\n2\n463\n0.0\n63\n1\n463\n1.0\n63\n3\n470\nWIR\n"
        + head + "450\n0\n451\n0\n460\n0.0\n461\n0.0\n452\n0\n462\n0.0\n453\n0\n470\nLINEAR\n"
        "0\nENDSEC\n0\nEOF\n");
    const auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(imported.has_value());
    const auto& doc = imported->document;
    REQUIRE(doc.entityCount() == 3);
    const auto& first = std::get<Hatch>(doc.entities()[0].geometry);
    CHECK(first.gradient == HatchGradient{GradientShape::Cylinder, {255, 255, 0}, {0, 0, 255}, false});
    CHECK(isClose(first.rotation.degrees(), 45.0, 1e-9));
    CHECK(isClose(first.area(), 40.5));
    CHECK(std::get<Hatch>(doc.entities()[1].geometry).gradient
          == HatchGradient{GradientShape::Linear, {255, 0, 0}, {0, 255, 0}, true});
    CHECK_FALSE(std::get<Hatch>(doc.entities()[2].geometry).gradient);
}

TEST_CASE("DXF import of hatches written by other programs", "[io][dxf][hatch]") {
    using pongocad::core::geometry::Hatch;
    using pongocad::core::geometry::kPi;
    const auto path = tempPath(u8"obce_kreski.dxf");
    const std::string head = "0\nHATCH\n8\n0\n100\nAcDbHatch\n10\n0.0\n20\n0.0\n30\n0.0\n210\n0.0\n220\n0.0\n230\n1.0\n";
    writeText(path, "0\nSECTION\n2\nENTITIES\n"
        // Edges: a square with one side stored backwards and a clockwise half
        // circle (180 to 0 over the top) in place of the upper side; the
        // hole is a whole circle. ANSI31 at scale 2, turned by 30 degrees.
        + head + "2\nANSI31\n70\n0\n71\n0\n91\n2\n92\n1\n93\n4\n"
        "72\n1\n10\n0.0\n20\n0.0\n11\n20.0\n21\n0.0\n"
        "72\n1\n10\n20.0\n20\n20.0\n11\n20.0\n21\n0.0\n"
        "72\n2\n10\n10.0\n20\n20.0\n40\n10.0\n50\n180.0\n51\n360.0\n73\n0\n"
        "72\n1\n10\n0.0\n20\n0.0\n11\n0.0\n21\n20.0\n97\n0\n"
        "92\n16\n93\n1\n72\n2\n10\n10.0\n20\n10.0\n40\n3.0\n50\n0.0\n51\n360.0\n73\n1\n97\n0\n"
        "75\n0\n76\n1\n52\n30.0\n41\n2.0\n77\n0\n78\n1\n"
        "53\n75.0\n43\n1.0\n44\n0.0\n45\n-6.133629\n46\n1.643501\n79\n0\n98\n1\n10\n1.0\n20\n1.0\n"
        // A pattern of its own, two lines with dashes.
        + head + "2\nMOJ_WZOR\n70\n0\n71\n0\n91\n1\n92\n3\n72\n0\n73\n1\n93\n3\n10\n0.0\n20\n0.0\n10\n9.0\n20\n0.0\n"
        "10\n0.0\n20\n9.0\n97\n0\n75\n0\n76\n2\n52\n0.0\n41\n1.0\n77\n0\n78\n2\n"
        "53\n0.0\n43\n0.0\n44\n0.0\n45\n0.0\n46\n2.0\n79\n2\n49\n1.0\n49\n-0.5\n"
        "53\n90.0\n43\n0.0\n44\n0.0\n45\n-2.0\n46\n0.0\n79\n0\n98\n0\n"
        + head + "2\nSOLID\n70\n1\n71\n0\n91\n1\n92\n1\n93\n1\n72\n4\n94\n3\n73\n0\n74\n0\n95\n0\n96\n0\n97\n0\n75\n0\n76\n1\n98\n0\n"
        "0\nLINE\n8\n0\n10\n0.0\n20\n0.0\n11\n5.0\n21\n5.0\n0\nENDSEC\n0\nEOF\n");
    const auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(imported.has_value());
    const auto& doc = imported->document;
    REQUIRE(doc.entityCount() == 3);
    CHECK(imported->report.skippedEntities == 1);

    const auto& square = std::get<Hatch>(doc.entities()[0].geometry);
    REQUIRE(square.loops.size() == 2);
    CHECK(isClose(square.area(), 400.0 + 50.0 * kPi - 9.0 * kPi, 1e-6));
    CHECK(isClose(square.lineSpacing(), 6.35, 1e-4));
    CHECK(isClose(square.pattern.lines[0].angle.degrees(), 45.0));
    CHECK(isClose(square.pattern.lines[0].offset.y, 3.175, 1e-4));

    const auto& own = std::get<Hatch>(doc.entities()[1].geometry);
    CHECK(own.pattern.name == "MOJ_WZOR");
    REQUIRE(own.pattern.lines.size() == 2);
    CHECK(own.pattern.lines[0].dashes == std::vector{1.0, -0.5});
    CHECK(isClose(own.lineSpacing(), 2.0));
}

namespace {

/// A drawing with only the given blocks and entities, each written as
/// "code value" lines.
std::string blocksDxf(std::string_view blocks, std::string_view entities) {
    std::string text = "0 SECTION\n2 BLOCKS\n";
    text += blocks;
    text += "0 ENDSEC\n0 SECTION\n2 ENTITIES\n";
    text += entities;
    text += "0 ENDSEC\n0 EOF\n";
    std::string out;
    std::size_t at = 0;
    while (at < text.size()) {
        const auto end = text.find('\n', at);
        const auto line = text.substr(at, end - at);
        const auto space = line.find(' ');
        out += line.substr(0, space) + "\r\n" + line.substr(space + 1) + "\r\n";
        at = end + 1;
    }
    return out;
}

dxf::ImportResult readText(const std::string& text) {
    // Tests run at the same time, each in its own process.
    const auto path = tempPath(u8"blocks_") += std::to_string(std::random_device{}()) + ".dxf";
    {
        std::ofstream file{path, std::ios::binary};
        file << text;
    }
    auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(imported.has_value());
    return std::move(*imported);
}

constexpr std::string_view kUnitLine =
    "0 BLOCK\n8 0\n2 ODCINEK\n70 0\n10 0.0\n20 0.0\n"
    "0 LINE\n8 0\n62 0\n6 BYBLOCK\n370 -2\n10 0.0\n20 0.0\n11 1.0\n21 0.5\n0 ENDBLK\n8 0\n";

} // namespace

TEST_CASE("DXF block contents marked ByBlock take the look of the insert", "[io][dxf][block]") {
    const auto result = readText(blocksDxf(kUnitLine, "0 INSERT\n8 OPIS\n62 1\n2 ODCINEK\n10 5.0\n20 0.0\n"));
    const auto& doc = result.document;
    REQUIRE(doc.entityCount() == 1);
    const auto parts = pongocad::core::model::partsOf(doc.entities()[0]);
    REQUIRE(parts.size() == 1);
    CHECK(doc.resolveEntityColor(parts[0]) == ColorRgb{255, 0, 0});
    CHECK(doc.findLayer(parts[0].layerId)->name == "OPIS");
    CHECK(parts[0].linetype.isByLayer());
    CHECK(parts[0].lineweight.isByLayer());
}

TEST_CASE("DXF insert arrays, mirrored planes and attributes", "[io][dxf][block]") {
    const auto result = readText(blocksDxf(
        kUnitLine,
        "0 INSERT\n8 0\n2 odcinek\n10 10.0\n20 0.0\n50 90.0\n70 2\n71 3\n44 4.0\n45 5.0\n"
        "0 INSERT\n8 0\n66 1\n2 ODCINEK\n10 -7.0\n20 2.0\n41 2.0\n42 2.0\n50 90.0\n210 0.0\n220 0.0\n230 -1.0\n"
        "0 ATTRIB\n8 0\n10 0.0\n20 0.0\n40 2.5\n1 S235\n2 STAL\n0 SEQEND\n8 0\n"
    ));
    const auto& doc = result.document;
    REQUIRE(doc.entityCount() == 7);
    using pongocad::core::model::Insert;
    // Columns run along the turned x axis, rows across it.
    const auto& last = std::get<Insert>(doc.entities()[5].geometry);
    CHECK(isClose(last.position.x, 0.0));
    CHECK(isClose(last.position.y, 4.0));

    const auto parts = pongocad::core::model::partsOf(doc.entities()[6]);
    const auto& line = std::get<LineSegment>(parts.at(0).geometry);
    CHECK(samePoint(line.start, {7.0, 2.0}, 1e-9));
    CHECK(samePoint(line.end, {8.0, 4.0}, 1e-9));

    CHECK(result.report.importedEntities == 7);
    CHECK(result.report.skippedByType.at("ATTRIB (bez definicji w bloku)") == 1);
}

TEST_CASE("DXF inserts without a usable block are reported", "[io][dxf][block]") {
    const auto result = readText(blocksDxf(
        "0 BLOCK\n8 0\n2 PETLA\n70 0\n10 0.0\n20 0.0\n"
        "0 INSERT\n8 0\n2 PETLA\n10 1.0\n20 0.0\n0 LINE\n8 0\n10 0.0\n20 0.0\n11 1.0\n21 0.0\n0 ENDBLK\n8 0\n",
        "0 INSERT\n8 0\n2 BRAK\n10 0.0\n20 0.0\n0 INSERT\n8 0\n2 PETLA\n10 0.0\n20 0.0\n"
    ));
    CHECK(result.document.entityCount() == 1);
    CHECK(result.document.findBlock("PETLA")->entities.size() == 1);
    CHECK(result.report.skippedByType.at("INSERT (brak bloku)") == 2);
}

namespace {

std::string dxfText(std::initializer_list<const char*> lines) {
    std::string text;
    for (const char* line : lines) {
        text += line;
        text += '\n';
    }
    return text;
}

std::size_t count(const std::string& text, std::string_view what) {
    std::size_t n = 0;
    for (auto at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) {
        ++n;
    }
    return n;
}

} // namespace

TEST_CASE("DXF files describe layouts the way AutoCAD expects", "[io][dxf][layout]") {
    const auto path = tempPath(u8"uklady.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(makeSampleDrawing(), path).has_value());
    std::ifstream in{path, std::ios::binary};
    std::string text{std::istreambuf_iterator<char>{in}, {}};
    in.close();
    std::filesystem::remove(path);
    std::erase(text, '\r');

    CHECK(count(text, "\nACAD_LAYOUT\n") == 1);
    CHECK(count(text, "\nAcDbLayout\n") == 3); // the model and two sheets
    CHECK(count(text, "\nVIEWPORT\n") >= 5);   // each sheet has one for itself
    CHECK(text.contains("\n*Paper_Space0\n"));
    // Every handle belongs to one object, below the next free one.
    std::vector<unsigned long long> handles;
    std::istringstream lines{text};
    std::string code;
    std::string value;
    std::string record;
    unsigned long long next = 0;
    while (std::getline(lines, code) && std::getline(lines, value)) {
        const auto group = std::stoi(code);
        if (group == 0) {
            record = value;
        } else if (group == 5 && record == "SECTION") {
            next = std::stoull(value, nullptr, 16);
        } else if (group == 5 || (group == 105 && record == "DIMSTYLE")) {
            handles.push_back(std::stoull(value, nullptr, 16));
        }
    }
    std::ranges::sort(handles);
    CHECK(std::ranges::adjacent_find(handles) == handles.end());
    REQUIRE_FALSE(handles.empty());
    CHECK(next > handles.back());
}

TEST_CASE("The sheet itself is not a view in layouts that AutoCAD did not number", "[io][dxf][layout]") {
    const auto file = [](const char* first, const char* second) {
        return dxfText({
            "0", "SECTION", "2", "HEADER", "9", "$ACADVER", "1", "AC1021", "0", "ENDSEC",
            "0", "SECTION", "2", "TABLES", "0", "TABLE", "2", "BLOCK_RECORD", "70", "1",
            "0", "BLOCK_RECORD", "5", "1B", "100", "AcDbSymbolTableRecord", "100", "AcDbBlockTableRecord", "2", "*Paper_Space0",
            "0", "ENDTAB", "0", "ENDSEC",
            "0", "SECTION", "2", "BLOCKS",
            "0", "BLOCK", "5", "1C", "330", "1B", "100", "AcDbEntity", "8", "0", "100", "AcDbBlockBegin", "2", "*Paper_Space0", "70", "0",
            "10", "0", "20", "0", "30", "0", "3", "*Paper_Space0", "1", "",
            "0", "VIEWPORT", "5", "51", "100", "AcDbEntity", "67", "1", "8", "0", "100", "AcDbViewport",
            "10", "5", "20", "4", "30", "0", "40", "10", "41", "8", "68", first, "69", first, "12", "5", "22", "4",
            "16", "0", "26", "0", "36", "1", "17", "0", "27", "0", "37", "0", "45", "8", "51", "0",
            "0", "VIEWPORT", "5", "52", "100", "AcDbEntity", "67", "1", "8", "0", "100", "AcDbViewport",
            "10", "5", "20", "4", "30", "0", "40", "6", "41", "4", "68", second, "69", second, "12", "100", "22", "50",
            "16", "0", "26", "0", "36", "1", "17", "10", "27", "0", "37", "0", "45", "200", "51", "0",
            "0", "ENDBLK", "5", "1D", "100", "AcDbEntity", "8", "0", "100", "AcDbBlockEnd", "0", "ENDSEC",
            "0", "SECTION", "2", "OBJECTS",
            "0", "LAYOUT", "5", "60", "330", "1A", "100", "AcDbPlotSettings",
            "40", "0", "41", "0", "42", "0", "43", "0", "44", "210", "45", "297", "72", "1", "73", "0",
            "100", "AcDbLayout", "1", "Arkusz", "71", "1", "330", "1B",
            "0", "ENDSEC", "0", "EOF",
        });
    };
    for (const auto& text : {file("0", "0"), file("1", "2")}) { // as AutoCAD and as other programs
        const auto imported = readText(text);
        REQUIRE(imported.document.entityCount() == 1);
        CHECK(isClose(std::get<pongocad::core::model::SheetView>(imported.document.entities()[0].geometry).height, 4.0));
    }
}

TEST_CASE("Files that LibreDWG makes of DWG files are completed", "[io][dxf][dwg]") {
    const std::string text = dxfText({
        "999", "LibreDWG 0.15.9686",
        "0", "SECTION", "2", "HEADER", "9", "$ACADVER", "1", "AC1021", "0", "ENDSEC",
        "0", "SECTION", "2", "TABLES", "0", "TABLE", "2", "BLOCK_RECORD", "70", "1",
        "0", "BLOCK_RECORD", "5", "A1", "100", "AcDbSymbolTableRecord", "100", "AcDbBlockTableRecord", "2", "STARY",
        "102", "{BLKREFS", "331", "A5", "102", "}",
        "0", "ENDTAB", "0", "ENDSEC",
        "0", "SECTION", "2", "BLOCKS",
        "0", "BLOCK", "5", "A2", "330", "A1", "100", "AcDbEntity", "8", "0", "100", "AcDbBlockBegin", "2", "STARY", "70", "0",
        "10", "0", "20", "0", "30", "0", "3", "STARY", "1", "",
        "0", "LINE", "5", "A3", "100", "AcDbEntity", "8", "0", "100", "AcDbLine",
        "10", "0.0", "20", "0.0", "30", "0.0", "11", "1.0", "21", "0.0", "31", "0.0",
        "0", "ENDBLK", "5", "A4", "100", "AcDbEntity", "8", "0", "100", "AcDbBlockEnd", "0", "ENDSEC",
        "0", "SECTION", "2", "ENTITIES",
        "0", "INSERT", "5", "A5", "100", "AcDbEntity", "8", "0", "100", "AcDbBlockReference", "2", "NOWY",
        "10", "5", "20", "5", "30", "0",
        "0", "ENDSEC", "0", "EOF",
    });
    const auto imported = readText(text);
    CHECK(imported.report.skippedEntities == 0);
    CHECK(imported.document.findBlock("NOWY") != nullptr); // the name in the insert
    CHECK(imported.document.findBlock("STARY") == nullptr);
    REQUIRE(imported.document.entityCount() == 1);
    // Files of other programs are left alone.
    CHECK(readText(text.substr(text.find("0\nSECTION"))).report.skippedEntities == 1);
}

TEST_CASE("DXF layouts written by other programs", "[io][dxf][layout]") {
    // A4 landscape fed in portrait, inches, margins; one plain and one 3D view.
    const auto path = tempPath(u8"obcy_uklad.dxf");
    writeText(path, dxfText({
        "0", "SECTION", "2", "HEADER", "9", "$ACADVER", "1", "AC1021", "0", "ENDSEC",
        "0", "SECTION", "2", "TABLES",
        "0", "TABLE", "2", "BLOCK_RECORD", "70", "1",
        "0", "BLOCK_RECORD", "5", "1B", "100", "AcDbSymbolTableRecord", "100", "AcDbBlockTableRecord", "2", "*Paper_Space",
        "0", "ENDTAB", "0", "ENDSEC",
        "0", "SECTION", "2", "ENTITIES",
        "0", "LINE", "5", "50", "100", "AcDbEntity", "67", "1", "8", "0", "100", "AcDbLine",
        "10", "0.0", "20", "0.0", "30", "0.0", "11", "1.0", "21", "0.0", "31", "0.0",
        "0", "VIEWPORT", "5", "51", "100", "AcDbEntity", "67", "1", "8", "0", "100", "AcDbViewport",
        "10", "5", "20", "4", "30", "0", "40", "10", "41", "8", "68", "1", "69", "1", "12", "5", "22", "4",
        "16", "0", "26", "0", "36", "1", "17", "0", "27", "0", "37", "0", "45", "8", "51", "0",
        "0", "VIEWPORT", "5", "52", "100", "AcDbEntity", "67", "1", "8", "0", "100", "AcDbViewport",
        "10", "5", "20", "4", "30", "0", "40", "6", "41", "4", "68", "2", "69", "2", "12", "100", "22", "50",
        "16", "0", "26", "0", "36", "1", "17", "10", "27", "0", "37", "0", "45", "200", "51", "0",
        "0", "VIEWPORT", "5", "53", "100", "AcDbEntity", "67", "1", "8", "0", "100", "AcDbViewport",
        "10", "5", "20", "4", "30", "0", "40", "1", "41", "1", "68", "3", "69", "3", "12", "0", "22", "0",
        "16", "1", "26", "-1", "36", "1", "17", "0", "27", "0", "37", "0", "45", "10", "51", "0",
        "0", "ENDSEC",
        "0", "SECTION", "2", "OBJECTS",
        "0", "LAYOUT", "5", "60", "330", "1A", "100", "AcDbPlotSettings",
        "40", "5", "41", "7", "42", "6", "43", "8", "44", "210", "45", "297", "72", "0", "73", "1", "7", "monochrome.ctb",
        "100", "AcDbLayout", "1", "Arkusz", "71", "1", "330", "1B",
        "0", "ENDSEC", "0", "EOF",
    }));
    const auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(imported.has_value());
    const auto& doc = imported->document;

    REQUIRE(doc.layouts().size() == 1);
    const auto& layout = doc.layouts().front();
    CHECK(layout.name == "Arkusz");
    CHECK(isClose(layout.width, 297.0));
    CHECK(isClose(layout.height, 210.0));
    CHECK(layout.monochrome);
    REQUIRE(doc.entityCount() == 2);
    CHECK(doc.computeExtents(pongocad::core::model::SpaceId::model()).isValid() == false);
    const auto& line = std::get<LineSegment>(doc.entities()[0].geometry);
    // Turned a quarter counter-clockwise: its left edge is at the bottom of the paper.
    CHECK(samePoint(line.start, {7.0, 6.0}, 1e-9));
    CHECK(isClose(line.length(), 25.4));
    const auto& view = std::get<pongocad::core::model::SheetView>(doc.entities()[1].geometry);
    CHECK(isClose(view.width, 6 * 25.4));
    CHECK(samePoint(view.viewCenter, {110.0, 50.0}, 1e-9));
    CHECK(isClose(view.scale, 4 * 25.4 / 200.0));
    CHECK_FALSE(imported->report.skippedByType.empty()); // the 3D view
}

namespace {

/// As AutoCAD writes it: in a definition group 73 is the length of the field
/// and 74 the vertical alignment.
constexpr std::string_view kLabel =
    "0 BLOCK\n8 0\n2 METKA\n70 2\n10 0.0\n20 0.0\n"
    "0 ATTDEF\n8 0\n100 AcDbText\n10 0.0\n20 0.0\n40 2.5\n1 %%c5\n72 1\n11 4.0\n21 1.0\n"
    "100 AcDbAttributeDefinition\n3 Podaj otw\\U+00F3r:\n2 OTWOR\n70 8\n73 12\n74 2\n"
    "0 ATTDEF\n8 0\n10 0.0\n20 -4.0\n40 1.0\n1 PN-EN\n3 \n2 NORMA\n70 2\n"
    "0 ATTDEF\n8 0\n10 0.0\n20 -8.0\n40 1.0\n1 \n3 Cena\n2 CENA\n70 1\n"
    "0 ENDBLK\n8 0\n";

std::string contentOf(const std::filesystem::path& path) {
    std::ifstream in{path, std::ios::binary};
    return {std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
}

/// Records of a DXF as "TYPE" and their groups as "code=value".
std::vector<std::vector<std::string>> recordsOf(const std::string& dxf) {
    std::istringstream in{dxf};
    std::vector<std::vector<std::string>> out;
    const auto trimmed = [](std::string s) {
        s.erase(0, s.find_first_not_of(' '));
        s.erase(s.find_last_not_of("\r") + 1);
        return s;
    };
    for (std::string code, value; std::getline(in, code) && std::getline(in, value);) {
        if (trimmed(code) == "0") {
            out.push_back({trimmed(value)});
        } else if (!out.empty()) { // the file may begin with a comment
            out.back().push_back(trimmed(code) + "=" + trimmed(value));
        }
    }
    return out;
}

} // namespace

TEST_CASE("DXF attributes of AutoCAD are read", "[io][dxf][block][attribute]") {
    const auto result = readText(blocksDxf(
        kLabel,
        "0 INSERT\n8 0\n66 1\n2 METKA\n10 10.0\n20 0.0\n"
        "0 ATTRIB\n8 0\n10 10.0\n20 0.0\n40 2.5\n1 %%c12\n2 OTWOR\n70 0\n100 AcDbXrecord\n1 nie to\n2 ani to\n"
        "0 ATTRIB\n8 0\n10 10.0\n20 0.0\n40 2.5\n1 15 z\\U+0142\n2 CENA\n70 1\n0 SEQEND\n8 0\n"
        "0 INSERT\n8 0\n66 1\n2 METKA\n10 20.0\n20 0.0\n70 2\n44 5.0\n"
        "0 ATTRIB\n8 0\n10 10.0\n20 0.0\n40 2.5\n1 A\n2 otwor\n70 0\n0 SEQEND\n8 0\n"
        "0 TEXT\n8 0\n10 0.0\n20 0.0\n40 2.5\n1 zwykly\n"
    ));
    using pongocad::core::geometry::Text;
    using pongocad::core::model::Insert;
    const auto& doc = result.document;
    CHECK(result.report.skippedEntities == 0);
    REQUIRE(doc.entityCount() == 4);

    const auto& contents = doc.findBlock("METKA")->entities;
    REQUIRE(contents.size() == 3);
    const auto& hole = std::get<Text>(contents[0].geometry);
    CHECK(hole.content == "OTWOR");
    REQUIRE(hole.attribute.has_value());
    CHECK(hole.attribute->prompt == "Podaj otwór:");
    CHECK(hole.attribute->defaultValue == "Ø5");
    CHECK_FALSE(hole.attribute->hidden);
    CHECK(hole.alignV == pongocad::core::geometry::TextAlignV::Middle);
    CHECK(samePoint(hole.position, {4.0, 1.0}, 1e-9));
    const auto& norm = std::get<Text>(contents[1].geometry); // constant: an ordinary text
    CHECK(norm.content == "PN-EN");
    CHECK_FALSE(norm.attribute.has_value());
    CHECK(std::get<Text>(contents[2].geometry).attribute->hidden);

    using Values = std::vector<pongocad::core::model::AttributeValue>;
    CHECK(std::get<Insert>(doc.entities()[0].geometry).attributes == Values{{"OTWOR", "Ø12"}, {"CENA", "15 zł"}});
    CHECK(std::get<Insert>(doc.entities()[1].geometry).attributes == Values{{"otwor", "A"}});
    CHECK(std::get<Insert>(doc.entities()[2].geometry).attributes == Values{{"otwor", "A"}}); // a whole array
    CHECK(std::get<Text>(doc.entities()[3].geometry).content == "zwykly");
}

TEST_CASE("DXF attributes in the code page of an old file", "[io][dxf][block][attribute]") {
    // "POKÓJ" and "Łazienka" in windows-1250.
    const std::string file = "  0\r\nSECTION\r\n  2\r\nHEADER\r\n  9\r\n$ACADVER\r\n  1\r\nAC1015\r\n  9\r\n$DWGCODEPAGE\r\n"
                             "  3\r\nANSI_1250\r\n  0\r\nENDSEC\r\n"
        + blocksDxf(
            "0 BLOCK\n8 0\n2 B\n70 2\n10 0.0\n20 0.0\n"
            "0 ATTDEF\n8 0\n10 0.0\n20 0.0\n40 1.0\n1 \n3 Jaki?\n2 POK\xD3J\n70 0\n0 ENDBLK\n8 0\n",
            "0 INSERT\n8 0\n66 1\n2 B\n10 0.0\n20 0.0\n"
            "0 ATTRIB\n8 0\n10 0.0\n20 0.0\n40 1.0\n1 \xA3" "azienka\n2 POK\xD3J\n70 0\n0 SEQEND\n8 0\n"
        );
    const auto result = readText(file);
    REQUIRE(result.document.entityCount() == 1);
    const auto parts = pongocad::core::model::partsOf(result.document.entities()[0]);
    REQUIRE(parts.size() == 1);
    CHECK(std::get<pongocad::core::geometry::Text>(parts[0].geometry).content == "Łazienka");
}

TEST_CASE("DXF attributes are written the way AutoCAD wants them", "[io][dxf][block][attribute]") {
    const auto path = tempPath(u8"attributes.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(makeSampleDrawing(), path).has_value());
    const auto text = contentOf(path);
    std::filesystem::remove(path);
    CHECK(text.find('\x1e') == std::string::npos);
    CHECK(text.find('\x1f') == std::string::npos);

    const auto records = recordsOf(text);
    const auto has = [](const std::vector<std::string>& record, std::string_view group) {
        return std::ranges::contains(record, group);
    };
    const auto handleOf = [](const std::vector<std::string>& record) {
        const auto it = std::ranges::find_if(record, [](const auto& g) { return g.starts_with("5="); });
        return it != record.end() ? it->substr(2) : std::string{};
    };
    std::size_t definitions = 0;
    std::size_t labelled = 0;
    std::vector<std::string> handles;
    for (std::size_t i = 0; i < records.size(); ++i) {
        const auto& record = records[i];
        if (record[0] == "ATTDEF" || record[0] == "ATTRIB" || record[0] == "SEQEND") {
            handles.push_back(handleOf(record));
            CHECK_FALSE(handles.back().empty());
        }
        if (record[0] == "BLOCK" && has(record, "2=Metka")) {
            CHECK(has(record, "70=2"));
        } else if (record[0] == "ATTDEF") {
            ++definitions;
            CHECK(has(record, "100=AcDbAttributeDefinition"));
            CHECK(std::ranges::count(record, "100=AcDbText") == 1);
        } else if (record[0] == "INSERT") {
            CHECK(has(record, "66=1") == has(record, "2=Metka"));
            if (!has(record, "2=Metka")) {
                CHECK(records[i + 1][0] != "ATTRIB");
                continue;
            }
            ++labelled;
            REQUIRE(records[i + 1][0] == "ATTRIB");
            REQUIRE(records[i + 2][0] == "ATTRIB");
            CHECK(records[i + 3][0] == "SEQEND");
            CHECK(has(records[i + 1], "2=NUMER"));
            CHECK(has(records[i + 1], "70=0"));
            CHECK(has(records[i + 1], "74=2")); // middle
            CHECK(has(records[i + 2], "70=1")); // hidden
            for (std::size_t k = 1; k <= 3; ++k) {
                CHECK(has(records[i + k], "330=" + handleOf(record)));
            }
        }
    }
    CHECK(definitions == 2);
    CHECK(labelled == 4); // model, two sheets, inside a block
    std::ranges::sort(handles);
    CHECK(std::ranges::adjacent_find(handles) == handles.end());
}

TEST_CASE("Tables of AutoCAD are read, others keep their picture", "[io][dxf][table]") {
    // Two columns under a title; the block holds what AutoCAD drew.
    const auto fileWith = [](const std::string& shown, const std::string& merged) {
        std::string text = "0\nSECTION\n2\nHEADER\n9\n$ACADVER\n1\nAC1021\n0\nENDSEC\n0\nSECTION\n2\nBLOCKS\n"
            "0\nBLOCK\n8\n0\n2\n*T7\n70\n1\n10\n0.0\n20\n0.0\n30\n0.0\n3\n*T7\n";
        const auto line = [&](double x1, double y1, double x2, double y2) {
            text += std::format("0\nLINE\n8\n0\n10\n{}\n20\n{}\n30\n0.0\n11\n{}\n21\n{}\n31\n0.0\n", x1, y1, x2, y2);
        };
        const auto note = [&](double x, double y, const std::string& content) {
            text += std::format("0\nMTEXT\n8\n0\n10\n{}\n20\n{}\n30\n0.0\n40\n2.5\n71\n5\n1\n{}\n", x, y, content);
        };
        line(0, 0, 50, 0);
        line(0, -20, 50, -20);
        line(0, 0, 0, -20);
        line(50, 0, 50, -20);
        note(25, -5, "Tytu\\U+0142");
        note(10, -15, "Poz.");
        note(35, -15, shown);
        text += "0\nENDBLK\n8\n0\n0\nENDSEC\n0\nSECTION\n2\nENTITIES\n"
            "0\nACAD_TABLE\n5\nA1\n100\nAcDbEntity\n8\nTABELE\n100\nAcDbBlockReference\n2\n*T7\n"
            "10\n100.0\n20\n50.0\n30\n0.0\n100\nAcDbTable\n280\n0\n342\n8A\n343\nB2\n11\n0.0\n21\n1.0\n31\n0.0\n"
            "90\n22\n91\n2\n92\n2\n93\n0\n141\n10.0\n141\n10.0\n142\n20.0\n142\n30.0\n"
            "171\n1\n172\n0\n173\n0\n174\n0\n175\n2\n176\n1\n91\n262145\n178\n0\n145\n0.0\n"
            "301\nCELL_VALUE\n93\n6\n90\n4\n1\n{\\fArial|b1;Tytu\\U+0142}\n94\n0\n300\n\n302\n{\\fArial|b1;Tytu\\U+0142}\n304\nACVALUE_END\n"
            "171\n1\n172\n0\n173\n1\n174\n0\n175\n0\n176\n0\n91\n0\n178\n0\n145\n0.0\n"
            "171\n1\n172\n0\n173\n0\n174\n0\n175\n1\n176\n" + merged + "\n91\n0\n178\n0\n145\n0.0\n170\n5\n1\nPoz.\n"
            "171\n1\n172\n0\n173\n0\n174\n0\n175\n1\n176\n1\n91\n0\n178\n0\n145\n0.0\n170\n5\n"
            "301\nCELL_VALUE\n93\n0\n90\n2\n140\n12.5\n94\n0\n300\n%lu2\n302\n12.50\n304\nACVALUE_END\n"
            "0\nENDSEC\n0\nEOF\n";
        const auto stamp = std::random_device{}();
        const auto path = std::filesystem::temp_directory_path() / std::format("pongocad_test_table_{}.dxf", stamp);
        writeText(path, text);
        auto result = dxf::makeDxfReader()->readFile(path);
        std::filesystem::remove(path);
        REQUIRE(result.has_value());
        REQUIRE(result->document.entityCount() == 1);
        return std::move(*result);
    };
    namespace geo = pongocad::core::geometry;
    const auto read = fileWith("12.50", "1");
    const auto& entity = read.document.entities()[0];
    REQUIRE(std::holds_alternative<geo::Table>(entity.geometry));
    const auto& table = std::get<geo::Table>(entity.geometry);
    CHECK(read.document.findLayer(entity.layerId)->name == "TABELE");
    CHECK(samePoint(table.position, {100.0, 50.0}, 1e-9));
    CHECK(isClose(table.rotation.degrees(), 90.0));
    CHECK(table.title);
    CHECK(table.style.align == geo::TextAlignH::Center);
    CHECK(read.document.findTableStyle(table.style.name) != nullptr);
    CHECK(isClose(table.textHeight(), 2.5));
    CHECK(table.columns == std::vector{20.0, 30.0});
    CHECK(table.cells == std::vector<std::string>{"Tytuł", "", "Poz.", "12.50"});
    CHECK(read.document.blocks().empty());

    // The picture says something else, or the merged cells make no sense.
    for (const auto& other : {fileWith("inne", "1"), fileWith("12.50", "2")}) {
        CHECK(std::holds_alternative<pongocad::core::model::Insert>(other.document.entities()[0].geometry));
        CHECK(other.document.blocks().size() == 1);
    }
}

TEST_CASE("Tables of any size come back from DXF", "[io][dxf][table]") {
    namespace geo = pongocad::core::geometry;
    pongocad::core::model::Document doc;
    auto table = geo::Table::make(12, 300, 30.0, 6.0);
    for (std::size_t i = 0; i < table.cells.size(); ++i) {
        table.cells[i] = std::format("Pozycja nr {} żółć", i);
    }
    table.cell(299, 11) = "=SUMA(A1:A2;2)";
    table.merge({10, 3, 2, 4});
    doc.addEntity(table);
    auto blank = geo::Table::make(20, 500, 30.0, 6.0); // hardly any text, no lines
    blank.style.name = "Bez linii";
    blank.style.borders = geo::TableBorders::None;
    blank.cell(250, 3) = "x";
    doc.addEntity(blank);
    const auto path = std::filesystem::temp_directory_path() / std::format("pongocad_test_table_{}.dxf", std::random_device{}());
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    // No object may carry more than 16 kB.
    std::ifstream in{path, std::ios::binary};
    std::size_t carried = 0;
    std::size_t most = 0;
    for (std::string code, value; std::getline(in, code) && std::getline(in, value);) {
        const int number = std::stoi(code);
        carried = number == 0 ? 0 : number >= 1000 ? carried + value.size() + 3 : carried;
        most = std::max(most, carried);
    }
    in.close();
    CHECK(most > 10'000);
    CHECK(most <= 16'383);
    const auto again = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(again.has_value());
    REQUIRE(again->document.entityCount() == 2);
    for (std::size_t i = 0; i < 2; ++i) {
        const auto* read = std::get_if<geo::Table>(&again->document.entities()[i].geometry);
        REQUIRE(read != nullptr);
        CHECK(read->cells == (i == 0 ? table : blank).cells);
        CHECK(read->merged == (i == 0 ? table : blank).merged);
    }
    CHECK(again->document.blocks().empty());
}

TEST_CASE("A table goes out as an insert of its picture", "[io][dxf][table]") {
    namespace geo = pongocad::core::geometry;
    pongocad::core::model::Document doc;
    auto table = geo::Table::make(2, 2, 30.0, 6.0);
    table.cell(0, 1) = "koniec ze spacją ";
    doc.addEntity(table);
    const auto path = std::filesystem::temp_directory_path() / std::format("pongocad_test_table_{}.dxf", std::random_device{}());
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    std::ifstream in{path, std::ios::binary};
    std::string text{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    in.close();
    CHECK(text.find('\x1e') == std::string::npos);
    CHECK(text.find("AcDbRegAppTableRecord") != std::string::npos);
    CHECK(text.find("PONGOCAD") != text.rfind("PONGOCAD")); // registered and used
    const auto again = dxf::makeDxfReader()->readFile(path);
    REQUIRE(again.has_value());
    CHECK(std::get<geo::Table>(again->document.entities()[0].geometry).cells == table.cells);
    auto old = text; // from when the program was called MicroCAD
    for (auto at = old.find("PONGOCAD"); at != std::string::npos; at = old.find("PONGOCAD")) {
        old.replace(at, 8, "MICROCAD");
    }
    const auto fromOld = readText(old);
    CHECK(std::get<geo::Table>(fromOld.document.entities()[0].geometry).cells == table.cells);

    // The picture changed elsewhere wins over the old cells.
    const auto shown = text.find("koniec"); // in the block, before the entities
    text.replace(shown, 6, "poczet");
    writeText(path, text);
    const auto changed = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(changed.has_value());
    CHECK(std::holds_alternative<pongocad::core::model::Insert>(changed->document.entities()[0].geometry));
}

TEST_CASE("Dimensions and hatches still follow after DXF", "[io][dxf][links]") {
    namespace model = pongocad::core::model;
    namespace geo = pongocad::core::geometry;
    model::Document doc;
    const auto add = [&](model::EntityGeometry g) {
        const auto id = doc.addEntity(std::move(g));
        doc.setLinks(id, model::linksOf(doc, *doc.findEntity(id)));
    };
    add(Circle{{5, 3}, 1});
    add(Polyline::makeRectangle({0, 0}, {10, 6}));
    geo::Dimension d;
    d.first = {0, 6};
    d.second = {10, 6};
    d.linePoint = {10, 9};
    add(d);
    geo::Hatch hatch;
    hatch.loops = {Polyline::makeRectangle({0, 0}, {10, 6}), *model::boundaryCurve(Circle{{5, 3}, 1})};
    hatch.pattern = *geo::findHatchPattern("ANSI31");
    add(hatch);
    doc.addEntity(d); // on the same corners, but free
    REQUIRE(doc.entities()[3].links);

    const auto path = tempPath(u8"links.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    auto result = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(result.has_value());
    const auto& back = result->document.entities();
    REQUIRE(back.size() == 5); // the hatch comes first: it is drawn under the others
    REQUIRE(back[3].links);
    CHECK(back[3].links->points[0]->object == back[2].id);
    REQUIRE(back[0].links);
    CHECK(back[0].links->boundary == std::vector{back[1].id, back[2].id});
    CHECK_FALSE(back[4].links);
}

TEST_CASE("DXF keeps a dimension style that replaced the default one", "[io][dxf][styles]") {
    const auto path = tempPath(u8"plan_style.dxf");
    pongocad::core::model::Document doc;
    auto styles = doc.dimensionStyles();
    styles.styles[0].name = "Plan";
    doc.setDimensionStyles(styles, {{"ISO-25", "Plan"}});
    pongocad::core::geometry::Dimension dimension;
    dimension.second = {40.0, 0.0};
    dimension.linePoint = {20.0, 10.0};
    dimension.style = styles.styles[0];
    doc.addEntity(dimension);

    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(imported.has_value());
    REQUIRE(imported->document.dimensionStyles().styles.size() == 1);
    CHECK(imported->document.dimensionStyles().styles[0].name == "Plan");
}

TEST_CASE("DXF construction lines", "[io][dxf]") {
    using pongocad::core::geometry::ConstructionLine;
    pongocad::core::model::Document doc;
    doc.addEntity(ConstructionLine{{5, 5}, {0.6, 0.8}, false});
    doc.addEntity(ConstructionLine{{1, 2}, {0, -1}, true});
    const auto path = tempPath(u8"prosta.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto back = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(back.has_value());
    CHECK(back->report.skippedEntities == 0);
    requireSameDrawing(doc, back->document, false, kDxfEps);

    // As AutoCAD 2027 writes them, and one seen end-on.
    const auto entity = [](const char* name, const char* sub, const char* direction) {
        return std::string{"0\n"} + name + "\n5\n2D9\n100\nAcDbEntity\n8\n0\n100\n" + sub
            + "\n10\n5.0\n20\n5.0\n30\n0.0\n" + direction;
    };
    writeText(path, "0\nSECTION\n2\nENTITIES\n"
        + entity("XLINE", "AcDbXline", "11\n0.894427190999916\n21\n0.4472135954999581\n31\n0.0\n")
        + entity("RAY", "AcDbRay", "11\n0.6000000000000001\n21\n0.8\n31\n0.0\n")
        + entity("XLINE", "AcDbXline", "11\n0.0\n21\n0.0\n31\n1.0\n") + "0\nENDSEC\n0\nEOF\n");
    const auto made = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(made.has_value());
    REQUIRE(made->document.entityCount() == 2);
    CHECK(made->report.skippedEntities == 1);
    CHECK_FALSE(std::get<ConstructionLine>(made->document.entities()[0].geometry).ray);
    CHECK(std::get<ConstructionLine>(made->document.entities()[1].geometry).ray);
}

TEST_CASE("DXF layers refer to a plot style that is there", "[io][dxf]") {
    auto doc = makeSampleDrawing();
    const auto path = tempPath(u8"styl_wydruku.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    std::string text;
    {
        std::ifstream in{path, std::ios::binary};
        text.assign(std::istreambuf_iterator<char>{in}, {});
    }
    std::filesystem::remove(path);
    std::erase(text, '\r');
    CHECK(text.find("390\nF\n") != std::string::npos);
    CHECK(text.find("ACAD_PLOTSTYLENAME\n350\nE\n") != std::string::npos);
    CHECK(text.find("ACDBPLACEHOLDER\n  5\nF\n") != std::string::npos);
    CHECK(text.find("\n  5\nE\n") == text.rfind("\n  5\nE\n"));
    CHECK(text.find("\n  5\nF\n") == text.rfind("\n  5\nF\n"));
}

TEST_CASE("DXF header: units as AutoCAD writes them", "[io][dxf][units]") {
    using namespace pongocad::core::model;
    const auto path = tempPath(u8"units.dxf");
    const auto read = [&](const std::string& header) {
        writeText(path, "0\nSECTION\n2\nHEADER\n9\n$ACADVER\n1\nAC1015\n" + header + "0\nENDSEC\n0\nEOF\n");
        const auto imported = dxf::makeDxfReader()->readFile(path);
        std::filesystem::remove(path);
        REQUIRE(imported.has_value());
        return imported->document.units();
    };
    // Grads, clockwise, from the North, in metres.
    CHECK(read("9\n$LUNITS\n70\n2\n9\n$LUPREC\n70\n4\n9\n$AUNITS\n70\n2\n9\n$AUPREC\n70\n0\n9\n$ANGBASE\n50\n90.0\n"
               "9\n$ANGDIR\n70\n1\n9\n$INSUNITS\n70\n6\n")
          == DrawingUnits{LengthFormat::Decimal, 4, AngleFormat::Grads, 0, true, 90.0, 6});
    // What makes no sense is passed over.
    CHECK(read("9\n$LUNITS\n70\n77\n9\n$AUPREC\n70\n-3\n9\n$INSUNITS\n70\n1\n") == DrawingUnits{.insertUnit = 1});
    CHECK(read("") == DrawingUnits{.insertUnit = 0});
}

namespace {

/// "L" for a line, "C" for a circle, "H" for a hatch: the first drawn comes first.
std::string drawnOrder(const std::vector<Entity>& entities) {
    std::string out;
    for (const auto& entity : entities) {
        out += std::holds_alternative<core::geometry::Hatch>(entity.geometry) ? 'H'
            : std::holds_alternative<Circle>(entity.geometry)                 ? 'C'
                                                                              : 'L';
    }
    return out;
}

} // namespace

TEST_CASE("DXF keeps the draw order, also of hatches and in blocks", "[io][dxf][draworder]") {
    namespace model = core::model;
    Document doc;
    const auto line = doc.addEntity(LineSegment{{0, 0}, {10, 0}});
    core::geometry::Hatch hatch;
    hatch.loops.push_back(Polyline::makeRectangle({0, 0}, {10, 10}));
    const auto fill = doc.addEntity(hatch);
    const auto circle = doc.addEntity(Circle{{5, 5}, 2});
    const auto path = tempPath(u8"kolejnosc.dxf");
    const auto again = [&] {
        REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
        auto imported = dxf::makeDxfReader()->readFile(path);
        REQUIRE(imported.has_value());
        return imported->document;
    };
    CHECK(drawnOrder(model::copiesInDrawOrder(again())) == "HLC");

    const std::vector under{line};
    doc.setDrawPlaces(model::placesAfterMove(doc, std::vector{fill}, model::DrawMove::Above, under));
    doc.setDrawPlaces(model::placesAfterMove(doc, std::vector{circle}, model::DrawMove::Back));
    CHECK(drawnOrder(model::copiesInDrawOrder(doc)) == "CLH");
    doc.defineBlock(model::makeBlock("Znak", {}, model::copiesInDrawOrder(doc)));
    const auto back = again();
    CHECK(drawnOrder(model::copiesInDrawOrder(back)) == "CLH");
    REQUIRE(back.findBlock("Znak"));
    CHECK(drawnOrder(back.findBlock("Znak")->entities) == "CLH");
    CHECK(back.findBlock("Znak")->entities.back().ordered);
}

TEST_CASE("DXF import follows the SORTENTSTABLE of AutoCAD", "[io][dxf][draworder]") {
    // As AutoCAD 2027 wrote it after DRAWORDER: 2D9 and 2DC traded places.
    const std::string sorted =
        "0\nSORTENTSTABLE\n5\n2DD\n330\n1CE\n100\nAcDbSortentsTable\n330\n1F\n331\n2D9\n5\n2DC\n331\n2DC\n5\n2D9\n";
    const auto line = [](const std::string& handle, int y) {
        return "0\nLINE\n5\n" + handle + "\n330\n1F\n100\nAcDbEntity\n8\n0\n100\nAcDbLine\n10\n0\n20\n" + std::to_string(y)
            + "\n30\n0\n11\n10\n21\n" + std::to_string(y) + "\n31\n0\n";
    };
    const auto path = tempPath(u8"sortents.dxf");
    writeText(path, "0\nSECTION\n2\nHEADER\n9\n$ACADVER\n1\nAC1021\n0\nENDSEC\n"
                    "0\nSECTION\n2\nTABLES\n0\nTABLE\n2\nBLOCK_RECORD\n5\n1\n100\nAcDbSymbolTable\n70\n1\n"
                    "0\nBLOCK_RECORD\n5\n1F\n330\n1\n100\nAcDbSymbolTableRecord\n100\nAcDbBlockTableRecord\n2\n*Model_Space\n"
                    "0\nENDTAB\n0\nENDSEC\n0\nSECTION\n2\nENTITIES\n"
                    + line("2D9", 0) + line("2DA", 1) + line("2DB", 2) + line("2DC", 3) + line("2DE", 4)
                    + "0\nENDSEC\n0\nSECTION\n2\nOBJECTS\n" + sorted + "0\nENDSEC\n0\nEOF\n");
    const auto imported = dxf::makeDxfReader()->readFile(path);
    REQUIRE(imported.has_value());
    std::vector<double> heights;
    for (const auto& entity : core::model::copiesInDrawOrder(imported->document)) {
        heights.push_back(std::get<LineSegment>(entity.geometry).start.y);
    }
    CHECK(heights == std::vector<double>{3, 1, 2, 0, 4});
}

TEST_CASE("DXF keeps the layers frozen in a sheet view", "[io][dxf][layout]") {
    namespace model = pongocad::core::model;
    model::Document doc;
    const auto axes = doc.addLayer("Osie główne", {});
    const auto notes = doc.addLayer("Opisy", {});
    auto layout = doc.makeLayout();
    doc.setLayouts({layout});
    doc.setCurrentSpace(layout.id);
    model::SheetView view{{100, 100}, 80, 60, {0, 0}, 1.0};
    doc.addEntity(view);
    view.center.x = 200;
    view.frozenLayers = {axes, notes};
    doc.addEntity(view);

    const auto path = tempPath(u8"rzutnie.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(imported.has_value());
    const auto& back = imported->document;
    REQUIRE(back.entityCount() == 2);
    for (const auto& entity : back.entities()) {
        const auto& read = std::get<model::SheetView>(entity.geometry);
        std::vector<std::string> names;
        for (const auto id : read.frozenLayers) {
            names.push_back(back.findLayer(id)->name);
        }
        CHECK(names == (read.center.x > 150 ? std::vector<std::string>{"Osie główne", "Opisy"} : std::vector<std::string>{}));
    }
}

TEST_CASE("DXF keeps the looks of layers in sheet views", "[io][dxf][layout][layers]") {
    namespace model = pongocad::core::model;
    const bool withStates = GENERATE(false, true);
    model::Document doc;
    const auto axes = doc.addLayer("Osie główne", {});
    const auto notes = doc.addLayer("Opisy", {});
    if (withStates) {
        doc.setLayerStates({model::captureLayerState(doc, "Stan", "")});
    }
    // Two views on the first sheet, one on the second.
    std::vector layouts{doc.makeLayout()};
    doc.setLayouts(layouts);
    layouts.push_back(doc.makeLayout());
    doc.setLayouts(layouts);
    const auto line = doc.defineLinetype("Moja", "", {5.0, -1.0});
    const auto add = [&](std::size_t sheet, double x, const std::vector<model::LayerLook>& looks) {
        doc.setCurrentSpace(layouts[sheet].id);
        model::SheetView view{{x, 100}, 80, 60, {0, 0}, 1.0};
        for (const auto& look : looks) {
            view.setLook(look);
        }
        doc.addEntity(view);
    };
    add(0, 100, {{axes, model::ColorRgb{255, 0, 0}, {}, {}}, {notes, {}, line, {}}});
    add(0, 200, {});
    add(1, 300, {{axes, model::ColorRgb{12, 34, 56}, doc.findLinetypeByName("HIDDEN")->id, model::Lineweight{70}}});

    const auto path = tempPath(u8"looks.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(imported.has_value());
    const auto& back = imported->document;
    REQUIRE(back.entityCount() == 3);
    CHECK(back.layerStates().size() == (withStates ? 1U : 0U));
    for (const auto& entity : back.entities()) {
        const auto& view = std::get<model::SheetView>(entity.geometry);
        const auto* its = model::findLook(view.looks, back.findLayerByName("Osie główne")->id);
        const auto* other = model::findLook(view.looks, back.findLayerByName("Opisy")->id);
        if (view.center.x < 150) {
            REQUIRE(view.looks.size() == 2);
            CHECK(its->color == model::ColorRgb{255, 0, 0});
            CHECK_FALSE(its->linetype);
            CHECK_FALSE(its->lineweight);
            REQUIRE(other->linetype);
            CHECK(back.findLinetype(*other->linetype)->name == "Moja");
        } else if (view.center.x < 250) {
            CHECK(view.looks.empty());
        } else {
            REQUIRE(view.looks.size() == 1);
            CHECK(its->color == model::ColorRgb{12, 34, 56});
            CHECK(back.findLinetype(*its->linetype)->name == "HIDDEN");
            CHECK(its->lineweight == model::Lineweight{70});
        }
    }
}

TEST_CASE("DXF keeps the saved states of layers", "[io][dxf][layers]") {
    namespace model = pongocad::core::model;
    const bool withSheet = GENERATE(false, true);
    Document doc;
    const auto axes = doc.addLayer("Osie główne", {255, 0, 0});
    doc.addLayer("Szara", {10, 20, 30});
    if (withSheet) {
        doc.setLayouts({doc.makeLayout()});
    }
    auto state = model::captureLayerState(doc, "Do druku", "Żółć");
    state.active = axes;
    for (auto& layer : state.layers) {
        layer.locked = layer.id == axes;
        layer.printed = layer.name != "Szara";
        layer.frozen = layer.name == "Szara";
        layer.visible = layer.name != "Szara";
        layer.lineweight = model::Lineweight{layer.id == axes ? 50 : -3};
        layer.linetype = doc.findLinetypeByName(layer.id == axes ? "HIDDEN" : "Continuous")->id;
    }
    auto second = model::captureLayerState(doc, "Drugi");
    doc.setLayerStates({state, second});

    const auto path = tempPath(u8"stany.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(imported.has_value());
    const auto& back = imported->document;
    REQUIRE(back.layerStates().size() == 2);
    const auto& read = back.layerStates().front();
    CHECK(read.name == "Do druku");
    CHECK(read.description == "Żółć");
    CHECK(back.findLayer(read.active)->name == "Osie główne");
    REQUIRE(read.layers.size() == state.layers.size());
    for (const auto& saved : state.layers) {
        CAPTURE(saved.name);
        const auto it = std::ranges::find(read.layers, saved.name, &model::Layer::name);
        REQUIRE(it != read.layers.end());
        CHECK((it->visible == saved.visible && it->frozen == saved.frozen && it->locked == saved.locked && it->printed == saved.printed));
        CHECK(it->lineweight == saved.lineweight);
        CHECK(back.findLinetype(it->linetype)->name == doc.findLinetype(saved.linetype)->name);
        if (saved.name == "Szara" || saved.id == axes) {
            CHECK(it->color == saved.color);
        }
    }
}

TEST_CASE("DXF keeps the layers that are not printed", "[io][dxf][layers]") {
    Document doc;
    auto helper = *doc.findLayer(doc.addLayer("Pomocnicza", {255, 0, 0}));
    helper.printed = false;
    doc.updateLayer(helper);
    doc.addLayer("Defpoints", {255, 255, 255});
    const auto path = tempPath(u8"drukowanie.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(imported.has_value());
    for (const auto& layer : imported->document.layers()) {
        CAPTURE(layer.name);
        CHECK(layer.printed == (layer.name != "Pomocnicza" && layer.name != "Defpoints"));
    }
}

TEST_CASE("DXF dimensions measure the model from a sheet as in AutoCAD", "[io][dxf][dimension][layout]") {
    namespace model = pongocad::core::model;
    namespace geo = pongocad::core::geometry;
    model::Document doc;
    auto styles = doc.dimensionStyles();
    styles.styles[0].lengthFactor = 0.1;
    doc.setDimensionStyles(styles);
    doc.addEntity(geo::LineSegment{{0, 0}, {1000, 0}});
    const auto layout = doc.makeLayout();
    doc.setLayouts({layout});
    doc.setCurrentSpace(layout.id);
    doc.addEntity(model::SheetView{{100, 100}, 100, 100, {500, 200}, 0.05});
    geo::Dimension d;
    d.style = styles.styles[0];
    d.first = {75, 90};
    d.second = {125, 90};
    d.linePoint = {100, 80};
    d.viewFactor = 20.0;
    const auto id = doc.addEntity(d);
    doc.setLinks(id, model::linksOf(doc, *doc.findEntity(id)));
    REQUIRE(doc.findEntity(id)->links);

    const auto path = tempPath(u8"wymiar_arkusza.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto text = contentOf(path);
    CHECK(text.contains("DSTYLE\n1002\n{\n1070\n144\n1040\n-2\n1002\n}"));
    const auto result = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(result.has_value());
    const auto& back = result->document.entities();
    REQUIRE(back.size() == 3);
    CHECK(std::get<geo::Dimension>(back[2].geometry).measuredText() == "100");
    REQUIRE(back[2].links);
    REQUIRE(back[2].links->through);
    const auto* through = result->document.findEntity(back[2].links->through->view);
    REQUIRE(through != nullptr);
    CHECK(std::holds_alternative<model::SheetView>(through->geometry));

    // A negative factor counts on sheets only.
    auto inModel = text;
    for (std::size_t at = inModel.find("\nDIMENSION"); at != std::string::npos; at = inModel.find("\nDIMENSION", at + 1)) {
        const auto flag = inModel.find("\n 67", at);
        REQUIRE(flag != std::string::npos);
        inModel[inModel.find('1', flag + 4)] = '0';
    }
    const auto moved = readText(inModel);
    bool found = false;
    for (const auto& e : moved.document.entities()) {
        if (const auto* measured = std::get_if<geo::Dimension>(&e.geometry)) {
            found = true;
            CHECK(measured->measuredText() == "5");
        }
    }
    CHECK(found);
}

TEST_CASE("DXF keeps what is said about blocks", "[io][dxf][block]") {
    namespace model = pongocad::core::model;
    namespace geo = pongocad::core::geometry;
    model::Document doc;
    const model::BlockTraits traits{.description = "Śruba ^ M8\nz łbem", .insertUnit = 4, .uniformScale = true, .explodable = false};
    for (const auto& [name, its] : {std::pair{"Śruba", traits}, std::pair{"Zwykły", model::BlockTraits{}}}) {
        model::Entity line;
        line.geometry = geo::LineSegment{{0, 0}, {1, 0}};
        auto block = model::makeBlock(name, {}, {line}, its);
        REQUIRE(doc.defineBlock(block));
        doc.addEntity(model::Insert{block, {}, 1.0, 1.0, {}});
    }
    const auto path = tempPath(u8"bloki_opisane.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto text = contentOf(path);
    CHECK(text.contains("Śruba ^  M8^Jz łbem"));
    const auto result = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(result.has_value());
    REQUIRE(result->document.findBlock("Śruba"));
    CHECK(result->document.findBlock("Śruba")->traits == traits);
    REQUIRE(result->document.findBlock("Zwykły"));
    CHECK(result->document.findBlock("Zwykły")->traits == model::BlockTraits{});
}

TEST_CASE("DXF keeps texts and symbols of linetypes, and shows both to others", "[io][dxf][linestyle]") {
    namespace geo = pongocad::core::geometry;
    namespace model = pongocad::core::model;
    model::Document doc;
    const geo::LinePattern letters{.dashes = {20.0, -4.0}, .marks = {{.at = 22.0, .text = "wż", .height = 1.5}}};
    const geo::LinePattern posts{
        .dashes = {10.0},
        .marks = {{.at = 5.0, .offset = -0.5, .strokes = {{{0.0, 0.0}, {0.5, -1.0}, {1.0, 0.0}}}, .filled = true}},
    };
    const auto water = doc.defineLinetype("WODA", "wodociąg", letters);
    const auto fence = doc.defineLinetype("PŁOT", "", posts);
    doc.addEntity(LineSegment{{0.0, 0.0}, {100.0, 0.0}}, std::nullopt, std::nullopt, water);
    Polyline corner;
    corner.vertices = {{{0.0, 10.0}, 0.0}, {{15.0, 10.0}, 0.0}, {{15.0, 25.0}, 0.0}};
    doc.addEntity(corner, std::nullopt, ColorRgb{255, 0, 0}, fence);
    model::Entity part;
    part.geometry = LineSegment{{0.0, 0.0}, {20.0, 0.0}};
    part.layerId = model::LayerId{1};
    part.linetype = fence;
    REQUIRE(doc.defineBlock(model::makeBlock("KAWAŁEK", {}, {part})));
    doc.addEntity(model::Insert{doc.findBlock("KAWAŁEK"), {50.0, 50.0}, 1.0, 1.0, {}});

    geo::LinePattern ditch{.dashes = {}, .marks = {{.at = 10.0, .offset = 1.4, .text = "w.", .height = 1.5}}};
    for (int i = 0; i < 10; ++i) {
        ditch.dashes.insert(ditch.dashes.end(), {1.0, -1.0});
    }
    doc.addEntity(LineSegment{{40.0, 80.0}, {0.0, 80.0}}, std::nullopt, std::nullopt, doc.defineLinetype("RÓW", "", ditch));

    const auto path = tempPath(u8"rodzaje.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    std::string text;
    {
        std::ifstream in{path, std::ios::binary};
        text.assign(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
    }
    std::erase(text, '\r');
    CHECK(text.contains(" 74\n    10\n 75\n     0\n340\n"));
    CHECK(text.contains("AcDbRegAppTableRecord\n  2\nPONGOCAD\n")); // or AutoCAD refuses the file
    const auto countOf = [&](std::string_view what) {
        std::size_t count = 0;
        for (auto at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) {
            ++count;
        }
        return count;
    };
    CHECK(countOf("\nINSERT\n") == 1 + 4 + 3 + 2); // the block, 30 and 20 units of the fence with posts at both ends, words by the ditch
    const auto ditchAt = text.find("\nRÓW\n");
    REQUIRE(ditchAt != std::string::npos);
    const auto record = text.substr(ditchAt, text.find("\n  0\n", ditchAt) - ditchAt);
    CHECK(record.contains("\n 49\n1\n 74\n     0\n 49\n-1\n 74\n     0\n1001\n")); // AutoCAD takes 12 dashes at most

    const auto imported = dxf::makeDxfReader()->readFile(path);
    REQUIRE(imported.has_value());
    CHECK(imported->report.skippedEntities == 0);
    CHECK(imported->document.entityCount() == 4);
    CHECK(imported->document.blocks().size() == 1);
    CHECK(imported->document.findBlock("KAWAŁEK")->entities.size() == 1);
    for (const auto& [name, expected] : {std::pair{"WODA", letters}, std::pair{"PŁOT", posts}, std::pair{"RÓW", ditch}}) {
        INFO(name);
        const auto* linetype = imported->document.findLinetypeByName(name);
        REQUIRE(linetype != nullptr);
        CHECK(pongocad::test::samePattern(linetype->pattern, expected, 1e-9));
    }

    // Written by another program: no data of ours.
    for (auto at = text.find("1001\nPONGOCAD\n1000\nLINETYPE"); at != std::string::npos; at = text.find("1001\nPONGOCAD\n1000\nLINETYPE", at)) {
        text.erase(at, text.find("\n  0\n", at) + 1 - at);
    }
    writeText(path, text);
    const auto foreign = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(foreign.has_value());
    const auto& marks = foreign->document.findLinetypeByName("WODA")->pattern.marks;
    REQUIRE(marks.size() == 1);
    CHECK(marks[0].text == "wż");
    CHECK(isClose(marks[0].at, 22.0, 1e-6));
    CHECK(isClose(marks[0].offset, 0.0, 1e-6));
    CHECK(isClose(marks[0].height, 1.5));
}

TEST_CASE("Strokes of a slope find their edges after DXF", "[io][dxf][links][slope]") {
    namespace model = pongocad::core::model;
    namespace geo = pongocad::core::geometry;
    model::Document doc;
    const Circle top{{500'000.5, 5'700'000.25}, 20.0};
    const Circle foot{top.center, 31.0};
    doc.addEntity(foot);
    doc.addEntity(top);
    doc.addEntity(model::slopeInsert(geo::slopeStrokes(*model::slopeEdgeOf(top), *model::slopeEdgeOf(foot)), {}, "Skarpa 1"));
    const auto path = tempPath(u8"slope_links.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto result = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(result.has_value());
    const auto& back = result->document.entities();
    REQUIRE(back.size() == 3);
    REQUIRE(back[2].links);
    CHECK(back[2].links->slope == model::SlopeEdges{back[1].id, back[0].id});
}

TEST_CASE("DXF keeps the order of layouts after they are moved", "[io][dxf][layout]") {
    pongocad::core::model::Document doc;
    double length = 10.0;
    for (const char* name : {"A", "B", "C"}) {
        auto layout = doc.makeLayout();
        layout.name = name;
        auto layouts = doc.layouts();
        layouts.push_back(layout);
        doc.setLayouts(layouts);
        doc.setCurrentSpace(layout.id);
        doc.addEntity(LineSegment{{0.0, 0.0}, {length, 0.0}});
        length += 10.0;
    }
    auto moved = doc.layouts();
    std::ranges::rotate(moved, moved.begin() + 2);
    doc.setLayouts(moved);

    const auto path = tempPath(u8"order.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(imported.has_value());
    const auto& layouts = imported->document.layouts();
    REQUIRE(layouts.size() == 3);
    // Each one still has its own line.
    const std::array expected{std::pair{"C", 30.0}, std::pair{"A", 10.0}, std::pair{"B", 20.0}};
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK(layouts[i].name == expected[i].first);
        const auto extents = imported->document.computeExtents(layouts[i].id);
        CHECK(isClose(extents.max.x, expected[i].second));
    }
}

TEST_CASE("DXF keeps the width of polylines", "[io][dxf][width]") {
    const auto path = tempPath(u8"width.dxf");
    pongocad::core::model::Document doc;
    Polyline line;
    line.vertices = {{{0.0, 0.0}, 0.0, 2.0, 2.0}, {{4.0, 0.0}, 0.5, 2.0, 2.0}, {{8.0, 0.0}, 0.0, 2.0, 2.0}};
    doc.addEntity(line);
    line.vertices = {{{0.0, 9.0}, 0.0, 1.0, 1.0}, {{4.0, 9.0}, 0.0, 3.0, 0.0}, {{8.0, 9.0}}};
    doc.addEntity(line);
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    std::ifstream file{path, std::ios::binary};
    std::string text{std::istreambuf_iterator<char>{file}, {}};
    file.close();
    std::erase(text, '\r');
    CHECK(text.contains(" 43\n2\n"));
    CHECK_FALSE(text.contains(" 43\n0\n 10")); // AutoCAD would ignore the widths of vertices
    CHECK(text.contains(" 40\n3\n 41\n0\n")); // and this one without its zero
    const auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(imported.has_value());
    requireSameDrawing(doc, imported->document, false, kDxfEps);
}

TEST_CASE("DXF old polylines have a width of the whole and of vertices", "[io][dxf][width]") {
    const auto path = tempPath(u8"old_width.dxf");
    writeText(
        path,
        "0\nSECTION\n2\nHEADER\n9\n$ACADVER\n1\nAC1009\n0\nENDSEC\n0\nSECTION\n2\nENTITIES\n"
        "0\nPOLYLINE\n8\n0\n66\n1\n10\n0.0\n20\n0.0\n30\n0.0\n40\n2.0\n41\n2.0\n"
        "0\nVERTEX\n8\n0\n10\n0.0\n20\n0.0\n30\n0.0\n"
        "0\nVERTEX\n8\n0\n10\n5.0\n20\n0.0\n30\n0.0\n40\n4.0\n41\n0.0\n"
        "0\nVERTEX\n8\n0\n10\n9.0\n20\n0.0\n30\n0.0\n40\n0.0\n41\n0.0\n0\nVERTEX\n8\n0\n10\n9.0\n20\n5.0\n30\n0.0\n0\nSEQEND\n8\n0\n0\nENDSEC\n0\nEOF\n"
    );
    const auto imported = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(imported.has_value());
    REQUIRE(imported->document.entityCount() == 1);
    const auto& line = std::get<Polyline>(imported->document.entities()[0].geometry);
    CHECK(line.vertices[0].startWidth == 2.0);
    CHECK(line.vertices[0].endWidth == 2.0);
    CHECK(line.vertices[1].startWidth == 4.0);
    CHECK(line.vertices[1].endWidth == 0.0);
    CHECK(line.vertices[2].startWidth == 0.0); // said so, unlike the first one
}
