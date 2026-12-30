#include <pongocad/core/commands/FindText.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/tools/ObjectFilter.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
using namespace pongocad::tools;
using Ids = std::vector<model::EntityId>;
using enum FilterComparison;

TEST_CASE("A pattern fits the whole text", "[tools][filter]") {
    using pongocad::core::commands::matchesPattern;
    CHECK(matchesPattern("Osie główne", "osie*"));
    CHECK(matchesPattern("ŁUK", "łuk"));
    CHECK(matchesPattern("DN100", "DN?00"));
    CHECK(matchesPattern("a-b-c", "*-c"));
    CHECK(matchesPattern("", "*"));
    CHECK_FALSE(matchesPattern("Osie główne", "osie"));
    CHECK_FALSE(matchesPattern("DN100", "DN?"));
    CHECK_FALSE(matchesPattern("", "?"));
}

TEST_CASE("Objects are filtered by their properties", "[tools][filter]") {
    model::Document doc;
    const auto axes = doc.addLayer("Trasy", {255, 0, 0});
    const auto small = doc.addEntity(geo::Circle{{0, 0}, 20}, axes);
    const auto large = doc.addEntity(geo::Circle{{0, 0}, 80}, axes);
    const auto other = doc.addEntity(geo::Circle{{0, 0}, 80});
    const auto line = doc.addEntity(geo::LineSegment{{0, 0}, {50, 0}}, axes);

    const FilterCondition circle{.key = kObjectTypeKey, .value = std::string{"Circle"}};
    const FilterCondition onAxes{.key = "layer", .value = std::string{"tra*"}};
    const FilterCondition wide{.key = "radius", .comparison = Greater, .value = 50.0};
    CHECK(filterObjects(doc, {}).empty());
    CHECK(filterObjects(doc, {.conditions = {circle}}) == Ids{small, large, other});
    CHECK(filterObjects(doc, {.conditions = {circle, onAxes, wide}}) == Ids{large});
    CHECK(filterObjects(doc, {.anyIsEnough = true, .conditions = {onAxes, wide}}) == Ids{small, large, other, line});

    // A line has no radius, so nothing about it is true.
    CHECK(filterObjects(doc, {.conditions = {{.key = "radius", .comparison = NotEqual, .value = 80.0}}}) == Ids{small});
    CHECK(filterObjects(doc, {.conditions = {{.key = "layer", .comparison = NotEqual, .value = std::string{"Trasy"}}}}) == Ids{other});

    // What reads the same is the same.
    CHECK(filterObjects(doc, {.conditions = {{.key = "radius", .value = 20.00001}}}) == Ids{small});
    CHECK(filterObjects(doc, {.conditions = {{.key = "radius", .comparison = Greater, .value = 79.99999}}}).empty());
    CHECK(filterObjects(doc, {.conditions = {{.key = "radius", .comparison = LessOrEqual, .value = 20.0}}}) == Ids{small});

    const auto properties = filterProperties(doc);
    CHECK(properties.front().row.key == kObjectTypeKey);
    CHECK(properties.front().values == std::vector<FilterValue>{std::string{"Circle"}, std::string{"Line"}});
    const auto radius = std::ranges::find(properties, "radius", [](const auto& p) { return p.row.key; });
    REQUIRE(radius != properties.end());
    CHECK(radius->values == std::vector<FilterValue>{20.0, 80.0});
    CHECK_FALSE(radius->row.value.has_value());

    CHECK(conditionsLike(doc, Ids{small, large}).size() == 3);
    CHECK(conditionsLike(doc, Ids{small, line}).size() == 2); // of different types
    CHECK(filterObjects(doc, {.conditions = conditionsLike(doc, Ids{small})}) == Ids{small, large});
}

TEST_CASE("Numbers and dates in the data have an order", "[tools][filter][data]") {
    model::Document doc;
    doc.setDataSets({{"Plot", {{"Size", model::DataKind::Number, {}}, {"Bought", model::DataKind::Date, {}}}}});
    const auto add = [&](model::ObjectData::Values values) {
        const auto id = doc.addEntity(geo::Circle{{0, 0}, 20});
        auto entity = *doc.findEntity(id);
        model::ObjectData data;
        data.sets["Plot"] = std::move(values);
        entity.data = std::make_shared<const model::ObjectData>(std::move(data));
        doc.updateEntity(entity);
        return id;
    };
    const auto small = add({{"Size", "90"}, {"Bought", "2025-05-01"}});
    const auto large = add({{"Size", "1200.5"}, {"Bought", "2026-01-15"}});
    const auto empty = add({});
    doc.addEntity(geo::Circle{{0, 0}, 20}); // without the set
    const auto found = [&](const char* field, FilterComparison comparison, FilterValue value) {
        return filterObjects(doc, {.conditions = {{.key = std::string{"data:Plot\x1f"} + field, .comparison = comparison, .value = std::move(value)}}});
    };
    CHECK(found("Size", Greater, 500.0) == Ids{large}); // as texts 90 would be more
    CHECK(found("Size", LessOrEqual, 90.0) == Ids{small});
    CHECK(found("Size", Equal, 1200.5) == Ids{large});
    CHECK(found("Size", NotEqual, 90.0) == Ids{large, empty});
    CHECK(found("Size", Equal, std::string{}) == Ids{empty});
    CHECK(found("Size", NotEqual, std::string{}) == Ids{small, large});
    CHECK(found("Bought", Less, std::string{"2026-01-01"}) == Ids{small});
    CHECK(found("Bought", GreaterOrEqual, std::string{"2025-05-01"}) == Ids{small, large});
    CHECK(found("Bought", Equal, std::string{"2026-*"}) == Ids{large});

    const auto properties = filterProperties(doc);
    const auto size = std::ranges::find(properties, "data:Plot\x1fSize", [](const auto& p) { return p.row.key; });
    REQUIRE(size != properties.end());
    CHECK(size->values == std::vector<FilterValue>{std::string{}, 90.0, 1200.5});
}
