#include <pongocad/core/commands/Repeats.hpp>
#include <pongocad/core/model/Block.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <numbers>

using namespace pongocad::core;
namespace geo = geometry;

namespace {

/// A valve: two lines, an arc and a small circle; no side of it is like another.
std::vector<model::EntityId> addSign(model::Document& document, const geo::Vec2& at, double degrees = 0.0, bool mirrored = false) {
    std::vector<model::EntityId> out;
    for (model::EntityGeometry part : std::initializer_list<model::EntityGeometry>{
             geo::LineSegment{{0, 0}, {6, 0}}, geo::LineSegment{{6, 0}, {6, 2}},
             geo::Arc{{0, 0}, 3, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(70)}, geo::Circle{{5, 1}, 0.5}
         }) {
        if (mirrored) {
            part = model::mirrorGeometry(part, {0, 0}, {0, 1});
        }
        part = model::rotateGeometry(part, {0, 0}, geo::Angle::fromDegrees(degrees));
        out.push_back(document.addEntity(model::translateGeometry(part, at)));
    }
    return out;
}

/// What is seen: every object of the drawing, those of inserts taken apart.
std::vector<geo::BoundingBox> seen(const model::Document& document) {
    std::vector<geo::BoundingBox> out;
    for (const auto& entity : document.entities()) {
        if (std::holds_alternative<model::Insert>(entity.geometry)) {
            for (const auto& part : model::partsOf(entity)) {
                out.push_back(part.boundingBox());
            }
        } else {
            out.push_back(entity.boundingBox());
        }
    }
    return out;
}

bool isSameSight(const std::vector<geo::BoundingBox>& a, const std::vector<geo::BoundingBox>& b) {
    return a.size() == b.size() && std::ranges::all_of(a, [&](const auto& box) {
        return std::ranges::any_of(b, [&](const auto& other) { return geo::areClose(box.min, other.min, 1e-6) && geo::areClose(box.max, other.max, 1e-6); });
    });
}

} // namespace

TEST_CASE("Copies of a shape are found and become inserts", "[commands][repeats]") {
    model::Document document;
    const auto sample = addSign(document, {0, 0});
    addSign(document, {50, 20});
    addSign(document, {80, -10}, 37.0);
    addSign(document, {120, 40}, 90.0, true);
    document.addEntity(geo::LineSegment{{-500, 0}, {500, 0}}); // a pipe through the first one
    document.addEntity(geo::Circle{{205, 1}, 0.5});             // a part only
    const auto before = seen(document);

    const auto found = commands::findCopies(document, sample);
    REQUIRE(found);
    REQUIRE(found->copies.size() == 3);
    CHECK(std::ranges::count_if(found->copies, &commands::ShapeCopy::mirrored) == 1);

    const commands::NamedRepeat named{*found, "Valve"};
    auto command = commands::repeatsToBlocks(document, {&named, 1});
    REQUIRE(command);
    commands::UndoStack undo;
    undo.executeAndPush(std::move(*command), document);
    CHECK(document.entityCount() == 6);
    CHECK(document.findBlock("Valve") != nullptr);
    CHECK(isSameSight(before, seen(document)));
    CHECK_FALSE(commands::repeatsToBlocks(document, {&named, 1})); // the name is taken
    undo.undo(document);
    CHECK(document.entityCount() == 18);
    CHECK(document.findBlock("Valve") == nullptr);
}

TEST_CASE("Only what looks and is arranged the same is a copy", "[commands][repeats]") {
    model::Document document;
    const auto sample = addSign(document, {0, 0});
    auto other = addSign(document, {50, 0});
    SECTION("another colour") {
        auto entity = *document.findEntity(other[1]);
        entity.color = model::ColorRgb{255, 0, 0, false};
        document.updateEntity(entity);
    }
    SECTION("a part moved") {
        auto entity = *document.findEntity(other[3]);
        entity.geometry = geo::Circle{{55, 1.2}, 0.5};
        document.updateEntity(entity);
    }
    SECTION("a locked layer") {
        const auto id = document.addLayer("Locked", {});
        auto layer = *document.findLayer(id);
        layer.locked = true;
        document.updateLayer(layer);
        auto entity = *document.findEntity(other[0]);
        entity.layerId = id;
        document.updateEntity(entity);
    }
    const auto found = commands::findCopies(document, sample);
    REQUIRE(found);
    CHECK(found->copies.empty());
}

TEST_CASE("Shapes of circles alone are turned by the second one", "[commands][repeats]") {
    model::Document document;
    const std::vector sample{document.addEntity(geo::Circle{{0, 0}, 2}), document.addEntity(geo::Circle{{10, 0}, 1})};
    document.addEntity(geo::Circle{{100, 100}, 2});
    document.addEntity(geo::Circle{{100, 110}, 1});
    document.addEntity(geo::Circle{{200, 100}, 2}); // alone
    const auto found = commands::findCopies(document, sample);
    REQUIRE(found);
    REQUIRE(found->copies.size() == 1);
    CHECK(std::abs(found->copies.front().rotation.degrees() - 90.0) < 1e-6);
}

TEST_CASE("Repeated shapes are found by themselves", "[commands][repeats]") {
    model::Document document;
    for (int i = 0; i < 12; ++i) {
        addSign(document, {i * 40.0, 100.0}, i * 25.0, i % 3 == 0);
        document.addEntity(geo::Point{{i * 40.0, 300.0}}); // no symbols
    }
    for (int i = 0; i < 2; ++i) { // too few
        document.addEntity(geo::Polyline{.vertices = {{{i * 40.0, 200}}, {{i * 40.0 + 5, 200}}, {{i * 40.0 + 5, 207}}, {{i * 40.0, 203}}}, .closed = true});
    }
    const auto before = seen(document);
    const auto found = commands::findRepeats(document);
    REQUIRE(found.size() == 1);
    CHECK(found.front().sample.size() == 4);
    CHECK(found.front().copies.size() == 11);
    const commands::NamedRepeat named{found.front(), "Sign"};
    auto command = commands::repeatsToBlocks(document, {&named, 1});
    REQUIRE(command);
    (*command)->execute(document);
    CHECK(isSameSight(before, seen(document)));
}
