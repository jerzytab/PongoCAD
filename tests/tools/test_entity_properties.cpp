#include <catch2/catch_test_macros.hpp>

#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/tools/EntityProperties.hpp>
#include <pongocad/tools/QuickSelect.hpp>

#include <string>
#include <variant>
#include <vector>

namespace {

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
using namespace pongocad::tools;

const PropertyRow* rowOf(const PropertySheet& sheet, std::string_view key) {
    for (const auto& row : sheet.rows) {
        if (row.key == key) {
            return &row;
        }
    }
    return nullptr;
}

double numberOf(const PropertySheet& sheet, std::string_view key) {
    const auto* row = rowOf(sheet, key);
    REQUIRE(row != nullptr);
    REQUIRE(row->value.has_value());
    REQUIRE(std::holds_alternative<double>(*row->value));
    return std::get<double>(*row->value);
}

/// Applies a property change through the command, as the palette does.
void apply(model::Document& doc, std::vector<model::EntityId> ids, std::string_view key, PropertyValue value) {
    auto command = makePropertyChange(doc, ids, key, value);
    REQUIRE(command != nullptr);
    command->execute(doc);
}

} // namespace

TEST_CASE("Properties of nothing selected", "[tools][properties]") {
    model::Document doc;
    const auto sheet = describeSelection(doc, {});
    CHECK(sheet.title == "Brak wyboru");
    CHECK(sheet.rows.empty());
}

TEST_CASE("Properties of one line show its geometry", "[tools][properties]") {
    model::Document doc;
    const std::vector ids{doc.addEntity(geo::LineSegment{{0.0, 0.0}, {3.0, 4.0}})};
    const auto sheet = describeSelection(doc, ids);
    CHECK(sheet.title == "Linia");
    CHECK(geo::isClose(numberOf(sheet, "end.x"), 3.0));
    CHECK(geo::isClose(numberOf(sheet, "length"), 5.0));
    CHECK(rowOf(sheet, "length")->readOnly == false);
    CHECK(rowOf(sheet, "angle")->readOnly);
    REQUIRE(rowOf(sheet, "layer") != nullptr);
    CHECK(std::get<model::LayerId>(*rowOf(sheet, "layer")->value) == doc.activeLayerId());
}

TEST_CASE("Editing a line's length keeps its start and direction", "[tools][properties]") {
    model::Document doc;
    const std::vector ids{doc.addEntity(geo::LineSegment{{0.0, 0.0}, {3.0, 4.0}})};
    apply(doc, ids, "length", 10.0);
    const auto& line = std::get<geo::LineSegment>(doc.findEntity(ids[0])->geometry);
    CHECK(geo::areClose(line.end, geo::Vec2{6.0, 8.0}, 1e-9));
}

TEST_CASE("Different values show as varies and an edit sets them all", "[tools][properties]") {
    model::Document doc;
    const std::vector ids{
        doc.addEntity(geo::Circle{{0.0, 0.0}, 1.0}),
        doc.addEntity(geo::Circle{{5.0, 0.0}, 2.0}),
    };
    auto sheet = describeSelection(doc, ids);
    CHECK(sheet.title == "Okrąg (2)");
    CHECK_FALSE(rowOf(sheet, "radius")->value.has_value());
    CHECK(geo::isClose(numberOf(sheet, "center.y"), 0.0));

    apply(doc, ids, "diameter", 6.0);
    sheet = describeSelection(doc, ids);
    CHECK(geo::isClose(numberOf(sheet, "radius"), 3.0));
    CHECK(geo::isClose(numberOf(sheet, "area"), geo::kPi * 9.0, 1e-9));
}

TEST_CASE("Mixed object types show only common properties", "[tools][properties]") {
    model::Document doc;
    const auto red = doc.addLayer("Czerwona", model::ColorRgb{255, 0, 0});
    const std::vector ids{
        doc.addEntity(geo::Circle{{0.0, 0.0}, 1.0}),
        doc.addEntity(geo::LineSegment{{0.0, 0.0}, {1.0, 0.0}}),
    };
    auto sheet = describeSelection(doc, ids);
    CHECK(sheet.title == "Wszystkie (2)");
    CHECK(rowOf(sheet, "radius") == nullptr);
    CHECK(rowOf(sheet, "color") != nullptr);

    auto command = makePropertyChange(doc, ids, "layer", red);
    REQUIRE(command);
    command->execute(doc);
    for (const auto id : ids) {
        CHECK(doc.findEntity(id)->layerId == red);
    }
    command->undo(doc);
    CHECK(doc.findEntity(ids[0])->layerId == doc.activeLayerId());
}

