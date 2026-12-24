#include <microcad/core/commands/Audit.hpp>

#include <catch2/catch_test_macros.hpp>

namespace commands = microcad::core::commands;
namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;

using Ids = std::vector<model::EntityId>;

TEST_CASE("AUDIT finds objects without any size and empty texts", "[audit]") {
    model::Document document;
    document.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    const auto dot = document.addEntity(geo::LineSegment{{5, 5}, {5, 5}});
    const auto none = document.addEntity(geo::Circle{{0, 0}, 0.0});
    geo::Polyline still;
    still.vertices = {geo::Vec2{1, 1}, geo::Vec2{1, 1}};
    const auto same = document.addEntity(still);
    geo::Text text;
    text.content = " \n";
    const auto blank = document.addEntity(text);
    text.content = "Hall";
    document.addEntity(text);
    text.content.clear();
    text.attribute = geo::AttributeDefinition{};
    document.addEntity(text); // has a tag to show
    const auto found = commands::findFaults(document);
    CHECK(found.empty == Ids{dot, none, same, blank});
    CHECK(found.doubles.empty());
}

TEST_CASE("AUDIT finds doubles that look the same", "[audit]") {
    model::Document document;
    document.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    const auto again = document.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    const auto back = document.addEntity(geo::LineSegment{{10, 0}, {0, 0}});
    document.addEntity(geo::LineSegment{{0, 0}, {10, 0}}, std::nullopt, model::ColorRgb{255, 0, 0});
    document.addEntity(geo::LineSegment{{0, 0}, {10, 0}}, document.layers()[1].id);
    document.addEntity(geo::LineSegment{{0, 0}, {10, 0.001}});
    document.addEntity(geo::Circle{{0, 0}, 5});
    const auto ring = document.addEntity(geo::Circle{{0, 0}, 5});
    auto found = commands::findFaults(document);
    CHECK(found.empty.empty());
    CHECK(found.doubles == Ids{again, back, ring});

    auto locked = document.layers().front();
    locked.locked = true;
    REQUIRE(document.updateLayer(locked));
    CHECK(commands::findFaults(document).count() == 0);
}

TEST_CASE("AUDIT compares only objects of the same sheet", "[audit]") {
    model::Document document;
    document.addEntity(geo::Circle{{0, 0}, 5});
    const auto sheet = document.makeLayout();
    document.setLayouts({sheet});
    document.setCurrentSpace(sheet.id);
    document.addEntity(geo::Circle{{0, 0}, 5});
    CHECK(commands::findFaults(document).count() == 0);
}
