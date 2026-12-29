#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/BlockTies.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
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

std::filesystem::path testFile() {
    return std::filesystem::temp_directory_path() / "pongocad_dxf_drawing_constraints.dxf";
}
std::string written(const model::Document& doc) {
    REQUIRE(io::dxf::makeDxfWriter()->writeFile(doc, testFile()).has_value());
    std::ifstream in{testFile(), std::ios::binary};
    std::string text{std::istreambuf_iterator<char>{in}, {}};
    std::erase(text, '\r');
    return text;
}
model::Document readFrom(const std::filesystem::path& path) {
    auto read = io::dxf::makeDxfReader()->readFile(path);
    REQUIRE(read.has_value());
    return std::move(read->document);
}
model::Document readBack(const std::string& text) {
    std::ofstream{testFile(), std::ios::binary | std::ios::trunc} << text;
    auto out = readFrom(testFile());
    std::filesystem::remove(testFile());
    return out;
}

model::BlockParameter measured(std::string name, Measure kind, std::vector<model::ConstraintPlace> places, std::string formula = {}) {
    model::BlockParameter p;
    p.name = std::move(name);
    p.kind = kind == Measure::Angle ? model::BlockParameterKind::Turn : model::BlockParameterKind::Length;
    p.measure = model::BlockMeasure{kind, std::move(places)};
    p.formula = std::move(formula);
    return p;
}
void tie(model::Document& doc, model::BlockBehavior ties) {
    model::measureAll(ties, model::lookupIn(doc));
    doc.setTies(std::move(ties));
}
std::size_t count(const std::string& text, const std::string& what) {
    std::size_t out = 0;
    for (auto at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) {
        ++out;
    }
    return out;
}
const model::BlockParameter& named(const model::Document& doc, const std::string& name) {
    const auto& all = doc.ties().parameters;
    const auto it = std::ranges::find(all, name, &model::BlockParameter::name);
    REQUIRE(it != all.end());
    return *it;
}
/// Gives a dimension another value, with everything that follows.
void set(model::Document& doc, const std::string& name, double value) {
    std::vector<model::BlockValue> values;
    for (const auto& p : doc.ties().parameters) {
        values.push_back(p.name == name ? model::BlockValue{value} : p.drawnValue());
    }
    auto change = commands::tieBlock(doc, doc.ties(), std::move(values), {}, "DIMCONSTRAINT");
    REQUIRE(change);
    commands::UndoStack undo;
    undo.executeAndPush(std::move(*change), doc);
}

/// A plate 100 × 60 with a hole in its middle, an arm at 30° and a text.
model::Document plate(bool onSheet = false) {
    model::Document doc;
    doc.addEntity(geo::ConstructionLine{{0, 0}, {1, 1}, false}); // so that ids are not places
    if (onSheet) {
        const auto sheet = doc.makeLayout();
        doc.setLayouts({sheet});
        doc.setCurrentSpace(sheet.id);
    }
    const auto frame = doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {100, 60}));
    const auto hole = doc.addEntity(geo::Circle{{50, 30}, 10});
    const auto arm = doc.addEntity(geo::LineSegment{{0, 0}, geo::Vec2::fromPolar(40, geo::Angle::fromDegrees(30))});
    model::BlockBehavior ties;
    for (const std::uint32_t side : {0U, 1U, 2U, 3U}) {
        ties.constraints.push_back({side % 2 == 0 ? Kind::Horizontal : Kind::Vertical, {{frame, side}}});
    }
    ties.constraints.push_back({Kind::Fixed, {{frame, 0, Spot::Start}}});
    ties.constraints.push_back({Kind::Coincident, {{frame, 0, Spot::Start}, {arm, 0, Spot::Start}}});
    ties.parameters = {
        measured("Szerokość 1", Measure::Horizontal, {{frame, 0, Spot::Start}, {frame, 0, Spot::End}}),
        measured("H", Measure::Vertical, {{frame, 1, Spot::Start}, {frame, 1, Spot::End}}, "Szerokość 1 * k"),
        measured("x", Measure::Horizontal, {{frame, 0, Spot::Start}, {hole, 0, Spot::Centre}}, "Szerokość 1 / 2"),
        measured("D", Measure::Diameter, {{hole}}),
        measured("L", Measure::Distance, {{arm, 0, Spot::Start}, {arm, 0, Spot::End}}),
        measured("a", Measure::Angle, {{frame, 0}, {arm}}),
    };
    ties.variables = {{"k", "0.6"}, {"spare", "2 * k"}};
    tie(doc, std::move(ties));
    doc.setCurrentSpace(model::SpaceId::model());
    return doc;
}

