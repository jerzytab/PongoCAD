#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/BlockParameters.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

using namespace pongocad;
using namespace pongocad::core;
namespace geo = core::geometry;
using Catch::Approx;
using Kind = model::ConstraintKind;
using Measure = model::MeasureKind;
using Spot = model::ConstraintSpot;

namespace {

model::Entity object(std::uint64_t id, model::EntityGeometry geometry) {
    model::Entity e;
    e.id = model::EntityId{id};
    e.layerId = model::LayerId{1};
    e.geometry = std::move(geometry);
    return e;
}
model::ConstraintPlace at(std::uint64_t id, Spot spot = Spot::Curve, std::uint32_t side = 0) {
    return {model::EntityId{id}, side, spot};
}
model::BlockParameter measured(std::string name, Measure kind, std::vector<model::ConstraintPlace> places, std::string formula = {}) {
    model::BlockParameter p;
    p.name = std::move(name);
    p.kind = kind == Measure::Angle ? model::BlockParameterKind::Turn : model::BlockParameterKind::Length;
    p.measure = model::BlockMeasure{kind, std::move(places)};
    p.formula = std::move(formula);
    return p;
}

std::filesystem::path testFile() {
    return std::filesystem::temp_directory_path() / "pongocad_dxf_constraints.dxf";
}
std::string written(const model::Document& doc) {
    REQUIRE(io::dxf::makeDxfWriter()->writeFile(doc, testFile()).has_value());
    std::ifstream in{testFile(), std::ios::binary};
    std::string text{std::istreambuf_iterator<char>{in}, {}};
    std::erase(text, '\r');
    return text;
}
model::Document readBack(const std::string& text) {
    std::ofstream{testFile(), std::ios::binary | std::ios::trunc} << text;
    auto read = io::dxf::makeDxfReader()->readFile(testFile());
    std::filesystem::remove(testFile());
    REQUIRE(read.has_value());
    return std::move(read->document);
}

/// Codes and values of the first record of a kind.
using Groups = std::vector<std::pair<std::string, std::string>>;
Groups groupsOf(const std::string& record) {
    Groups out;
    for (std::size_t from = 0; from < record.size();) {
        const auto middle = record.find('\n', from);
        const auto end = record.find('\n', middle + 1);
        const auto trimmed = [](std::string s) { return s.erase(0, std::min(s.find_first_not_of(' '), s.size())); };
        out.emplace_back(trimmed(record.substr(from, middle - from)), trimmed(record.substr(middle + 1, end - middle - 1)));
        from = end + 1;
    }
    return out;
}
std::pair<std::size_t, std::size_t> recordAt(const std::string& text, const std::string& kind) {
    const auto start = text.find("  0\n" + kind + "\n");
    REQUIRE(start != std::string::npos);
    return {start, text.find("\n  0\n", start) + 1 - start};
}

model::Document plate() {
    model::BlockTraits traits;
    auto& b = traits.behavior;
    b.constraints = {
        {Kind::Horizontal, {at(1, Spot::Curve, 0)}}, {Kind::Vertical, {at(1, Spot::Curve, 1)}}, {Kind::Horizontal, {at(1, Spot::Curve, 2)}},
        {Kind::Vertical, {at(1, Spot::Curve, 3)}},   {Kind::Fixed, {at(1, Spot::Start)}}
    };
    b.parameters = {
        measured("Width", Measure::Horizontal, {at(1, Spot::Start), at(1, Spot::End)}),
        measured("Height", Measure::Vertical, {at(1, Spot::Start, 1), at(1, Spot::End, 1)}),
        measured("x", Measure::Horizontal, {at(1, Spot::Start), at(2, Spot::Centre)}, "gap + 4 Width / 10"),
        measured("y", Measure::Vertical, {at(1, Spot::Start), at(2, Spot::Centre)}, "Height / 2"),
        measured("Hole", Measure::Radius, {at(2)}),
    };
    b.variables = {{"gap", "10"}};
    b.choices = {{"Size", {0, -20}, {"Width", "Height"}, {{"Small", {60, 40}}, {"Big", {200, 120}}}}};
    model::Document doc;
    REQUIRE(doc.defineBlock(model::makeBlock("Plate", {}, {object(1, geo::Polyline::makeRectangle({0, 0}, {100, 60})), object(2, geo::Circle{{50, 30}, 10})}, traits)));
    const auto wide = model::withValues(doc.findBlock("Plate"), {{200}, {120}});
    REQUIRE(wide);
    doc.addEntity(model::Insert{wide, {500, 0}, 1, 1, {}}, model::LayerId{1});
    return doc;
}
void checkPlate(const model::Document& doc) {
    const auto block = doc.findBlock("Plate");
    REQUIRE(block);
    const auto& b = block->traits.behavior;
    CHECK(b.constraints.size() == 5);
    REQUIRE(b.parameters.size() == 5);
    CHECK(b.parameters[2].name == "x");
    CHECK(b.parameters[2].formula == "gap+4*Width/10");
    CHECK(b.parameters[4].measure->kind == Measure::Radius);
    REQUIRE(b.variables.size() == 1);
    CHECK(b.variables[0].name == "gap");
    REQUIRE(b.choices.size() == 1);
    CHECK(b.choices[0].rows.size() == 2);

    const auto& wide = *std::get<model::Insert>(doc.entities().front().geometry).block;
    CHECK(model::parameterValue(wide, 0).x == Approx(200));
    const auto& hole = std::get<geo::Circle>(wide.entities[1].geometry);
    CHECK(hole.center.x == Approx(90));
    CHECK(hole.center.y == Approx(60));

    const auto other = model::withValues(block, {{300}, {80}});
    REQUIRE(other);
    CHECK(std::get<geo::Circle>(other->entities[1].geometry).center.x == Approx(130));
}

} // namespace

