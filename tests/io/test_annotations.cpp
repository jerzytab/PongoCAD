// Annotative objects in both formats.

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Annotations.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace dxf = pongocad::io::dxf;

namespace {

model::Document annotated() {
    model::Document doc;
    doc.setAnnotation({.scale = 0.02, .allVisible = false, .addScales = true});
    auto styles = doc.textStyles();
    styles.styles.front().annotative = true;
    doc.setTextStyles(styles);
    auto dimensions = doc.dimensionStyles();
    dimensions.styles.front().annotative = true;
    doc.setDimensionStyles(dimensions);
    auto leaders = doc.leaderStyles();
    leaders.styles.front().annotative = true;
    doc.setLeaderStyles(leaders);

    geo::Annotation both;
    both.setScales({0.01, 0.02});
    both.shown = 0.02;

    geo::Text text;
    text.style = doc.currentTextStyle();
    text.position = {10.0, 20.0};
    text.content = "Jeden";
    text.height = 125.0;
    text.annotation = both;
    doc.addEntity(text);
    text.alignH = geo::TextAlignH::Center;
    text.alignV = geo::TextAlignV::Middle;
    text.position = {3000.0, 20.0};
    doc.addEntity(text);
    text.content = "Dwa\nwiersze";
    text.position = {3000.0, 1000.0};
    doc.addEntity(text);
    text.annotation = {};
    text.position = {3000.0, 2000.0};
    doc.addEntity(text); // an ordinary one

    using enum geo::DimensionKind;
    for (const auto kind : {Linear, Aligned, Radius, Diameter, Angular}) {
        geo::Dimension d;
        d.style = doc.currentDimensionStyle();
        d.kind = kind;
        d.first = {0.0, 5000.0};
        d.second = {2000.0, 5000.0};
        d.vertex = {1000.0, 4000.0};
        d.linePoint = {1000.0, 5700.0};
        d.annotation = both;
        doc.addEntity(d);
    }
    geo::Leader leader;
    leader.style = doc.currentLeaderStyle();
    leader.points = {{5000.0, 0.0}, {6000.0, 1000.0}};
    leader.text = "Uwaga";
    leader.annotation = both;
    doc.addEntity(leader);

    geo::Text attribute;
    attribute.style = doc.currentTextStyle();
    attribute.height = 2.5;
    attribute.content = "NR";
    attribute.attribute = geo::AttributeDefinition{.prompt = "Numer", .defaultValue = "1"};
    model::Entity circle;
    circle.geometry = geo::Circle{{0.0, 0.0}, 5.0};
    model::Entity definition;
    definition.geometry = attribute;
    model::Insert insert{model::makeBlock("Znak", {}, {circle, definition}, {.description = {}, .annotative = true}), {8000.0, 0.0}, 50.0, 50.0, {}};
    model::setAttributeValue(insert, "NR", "17");
    insert.annotation = both;
    doc.addEntity(insert);
    return doc;
}

void requireSame(const model::Document& expected, const model::Document& actual) {
    REQUIRE(actual.entityCount() == expected.entityCount());
    CHECK(geo::isSameScale(actual.annotation().scale, expected.annotation().scale));
    CHECK(actual.textStyles().styles.front().annotative);
    CHECK(actual.dimensionStyles().styles.front().annotative);
    CHECK(actual.leaderStyles().styles.front().annotative);
    REQUIRE(actual.findBlock("Znak"));
    CHECK(actual.findBlock("Znak")->traits.annotative);
    for (std::size_t i = 0; i < expected.entityCount(); ++i) {
        INFO("object " << i);
        const auto& before = expected.entities()[i].geometry;
        const auto& after = actual.entities()[i].geometry;
        REQUIRE(before.index() == after.index());
        CHECK(*model::annotationOf(after) == *model::annotationOf(before));
        const auto a = model::searchBounds(before);
        const auto b = model::searchBounds(after);
        CHECK(geo::areClose(a.min, b.min, 1e-3));
        CHECK(geo::areClose(a.max, b.max, 1e-3));
    }
}

std::string contentOf(const std::filesystem::path& path) {
    std::ifstream in{path, std::ios::binary};
    std::string text{std::istreambuf_iterator{in}, {}};
    std::erase(text, '\r'); // libdxfrw writes them on Windows
    return text;
}

std::size_t countOf(const std::string& text, std::string_view part) {
    std::size_t count = 0;
    for (auto at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) {
        ++count;
    }
    return count;
}

} // namespace

TEST_CASE("A drawing file keeps annotative objects", "[io][native][annotation]") {
    const auto doc = annotated();
    const auto back = pongocad::io::native::deserialize(pongocad::io::native::serialize(doc));
    REQUIRE(back.has_value());
    requireSame(doc, *back);
    CHECK(back->annotation() == doc.annotation());
}

TEST_CASE("DXF keeps annotative objects", "[io][dxf][annotation]") {
    const auto doc = annotated();
    const auto path = std::filesystem::temp_directory_path() / "pongocad_annotations.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto text = contentOf(path);
    const auto back = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(back.has_value());
    requireSame(doc, back->document);

    CHECK(countOf(text, "ACDB_TEXTOBJECTCONTEXTDATA_CLASS\n  5\n") == 4);
    CHECK(countOf(text, "ACDB_ALDIMOBJECTCONTEXTDATA_CLASS\n  5\n") == 4);
    CHECK(countOf(text, "ACDB_BLKREFOBJECTCONTEXTDATA_CLASS\n  5\n") == 2);
    CHECK(text.contains("CANNOSCALE"));
    CHECK(text.contains("*D10\n")); // five dimensions, a picture for each of two scales
    CHECK_FALSE(text.contains("*D11\n"));
    CHECK(text.contains("$ATTMODE\n 70\n    1\n")); // or AutoCAD hides attributes
    CHECK_FALSE(text.contains('\x1e')); // the private marks are gone
}

TEST_CASE("Ordinary inserts of an annotative block are not hidden by AutoCAD", "[io][dxf][annotation]") {
    auto doc = annotated();
    auto insert = std::get<model::Insert>(doc.entities().back().geometry);
    insert.annotation = {};
    doc.addEntity(insert);
    const auto path = std::filesystem::temp_directory_path() / "pongocad_mixed.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto back = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(back.has_value());
    CHECK_FALSE(back->document.findBlock("Znak")->traits.annotative);
}

TEST_CASE("A drawing without annotations has no scales in DXF", "[io][dxf][annotation]") {
    model::Document doc;
    doc.addEntity(geo::Circle{{0.0, 0.0}, 5.0});
    const auto path = std::filesystem::temp_directory_path() / "pongocad_plain.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto text = contentOf(path);
    std::filesystem::remove(path);
    CHECK_FALSE(text.contains("ACAD_SCALELIST"));
}