template <class Geometry>
const Geometry& only(const model::Document& doc) {
    const auto it = std::ranges::find_if(doc.entities(), [](const auto& e) { return std::holds_alternative<Geometry>(e.geometry); });
    REQUIRE(it != doc.entities().end());
    return std::get<Geometry>(it->geometry);
}

void checkPlate(model::Document doc) {
    CHECK(doc.entityCount() == 4); // no dimensions
    CHECK(doc.findLayerByName("*ADSK_CONSTRAINTS") == nullptr);
    CHECK(doc.ties().constraints.size() == 6);
    REQUIRE(doc.ties().parameters.size() == 6);
    CHECK(named(doc, "H").formula == "Szerokość_1*k");
    CHECK(named(doc, "D").formula.empty());
    CHECK(named(doc, "a").drawnValue().x == Approx(geo::Angle::fromDegrees(30).radians()));

    set(doc, "Szerokość_1", 200);
    const auto& frame = only<geo::Polyline>(doc);
    CHECK(frame.vertices[2].position.x == Approx(200));
    CHECK(frame.vertices[2].position.y == Approx(120));
    CHECK(only<geo::Circle>(doc).center.x == Approx(100));
    CHECK(only<geo::LineSegment>(doc).length() == Approx(40));
}

std::filesystem::path sample(const std::string& version) {
    return std::filesystem::path{PONGOCAD_TEST_DATA} / ("autocad_constraints_" + version + ".dxf");
}

} // namespace

TEST_CASE("DXF keeps constraints and dimensions of a drawing", "[io][dxf][constraints][formulas]") {
    const auto text = written(plate());
    CHECK(count(text, "\nDIMENSION\n") == 6);
    CHECK(count(text, "\n*ADSK_CONSTRAINTS\n") == 7); // and the layer
    CHECK(text.find('\x1e') == std::string::npos);
    // AutoCAD drops an angle whose second line does not come first there.
    const auto angle = text.find("\nAcDb2LineAngularDimension\n");
    REQUIRE(angle != std::string::npos);
    CHECK(text.find("\n 14\n34.64", angle) < text.find("\n  0\n", angle));

    const auto doc = readBack(text);
    REQUIRE(doc.ties().variables.size() == 2);
    CHECK(doc.ties().variables[1] == model::BlockVariable{"spare", "2*k"});
    checkPlate(doc);
    CHECK(written(readBack(written(doc))) == written(doc));
}

TEST_CASE("DXF keeps constraints on a layout", "[io][dxf][constraints]") {
    auto doc = plate(true);
    SECTION("the first one") {}
    SECTION("another one") {
        auto layouts = doc.layouts();
        layouts.insert(layouts.begin(), doc.makeLayout());
        doc.setLayouts(layouts);
        REQUIRE(doc.layouts().size() == 2);
    }
    const auto read = readBack(written(doc));
    checkPlate(read);
    CHECK(std::ranges::count_if(read.entities(), [](const auto& e) { return !e.space.isModel(); }) == 3);
}

TEST_CASE("DXF gets the constraints that AutoCAD can have", "[io][dxf][constraints][formulas]") {
    model::Document doc;
    const auto a = doc.addEntity(geo::LineSegment{{0, 0}, {100, 0}});
    const auto b = doc.addEntity(geo::LineSegment{{100, 0}, {100, 50}});
    const auto place = doc.addEntity(geo::Point{{100, 50}});
    model::BlockBehavior ties;
    ties.constraints = {{Kind::Horizontal, {{a}}}, {Kind::Coincident, {{b, 0, Spot::End}, {place, 0, Spot::Centre}}}};
    ties.parameters = {
        measured("W", Measure::Horizontal, {{a, 0, Spot::Start}, {a, 0, Spot::End}}),
        measured("toPoint", Measure::Vertical, {{a, 0, Spot::End}, {place, 0, Spot::Centre}}),
        measured("H", Measure::Distance, {{b, 0, Spot::Start}, {b, 0, Spot::End}}, "toPoint"),
    };
    if (!model::canHold(ties.constraints[1], model::lookupIn(doc))) {
        for (auto* places : {&ties.constraints[1].places[1], &ties.parameters[1].measure->places[1]}) {
            places->spot = Spot::Start;
        }
    }
    REQUIRE(model::canHold(ties.constraints[1], model::lookupIn(doc)));
    tie(doc, ties);
    const auto read = readBack(written(doc));
    CHECK(read.entityCount() == 3);
    REQUIRE(read.ties().constraints.size() == 1);
    CHECK(read.ties().constraints[0].kind == Kind::Horizontal);
    REQUIRE(read.ties().parameters.size() == 2);
    CHECK(named(read, "H").drawnValue().x == Approx(50));
    CHECK(!named(read, "H").formula.contains("toPoint"));
}

