// Selecting objects with a freely drawn outline.

#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Lasso.hpp>

#include <catch2/catch_test_macros.hpp>

#include <vector>

using namespace pongocad::core;
namespace geo = pongocad::core::geometry;

namespace {

/// An L: its box is 100 x 100, the upper right quarter is not in it.
const std::vector<geo::Vec2> kCorner{{0, 0}, {100, 0}, {100, 50}, {50, 50}, {50, 100}, {0, 100}};

struct Case {
    const char* what;
    model::EntityGeometry geometry;
    bool inside;
    bool touches;
};

geo::Text textAt(const geo::Vec2& at) {
    geo::Text text;
    text.content = "A";
    text.height = 5.0;
    text.position = at;
    return text;
}

} // namespace

TEST_CASE("A lasso takes what is in its outline, not in its box", "[model][lasso]") {
    const std::vector<Case> cases{
        {"line in", geo::LineSegment{{10, 10}, {90, 40}}, true, true},
        {"line in the missing quarter", geo::LineSegment{{60, 60}, {90, 90}}, false, false},
        {"both ends in, middle out", geo::LineSegment{{40, 95}, {95, 40}}, false, true},
        {"line across, ends out", geo::LineSegment{{-10, 20}, {110, 20}}, false, true},
        {"circle in", geo::Circle{{25, 25}, 20.0}, true, true},
        {"circle around the lasso", geo::Circle{{50, 50}, 500.0}, false, false},
        {"circle over the inner corner", geo::Circle{{50, 50}, 10.0}, false, true},
        {"arc in the missing quarter", geo::Arc{{75, 75}, 10.0, {}, geo::Angle::fromDegrees(90)}, false, false},
        {"point in", geo::Point{{25, 75}}, true, true},
        {"point out", geo::Point{{75, 75}}, false, false},
        {"construction line", geo::ConstructionLine{{0, 20}, {1, 0}}, false, true},
        {"text in", textAt({10, 10}), true, true},
        {"text out", textAt({75, 75}), false, false},
        {"rectangle in", geo::Polyline::makeRectangle({5, 5}, {45, 95}), true, true},
        {"rectangle over the missing quarter", geo::Polyline::makeRectangle({60, 60}, {120, 120}), false, false},
    };
    for (const auto& c : cases) {
        INFO(c.what);
        CHECK(model::isInsideLasso(c.geometry, kCorner) == c.inside);
        CHECK(model::touchesLasso(c.geometry, kCorner) == c.touches);
    }
    // Drawn there and back it is a line.
    const std::vector<geo::Vec2> straight{{0, 0}, {10, 0}};
    CHECK(model::touchesLasso(geo::LineSegment{{5, -5}, {5, 5}}, straight));
    CHECK_FALSE(model::isInsideLasso(geo::LineSegment{{2, 0}, {5, 0}}, straight));
}

TEST_CASE("A lasso looks at the objects of a block", "[model][lasso]") {
    model::Document doc;
    model::Entity line;
    line.geometry = geo::LineSegment{{0, 0}, {10, 10}};
    doc.defineBlock(model::makeBlock("Mark", {0, 0}, {line}));
    model::Insert insert;
    insert.block = doc.findBlock("Mark");
    insert.position = {20, 20};
    CHECK(model::isInsideLasso(insert, kCorner));
    insert.position = {45, 45}; // over the inner corner
    CHECK_FALSE(model::isInsideLasso(insert, kCorner));
    CHECK(model::touchesLasso(insert, kCorner));
    insert.position = {70, 70};
    CHECK_FALSE(model::touchesLasso(insert, kCorner));
}