TEST_CASE("Invalid or no-op property edits make no command", "[tools][properties]") {
    model::Document doc;
    const std::vector ids{doc.addEntity(geo::Circle{{0.0, 0.0}, 1.0})};
    CHECK(makePropertyChange(doc, ids, "radius", -1.0) == nullptr);
    CHECK(makePropertyChange(doc, ids, "radius", 1.0) == nullptr); // unchanged
    CHECK(makePropertyChange(doc, ids, "circumference.nope", 1.0) == nullptr);
    CHECK(makePropertyChange(doc, ids, "radius", true) == nullptr); // wrong type
}

TEST_CASE("Arc angles are shown and edited in degrees", "[tools][properties]") {
    model::Document doc;
    const std::vector ids{doc.addEntity(
        geo::Arc{{0.0, 0.0}, 2.0, geo::Angle::fromDegrees(0.0), geo::Angle::fromDegrees(90.0)}
    )};
    auto sheet = describeSelection(doc, ids);
    CHECK(geo::isClose(numberOf(sheet, "endAngle"), 90.0));
    CHECK(geo::isClose(numberOf(sheet, "totalAngle"), 90.0));
    apply(doc, ids, "endAngle", 180.0);
    sheet = describeSelection(doc, ids);
    CHECK(geo::isClose(numberOf(sheet, "arcLength"), 2.0 * geo::kPi, 1e-9));
}

TEST_CASE("A polyline can be closed from the palette", "[tools][properties]") {
    model::Document doc;
    geo::Polyline poly;
    poly.vertices = {{{0.0, 0.0}}, {{4.0, 0.0}}, {{4.0, 3.0}}};
    const std::vector ids{doc.addEntity(poly)};
    auto sheet = describeSelection(doc, ids);
    CHECK(geo::isClose(numberOf(sheet, "length"), 7.0));
    CHECK(rowOf(sheet, "area") == nullptr);

    apply(doc, ids, "closed", true);
    sheet = describeSelection(doc, ids);
    CHECK(geo::isClose(numberOf(sheet, "length"), 12.0));
    CHECK(geo::isClose(numberOf(sheet, "area"), 6.0));
}

// --- QSELECT ----------------------------------------------------------------

TEST_CASE("Quick select finds objects by type and layer", "[tools][qselect]") {
    model::Document doc;
    const auto walls = doc.addLayer("Ściany", model::ColorRgb{255, 255, 0});
    const auto c1 = doc.addEntity(geo::Circle{{0.0, 0.0}, 1.0});
    const auto c2 = doc.addEntity(geo::Circle{{5.0, 0.0}, 1.0}, walls);
    const auto l1 = doc.addEntity(geo::LineSegment{{0.0, 0.0}, {1.0, 0.0}}, walls);

    QuickSelectQuery query;
    query.type = QuickSelectType::Circle;
    CHECK(quickSelect(doc, query, {}) == std::vector{c1, c2});

    query.type = QuickSelectType::Any;
    query.layer = walls;
    CHECK(quickSelect(doc, query, {}) == std::vector{c2, l1});

    query.layerNot = true;
    CHECK(quickSelect(doc, query, {}) == std::vector{c1});
}

TEST_CASE("Quick select can search only inside the current selection", "[tools][qselect]") {
    model::Document doc;
    const auto red = model::ColorRgb{255, 0, 0};
    const auto a = doc.addEntity(geo::Circle{{0.0, 0.0}, 1.0}, std::nullopt, red);
    const auto b = doc.addEntity(geo::Circle{{5.0, 0.0}, 1.0}, std::nullopt, red);
    doc.addEntity(geo::Circle{{9.0, 0.0}, 1.0});

    QuickSelectQuery query;
    query.color = red;
    query.withinSelection = true;
    const std::vector current{b};
    CHECK(quickSelect(doc, query, current) == std::vector{b});
    query.withinSelection = false;
    CHECK(quickSelect(doc, query, current) == std::vector{a, b});
}