TEST_CASE("DXF keeps constraints of a drawing next to those of blocks", "[io][dxf][constraints][block]") {
    auto doc = plate();
    model::Entity side;
    side.id = model::EntityId{1};
    side.layerId = model::LayerId{1};
    side.geometry = geo::LineSegment{{0, 0}, {30, 0}};
    model::BlockTraits traits;
    traits.behavior.constraints = {{Kind::Horizontal, {{model::EntityId{1}}}}, {Kind::Fixed, {{model::EntityId{1}, 0, Spot::Start}}}};
    traits.behavior.parameters = {measured("W", Measure::Horizontal, {{model::EntityId{1}, 0, Spot::Start}, {model::EntityId{1}, 0, Spot::End}})};
    REQUIRE(doc.defineBlock(model::makeBlock("Bar", {}, {side}, traits)));
    const auto longer = model::withValues(doc.findBlock("Bar"), {{70}});
    REQUIRE(longer);
    doc.addEntity(model::Insert{longer, {500, 0}, 1, 1, {}});

    const auto read = readBack(written(doc));
    CHECK(read.ties().constraints.size() == 6);
    CHECK(read.ties().parameters.size() == 6);
    REQUIRE(read.findBlock("Bar"));
    CHECK(read.findBlock("Bar")->traits.behavior.constraints.size() == 2);
    CHECK(model::parameterValue(*only<model::Insert>(read).block, 0).x == Approx(70));
}

TEST_CASE("Only variables go to DXF too", "[io][dxf][formulas]") {
    model::Document doc;
    doc.addEntity(geo::LineSegment{{0, 0}, {100, 0}});
    model::BlockBehavior ties;
    ties.variables = {{"n", "3"}};
    doc.setTies(ties);
    CHECK(readBack(written(doc)).ties().variables == ties.variables);
}

TEST_CASE("Constraints of a drawing are read from files of AutoCAD", "[io][dxf][constraints][formulas]") {
    for (const auto* version : {"2007", "2018"}) {
        INFO(version);
        auto doc = readFrom(sample(version));
        CHECK(doc.entityCount() == 3);
        CHECK(doc.findLayerByName("*ADSK_CONSTRAINTS") == nullptr);
        const auto& ties = doc.ties();
        CHECK(ties.constraints.size() == 3); // joined, level, perpendicular
        REQUIRE(ties.parameters.size() == 3);
        CHECK(named(doc, "d2").formula == "d1/n");
        CHECK(named(doc, "dia1").measure->kind == Measure::Diameter);
        REQUIRE(ties.variables.size() == 1);
        CHECK(ties.variables[0] == model::BlockVariable{"n", "2"});
        set(doc, "d1", 300);
        CHECK(std::get<geo::LineSegment>(doc.entities()[1].geometry).length() == Approx(150));
    }
}

TEST_CASE("A point said to lie on itself does not hang the reader", "[io][dxf][constraints]") {
    std::ifstream in{sample("2007"), std::ios::binary};
    std::string text{std::istreambuf_iterator<char>{in}, {}};
    std::erase(text, '\r');
    const auto point = text.find("AcConstrainedImplicitPoint");
    REQUIRE(point != std::string::npos);
    const auto valueAfter = [&](const std::string& code, std::size_t from) { return text.find(code, from) + code.size(); };
    const auto own = valueAfter("\n 90\n", point);
    const auto id = text.substr(own, text.find('\n', own) - own);
    const auto on = valueAfter("-1\n 90\n", valueAfter("\n280\n", point));
    text.replace(on, text.find('\n', on) - on, id);
    CHECK(readBack(text).entityCount() == 3);
}

TEST_CASE("What is not known in a drawing of AutoCAD is left out alone", "[io][dxf][constraints]") {
    for (const auto* version : {"2007", "2018"}) {
        INFO(version);
        std::ifstream in{sample(version), std::ios::binary};
        std::string text{std::istreambuf_iterator<char>{in}, {}};
        std::erase(text, '\r');
        const std::string known = "AcPerpendicularConstraint";
        const auto at = text.find(known);
        REQUIRE(at != std::string::npos);
        text.replace(at, known.size(), "AcSymmetricConstraint");
        const auto doc = readBack(text);
        CHECK(doc.ties().constraints.size() == 2);
        CHECK(doc.ties().parameters.size() == 3);
    }
}