TEST_CASE("DXF keeps constraints and formulas of blocks", "[io][dxf][constraints][formulas]") {
    const auto text = written(plate());
    checkPlate(readBack(text));

    // AutoCAD drops a dimension whose variables are not in the order of its formula.
    const auto gap = text.rfind("\n  5\n", text.find("\n  1\ngap\n")) + 5;
    const auto handle = text.substr(gap, text.find('\n', gap) - gap);
    const auto formula = text.find("gap+4*Width/10");
    const auto first = text.find("\n360\n", formula) + 5;
    const auto dependency = text.substr(first, text.find('\n', first) - first);
    const auto its = text.find("ACDBASSOCVALUEDEPENDENCY\n  5\n" + dependency + "\n");
    REQUIRE(its != std::string::npos);
    CHECK(text.find("\n330\n" + handle + "\n", its) < text.find("\n  0\n", its));

    // Sides of a polyline are named by numbers of its vertices.
    const auto [start, size] = recordAt(text, "LWPOLYLINE");
    const auto record = groupsOf(text.substr(start, size));
    CHECK(std::ranges::count(record, std::string{"91"}, [](const auto& g) { return g.first; }) == 4);
}

TEST_CASE("DXF of newer AutoCADs lists constraints in another way", "[io][dxf][constraints]") {
    auto text = written(plate());
    const auto [start, size] = recordAt(text, "ACDBASSOC2DCONSTRAINTGROUP");
    const auto old = groupsOf(text.substr(start, size));
    const auto node = std::ranges::find(old, std::string{"1"}, [](const auto& g) { return g.first; });
    Groups head(old.begin(), node - 1);
    head.insert(head.end(), {{"90", "0"}, {"90", "0"}, {"290", "0"}, *(node - 1)});
    Groups kinds;
    Groups data;
    for (auto i = node; i != old.end();) {
        const auto end = std::find_if(i + 1, old.end(), [](const auto& g) { return g.first == "1"; });
        // The kind, 330, its number, 70 and the ties.
        kinds.insert(kinds.end(), {*i, i[2]});
        const auto ties = i + 5 + std::stoi(i[4].second);
        data.push_back(i[2]);
        data.insert(data.end(), i + 4, ties);
        data.push_back({"70", "0"});
        data.insert(data.end(), ties, end);
        i = end;
    }
    std::string record;
    for (const auto* part : {&head, &kinds, &data}) {
        for (const auto& [code, value] : *part) {
            record += std::format("{:>3}\n{}\n", code, value);
        }
    }
    text.replace(start, size, record);
    checkPlate(readBack(text));
}

