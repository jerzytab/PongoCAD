// Slanted extension lines, turned texts and breaks in DXF and .pongo files.

#include <pongocad/core/geometry/Dimension.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace dxf = pongocad::io::dxf;
namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace native = pongocad::io::native;

namespace {

/// Slanted and aligned, slanted and level, turned text, annotative.
model::Document sample() {
    model::Document doc;
    geo::Dimension d;
    d.style = doc.currentDimensionStyle();
    d.first = {0, 0};
    d.second = {100, 30};
    d.linePoint = {0, 60};
    d.slantTo(geo::Angle::fromDegrees(60));
    d.breaks = {{{58, 60}, {62, 60}}, {{70, 60}, {74, 60}}};
    doc.addEntity(d);
    d.breaks.clear();
    d.kind = geo::DimensionKind::Aligned;
    d.slantTo(geo::Angle::fromDegrees(90));
    doc.addEntity(d);
    d.slant = {};
    d.textAngle = geo::Angle::fromDegrees(45);
    doc.addEntity(d);
    d.kind = geo::DimensionKind::Linear;
    d.style.annotative = true;
    d.annotation.scales = {1.0, 0.5};
    d.annotation.shown = 1.0;
    d.breaks = {{{18, 60}, {22, 60}}};
    doc.addEntity(d);
    return doc;
}

void checkSame(const model::Document& read, const model::Document& written) {
    REQUIRE(read.entityCount() == written.entityCount());
    for (std::size_t i = 0; i < read.entityCount(); ++i) {
        INFO("dimension " << i);
        const auto& a = std::get<geo::Dimension>(read.entities()[i].geometry);
        const auto& b = std::get<geo::Dimension>(written.entities()[i].geometry);
        CHECK(geo::isClose(a.slant.degrees(), b.slant.degrees(), 1e-6));
        CHECK(a.textAngle.has_value() == b.textAngle.has_value());
        CHECK(geo::areClose(a.lineEnds()[0], b.lineEnds()[0], 1e-6));
        CHECK(geo::areClose(a.lineEnds()[1], b.lineEnds()[1], 1e-6));
        CHECK(geo::isClose(a.parts().text.rotation.degrees(), b.parts().text.rotation.degrees(), 1e-6));
        CHECK(geo::isClose(a.value(), b.value(), 1e-6));
        REQUIRE(a.breaks.size() == b.breaks.size());
        for (std::size_t j = 0; j < a.breaks.size(); ++j) {
            CHECK(geo::areClose(a.breaks[j].start, b.breaks[j].start, 1e-6));
            CHECK(geo::areClose(a.breaks[j].end, b.breaks[j].end, 1e-6));
        }
    }
}

} // namespace

TEST_CASE("Slants, turned texts and breaks go through DXF", "[io][dxf][dimension]") {
    const auto doc = sample();
    const auto path = std::filesystem::temp_directory_path() / "pongocad_dimension_details.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path));
    const auto read = dxf::makeDxfReader()->readFile(path);
    std::ifstream file{path, std::ios::binary};
    const std::string text{std::istreambuf_iterator<char>{file}, {}};
    file.close();
    std::filesystem::remove(path);
    REQUIRE(read);
    checkSame(read->document, doc);
    CHECK(text.contains("AcDbBreakData"));
    CHECK(!text.contains("\n999\n")); // the marks are gone
}

TEST_CASE("AutoCAD's text at an end of the line is read by its point", "[io][dxf][dimension]") {
    model::Document doc;
    geo::Dimension d;
    d.style = doc.currentDimensionStyle();
    d.second = {100, 0};
    d.linePoint = {0, 20};
    d.alignText(geo::TextAlignH::Left);
    doc.addEntity(d);
    const auto path = std::filesystem::temp_directory_path() / "pongocad_dimension_justified.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path));
    std::ifstream in{path, std::ios::binary};
    std::string text{std::istreambuf_iterator<char>{in}, {}};
    in.close();
    // As AutoCAD has it: not placed by hand (128) but by DIMJUST.
    const auto entity = text.find("AcDbDimension", text.find("ENTITIES"));
    const auto type = text.find("160", entity);
    REQUIRE(type < text.find("AcDbAlignedDimension", entity));
    text.replace(type, 3, "32");
    const auto xdata = text.find("DSTYLE", entity);
    const std::string just = "1070\n280\n1070\n1\n";
    if (xdata != std::string::npos) {
        text.insert(text.find('{', xdata) + 2, just);
    } else {
        text.insert(text.rfind("  0", text.find("ENDSEC", entity)), "1001\nACAD\n1000\nDSTYLE\n1002\n{\n" + just + "1002\n}\n");
    }
    std::ofstream{path, std::ios::binary} << text;
    const auto read = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(read);
    const auto& back = std::get<geo::Dimension>(read->document.entities().front().geometry);
    CHECK(geo::isClose(back.textShift.value_or(0.0), *d.textShift, 1e-6));
}

TEST_CASE("Slants, turned texts and breaks go through .pongo", "[io][native][dimension]") {
    const auto doc = sample();
    const auto read = native::deserialize(native::serialize(doc));
    REQUIRE(read);
    checkSame(*read, doc);
}
