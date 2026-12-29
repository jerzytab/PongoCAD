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