TEST_CASE("DXF keeps the way angles of blocks are measured", "[io][dxf][constraints]") {
    for (int i = 0; i < 8; ++i) {
        CAPTURE(i);
        const bool firstBack = (i & 1) != 0;
        const bool secondBack = (i & 2) != 0;
        const geo::Vec2 tip{60, (i & 4) != 0 ? -80.0 : 80.0};
        model::BlockTraits traits;
        traits.behavior.constraints = {
            {Kind::Fixed, {at(1, Spot::Start)}},
            {Kind::Fixed, {at(1, Spot::End)}},
            {Kind::Coincident, {at(1, firstBack ? Spot::End : Spot::Start), at(2, secondBack ? Spot::End : Spot::Start)}},
        };
        traits.behavior.parameters = {
            measured("Turn", Measure::Angle, {at(1), at(2)}), measured("Arm", Measure::Distance, {at(2, Spot::Start), at(2, Spot::End)})
        };
        const auto line = [](bool isBack, geo::Vec2 end) { return isBack ? geo::LineSegment{end, {0, 0}} : geo::LineSegment{{0, 0}, end}; };
        model::Document doc;
        REQUIRE(doc.defineBlock(model::makeBlock("Arm", {}, {object(1, line(firstBack, {100, 0})), object(2, line(secondBack, tip))}, traits)));
        const auto block = readBack(written(doc)).findBlock("Arm");
        REQUIRE(block);
        REQUIRE(block->traits.behavior.parameters.size() == 2);
        const auto moved = model::withValues(block, {{geo::Angle::fromDegrees(80).radians()}, {60}});
        REQUIRE(moved);
        const auto& arm = std::get<geo::LineSegment>(moved->entities[1].geometry);
        const auto end = secondBack ? arm.start : arm.end;
        CHECK(end.x == Approx(10.41889).margin(1e-3));
        CHECK(end.y == Approx((i & 4) != 0 ? -59.08847 : 59.08847).margin(1e-3));
    }
}

TEST_CASE("DXF keeps constraints of arcs and blocks without dimensions", "[io][dxf][constraints]") {
    const auto degrees = [](double value) { return geo::Angle::fromDegrees(value); };
    model::BlockTraits traits;
    traits.behavior.constraints = {
        {Kind::Horizontal, {at(1)}},
        {Kind::Coincident, {at(1, Spot::End), at(2, Spot::Start)}},
        {Kind::Tangent, {at(1), at(2)}},
        {Kind::Coincident, {at(3, Spot::Start), at(1, Spot::Middle)}},
        {Kind::Perpendicular, {at(1), at(3)}},
    };
    model::Document doc;
    REQUIRE(doc.defineBlock(model::makeBlock(
        "Hook", {}, {object(1, geo::LineSegment{{0, 0}, {100, 0}}), object(2, geo::Arc{{100, 20}, 20, degrees(270), degrees(90)}), object(3, geo::LineSegment{{50, 0}, {50, 40}})},
        traits
    )));
    const auto text = written(doc);
    CHECK_FALSE(text.contains("ACAD_EVALUATION_GRAPH"));
    const auto block = readBack(text).findBlock("Hook");
    REQUIRE(block);
    CHECK(block->traits.behavior.constraints == doc.findBlock("Hook")->traits.behavior.constraints);
}

