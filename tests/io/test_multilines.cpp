// Multilines and their styles in both formats.

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/core/model/MultilineEdit.hpp>
#include <microcad/io/dxf/DxfFactory.hpp>
#include <microcad/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace dxf = microcad::io::dxf;
namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
namespace native = microcad::io::native;

namespace {

model::MultilineStyle wall(const model::Document& doc) {
    model::MultilineStyle out;
    out.name = "Ściana";
    out.description = "Z ociepleniem";
    out.elements = {{0.5}, {0.2, {12, 34, 56}, doc.findLinetypeByName("DASHED")->id}, {-0.5, {255, 0, 0}}};
    out.start = {.line = true, .angle = 60.0};
    out.end = {.outerArc = true, .innerArcs = true};
    out.fill = model::ColorRgb{0, 255, 0};
    out.joints = true;
    return out;
}

model::Document drawing() {
    model::Document doc;
    doc.defineLinetype("DASHED", "__ __", geo::LinePattern{{10.0, -5.0}});
    doc.setMultilineStyles({{model::MultilineStyle{}, wall(doc)}, 1});
    model::Multiline line;
    line.style = wall(doc);
    line.points = {{0, 0}, {100, 0}, {100, 80}};
    line.scale = 10.0;
    line.align = model::MultilineAlign::Zero;
    doc.addEntity(line);
    line.closed = true;
    line.align = model::MultilineAlign::Bottom;
    line.scale = -10.0; // as after MIRROR
    doc.addEntity(line);

    line.closed = false;
    line.scale = 10.0;
    line.style = {};
    line.align = model::MultilineAlign::Top;
    line.points = {{0, 200}, {100, 200}};
    line = model::cutBetween(line, {20, 200}, {40, 200}, false);
    line = model::cutBetween(line, {60, 200}, {70, 200}, true);
    doc.addEntity(line);
    line.cuts = {{0, 0, 0.0, 10.0}, {0, 1, 80.0, {}}}; // at the ends
    line.startCap = false;
    doc.addEntity(line);
    line.cuts = {{0, 1, 0.0, {}}}; // the whole element
    doc.addEntity(line);
    return doc;
}

std::vector<model::Multiline> linesOf(const model::Document& doc) {
    std::vector<model::Multiline> out;
    for (const auto& entity : doc.entities()) {
        if (const auto* line = std::get_if<model::Multiline>(&entity.geometry)) {
            out.push_back(*line);
        }
    }
    return out;
}

void check(const model::Document& read, const model::Document& written) {
    const auto& styles = read.multilineStyles();
    REQUIRE(styles.styles.size() == 2);
    CHECK(read.currentMultilineStyle().name == "Ściana");
    auto style = *read.findMultilineStyle("Ściana");
    const auto original = *written.findMultilineStyle("Ściana");
    CHECK(read.findLinetype(style.elements[1].linetype)->name == "DASHED");
    style.elements[1].linetype = original.elements[1].linetype;
    CHECK(style == original);

    const auto lines = linesOf(read);
    const auto expected = linesOf(written);
    REQUIRE(lines.size() == expected.size());
    for (std::size_t i = 0; i < lines.size(); ++i) {
        INFO(i);
        CHECK(lines[i].closed == expected[i].closed);
        CHECK(lines[i].startCap == expected[i].startCap);
        CHECK(lines[i].align == expected[i].align);
        CHECK(geo::isClose(lines[i].scale, expected[i].scale));
        const auto a = lines[i].pieces().lines;
        const auto b = expected[i].pieces().lines;
        REQUIRE(a.size() == b.size());
        for (std::size_t k = 0; k < a.size(); ++k) {
            CHECK(a[k].element == b[k].element);
            const auto boxA = std::visit([](const auto& s) { return s.boundingBox(); }, a[k].shape);
            const auto boxB = std::visit([](const auto& s) { return s.boundingBox(); }, b[k].shape);
            CHECK(geo::areClose(boxA.min, boxB.min, 1e-6));
            CHECK(geo::areClose(boxA.max, boxB.max, 1e-6));
        }
    }
}

} // namespace

TEST_CASE("Multilines survive the native format", "[io][native][multiline]") {
    const auto doc = drawing();
    const auto bytes = native::serialize(doc);
    CHECK(bytes.contains("\"schema_version\": 59"));
    const auto read = native::deserialize(bytes);
    REQUIRE(read);
    check(*read, doc);
    CHECK_FALSE(native::serialize(model::Document{}).contains("multiline_styles")); // older programs still open it
}

TEST_CASE("Multilines survive DXF", "[io][dxf][multiline]") {
    const auto doc = drawing();
    const auto path = std::filesystem::temp_directory_path() / "microcad_multilines.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path));
    const auto read = dxf::makeDxfReader()->readFile(path);
    std::string content;
    {
        std::ifstream in{path, std::ios::binary};
        content.assign(std::istreambuf_iterator<char>{in}, {});
    }
    std::filesystem::remove(path);
    REQUIRE(read);
    CHECK(read->report.skippedEntities == 0);
    check(read->document, doc);
    CHECK(content.find("AcDbMline\n") != std::string::npos);
    CHECK(content.find("ACAD_MLINESTYLE") != std::string::npos);
}

TEST_CASE("A drawing without multilines has none of their styles in DXF", "[io][dxf][multiline]") {
    const auto path = std::filesystem::temp_directory_path() / "microcad_no_multilines.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(model::Document{}, path));
    std::string content;
    {
        std::ifstream in{path, std::ios::binary};
        content.assign(std::istreambuf_iterator<char>{in}, {});
    }
    std::filesystem::remove(path);
    CHECK(content.find("MLINESTYLE") == std::string::npos);
}
