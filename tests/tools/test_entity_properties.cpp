#include <catch2/catch_test_macros.hpp>

#include <opencad2d/core/geometry/Primitives.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/core/model/Document.hpp>
#include <opencad2d/tools/EntityProperties.hpp>
#include <opencad2d/tools/QuickSelect.hpp>

#include <string>
#include <variant>
#include <vector>

namespace {

namespace geo = opencad2d::core::geometry;
namespace model = opencad2d::core::model;
using namespace opencad2d::tools;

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

// --- SZYBWYB ----------------------------------------------------------------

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