TEST_CASE("A dimension can be let go and tied again", "[tools][properties][links]") {
    model::Document doc;
    pongocad::core::commands::UndoStack undo;
    doc.addEntity(geo::LineSegment{{0.0, 0.0}, {10.0, 0.0}});
    geo::Dimension d;
    d.second = {10.0, 0.0};
    d.linePoint = {10.0, 5.0};
    const std::vector dimension{doc.addEntity(d)};
    const auto linked = [&] {
        const auto sheet = describeSelection(doc, dimension);
        const auto row = std::ranges::find(sheet.rows, "linked", &PropertyRow::key);
        REQUIRE(row != sheet.rows.end());
        return std::get<bool>(row->value.value());
    };
    CHECK_FALSE(linked());
    undo.executeAndPush(makePropertyChange(doc, dimension, "linked", true), doc);
    CHECK(linked());
    undo.executeAndPush(makePropertyChange(doc, dimension, "linked", false), doc);
    CHECK_FALSE(linked());
    CHECK(makePropertyChange(doc, dimension, "linked", false) == nullptr);
}

TEST_CASE("The text of a line is a property", "[tools][properties][linetext]") {
    model::Document doc;
    pongocad::core::commands::UndoStack undo;
    const auto water = doc.defineLinetype("w", "", geo::LinePattern{.dashes = {46.0, -4.0}, .marks = {{.at = 48.0, .text = "w", .height = 1.5}}});
    const auto a = doc.addEntity(geo::LineSegment{{0, 0}, {100, 0}}, std::nullopt, std::nullopt, water);
    const auto b = doc.addEntity(geo::Circle{{0, 0}, 50}, std::nullopt, std::nullopt, water);
    const auto plain = doc.addEntity(geo::Circle{{0, 0}, 60});
    const auto shown = [&](std::vector<model::EntityId> chosen) -> std::optional<PropertyRow> {
        const auto sheet = describeSelection(doc, chosen);
        const auto row = std::ranges::find(sheet.rows, "line_text", &PropertyRow::key);
        return row != sheet.rows.end() ? std::optional{*row} : std::nullopt;
    };
    CHECK_FALSE(shown({plain}));
    CHECK_FALSE(shown({a, plain}));
    REQUIRE(shown({a, b}));
    CHECK(std::get<std::string>(shown({a, b})->value.value()) == "w");
    CHECK(makePropertyChange(doc, std::vector{a}, "line_text", std::string{"w"}) == nullptr);
    CHECK(makePropertyChange(doc, std::vector{a}, "line_text", std::string{""}) == nullptr);
    CHECK(makePropertyChange(doc, std::vector{plain}, "line_text", std::string{"x"}) == nullptr);
    undo.executeAndPush(makePropertyChange(doc, std::vector{a}, "line_text", std::string{"w100"}), doc);
    CHECK(std::get<std::string>(shown({a})->value.value()) == "w100");
    CHECK_FALSE(shown({a, b})->value.has_value()); // they differ
}

TEST_CASE("The width of polylines in properties", "[tools][properties][width]") {
    model::Document doc;
    geo::Polyline line;
    line.vertices = {{{0.0, 0.0}, 0.0, 1.0, 1.0}, {{5.0, 0.0}, 0.0, 3.0, 0.0}, {{9.0, 0.0}}};
    const std::vector ids{doc.addEntity(line)};
    REQUIRE(rowOf(describeSelection(doc, ids), "globalWidth") != nullptr);
    CHECK_FALSE(rowOf(describeSelection(doc, ids), "globalWidth")->value.has_value()); // it varies
    apply(doc, ids, "globalWidth", 2.0);
    CHECK(geo::isClose(numberOf(describeSelection(doc, ids), "globalWidth"), 2.0));
    CHECK(makePropertyChange(doc, ids, "globalWidth", -1.0) == nullptr);
}