TEST_CASE("Blocks that AutoCAD cannot tie are written as plain ones", "[io][dxf][constraints]") {
    auto outline = geo::Polyline::makeRectangle({0, 0}, {100, 60});
    outline.vertices[1].bulge = 0.5;
    model::BlockTraits traits;
    traits.behavior.constraints = {{Kind::Fixed, {at(1, Spot::Start)}}};
    traits.behavior.parameters = {measured("Width", Measure::Horizontal, {at(1, Spot::Start), at(1, Spot::End)})};
    model::Document doc;
    REQUIRE(doc.defineBlock(model::makeBlock("Bent", {}, {object(1, outline)}, traits)));
    const auto wide = model::withValues(doc.findBlock("Bent"), {{150}});
    REQUIRE(wide);
    doc.addEntity(model::Insert{wide, {}, 1, 1, {}}, model::LayerId{1});
    const auto text = written(doc);
    CHECK_FALSE(text.contains("ACDBASSOC"));
    const auto back = readBack(text);
    CHECK(back.findBlock("Bent")->traits.behavior.empty());
    CHECK(std::get<geo::Polyline>(std::get<model::Insert>(back.entities().front().geometry).block->entities[0].geometry).vertices[1].position.x == Approx(150));
}

TEST_CASE("A DXF for a DWG has plain blocks and the owner of every object", "[io][dxf][dwg]") {
    auto doc = plate();
    model::BlockTraits traits;
    traits.behavior.looks.all = {{.name = "Open", .bit = 1}, {.name = "Closed", .bit = 2}};
    auto hidden = object(2, geo::Circle{{0, 0}, 5});
    hidden.hiddenIn = 1; // in the first look
    REQUIRE(doc.defineBlock(model::makeBlock("Valve", {}, {object(1, geo::LineSegment{{0, 0}, {10, 0}}), hidden}, traits)));
    doc.addEntity(model::Insert{doc.findBlock("Valve"), {}, 1, 1, {}}, model::LayerId{1});
    geo::Dimension turned;
    turned.kind = geo::DimensionKind::Linear;
    turned.first = {0, 0};
    turned.second = {0, 50};
    turned.linePoint = {20, 0};
    turned.rotation = geo::Angle::fromDegrees(90);
    doc.addEntity(turned, model::LayerId{1});

    REQUIRE(io::dxf::makeDxfWriter()->writeFileForDwg(doc, testFile()).has_value());
    std::ifstream in{testFile(), std::ios::binary};
    std::string text{std::istreambuf_iterator<char>{in}, {}};
    in.close();
    std::erase(text, '\r');
    CHECK_FALSE(text.contains("ACDBASSOC"));
    CHECK_FALSE(text.contains("ACDBPLACEHOLDER"));

    std::string space; // the handle of the model space
    for (std::size_t from = 0; (from = text.find("  0\nBLOCK_RECORD\n", from)) != std::string::npos; ++from) {
        const auto record = groupsOf(text.substr(from, text.find("\n  0\n", from) + 1 - from));
        const auto value = [&](std::string_view code) { return std::ranges::find(record, code, &Groups::value_type::first)->second; };
        if (value("2") == "*Model_Space") {
            space = value("5");
        }
    }
    REQUIRE_FALSE(space.empty());
    const auto objects = text.substr(text.find("\nENTITIES\n"));
    const auto [start, length] = recordAt(objects, "DIMENSION");
    const auto record = groupsOf(objects.substr(start, length));
    CHECK(std::ranges::find(record, "330", &Groups::value_type::first)->second == space);
    const auto part = std::ranges::find(record, "AcDbRotatedDimension", &Groups::value_type::second);
    REQUIRE(part != record.end());
    CHECK((part + 1)->first == "50");

    const auto back = readBack(text);
    REQUIRE(back.entityCount() == 3);
    CHECK(back.findBlock("Plate")->traits.behavior.empty());
    const auto& wide = *std::get<model::Insert>(back.entities()[0].geometry).block;
    CHECK(std::get<geo::Circle>(wide.entities[1].geometry).center.x == Approx(90));
    CHECK(back.findBlock("Valve")->entities.size() == 1);
    CHECK_FALSE(doc.findBlock("Plate")->traits.behavior.empty()); // the drawing itself stays as it was
}
