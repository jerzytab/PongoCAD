#include "fake_host.hpp"

#include <microcad/core/commands/Paste.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Measure.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>

using namespace microcad::test;

namespace {

model::Entity part(model::EntityGeometry geometry) {
    model::Entity out;
    out.geometry = std::move(geometry);
    out.layerId = model::LayerId{1};
    return out;
}

geo::Polyline polyline(std::vector<geo::Vec2> points, bool closed) {
    geo::Polyline out;
    out.closed = closed;
    for (const auto& p : points) {
        out.vertices.emplace_back(p, 0.0);
    }
    return out;
}

InsertSource sign(model::SignKind kind, std::vector<model::Entity> parts) {
    model::Document doc;
    const auto layer = doc.addLayer("ZNAK", {0, 128, 0});
    model::BlockTraits traits;
    traits.sign = kind;
    const auto id = doc.addEntity(model::Insert{model::makeBlock("Znak", {}, std::move(parts), traits), {}, 1.0, 1.0, {}}, layer);
    return {std::make_shared<const model::Document>(microcad::core::commands::copyOfObjects(doc, std::array{id})), 0.5};
}

/// Hangs on the first post and has a mark in the middle and at the other post.
InsertSource gate() {
    return sign(model::SignKind::Opening, {
        part(polyline({{0, 0}, {16, 0}}, false)), part(geo::LineSegment{{0, 0}, {0, 3}}),
        part(geo::LineSegment{{8, 0}, {8, 2}}), part(geo::Circle{{16, 0}, 1.0}),
    });
}

const model::Insert& lastInsert(const model::Document& doc) {
    const auto* insert = std::get_if<model::Insert>(&doc.entities().back().geometry);
    REQUIRE(insert != nullptr);
    return *insert;
}

} // namespace

TEST_CASE("A gate cuts the fence between its posts", "[tools][signs][opening]") {
    FakeHost host;
    const auto fence = host.doc.addEntity(polyline({{0, 0}, {100, 0}, {100, 50}}, false));
    host.toolSettings.insertSource = gate();
    auto tool = makeTool(ToolKind::Opening);
    tool->start(host);
    CHECK(host.prompts.back().contains("pierwszy słupek"));
    tool->onPoint(host, {40, 0.5}); // beside the fence
    CHECK(tool->onNumber(host, 6.0, {70, 3}));
    CHECK(host.prompts.back().contains("stronę"));
    CHECK(tool->preview(host.doc, {}, {45, -5}).shapes.size() == 1);
    tool->onPoint(host, {45, -5});

    REQUIRE(host.doc.entityCount() == 3);
    const auto* kept = host.doc.findEntity(fence);
    REQUIRE(kept != nullptr);
    CHECK(geo::areClose(std::get<geo::Polyline>(kept->geometry).vertices.back().position, {40, 0}));
    double left = 0.0;
    for (const auto& entity : host.doc.entities()) {
        left += model::curveLength(entity.geometry).value_or(0.0);
    }
    CHECK(geo::isClose(left, 144.0));

    const auto& insert = lastInsert(host.doc);
    CHECK(insert.block->name == "Znak 1");
    CHECK(geo::areClose(insert.position, {40, 0}));
    CHECK(host.doc.findLayer(host.doc.entities().back().layerId)->name == "ZNAK");
    const auto& parts = insert.block->entities;
    REQUIRE(parts.size() == 4);
    CHECK(geo::areClose(std::get<geo::Polyline>(parts[0].geometry).vertices.back().position, {6, 0}));
    CHECK(geo::areClose(std::get<geo::LineSegment>(parts[1].geometry).end, {0, -1.5})); // half the size, on the side shown
    CHECK(geo::areClose(std::get<geo::LineSegment>(parts[2].geometry).end, {3, -1}));
    CHECK(geo::areClose(std::get<geo::Circle>(parts[3].geometry).center, {6, 0}));

    CHECK_FALSE(tool->isFinished()); // the next one
    host.undoLast();
    CHECK(host.doc.entityCount() == 1);
    CHECK(geo::isClose(*model::curveLength(host.doc.findEntity(fence)->geometry), 150.0));
    CHECK(host.doc.blocks().empty());
}

TEST_CASE("In a closed fence only the gate goes", "[tools][signs][opening]") {
    for (const bool backwards : {false, true}) {
        FakeHost host;
        host.doc.addEntity(polyline({{0, 0}, {100, 0}, {100, 50}, {0, 50}}, true));
        host.toolSettings.insertSource = gate();
        auto tool = makeTool(ToolKind::Opening);
        tool->start(host);
        tool->onPoint(host, {backwards ? 46.0 : 40.0, 0});
        tool->onPoint(host, {backwards ? 40.0 : 46.0, 0});
        tool->onPoint(host, {43, 10});
        REQUIRE(host.doc.entityCount() == 2);
        CHECK(geo::isClose(*model::curveLength(host.doc.entities()[0].geometry), 294.0));
        // It opens upwards whichever post comes first.
        const auto& insert = lastInsert(host.doc);
        const auto tip = std::get<geo::LineSegment>(insert.block->entities[1].geometry).end.rotated(insert.rotation) + insert.position;
        CHECK(geo::areClose(tip, {backwards ? 46.0 : 40.0, 1.5}));
    }
}

TEST_CASE("A gate without a fence cuts nothing", "[tools][signs][opening]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0, 0}, {100, 0}});
    host.toolSettings.insertSource = gate();
    auto tool = makeTool(ToolKind::Opening);
    tool->start(host);
    tool->onPoint(host, {40, 0});
    tool->onPoint(host, {40, 0}); // the same place
    CHECK(host.prompts.back().contains("drugi słupek"));
    tool->onPoint(host, {40, 20}); // not on the fence
    tool->onPoint(host, {50, 10});
    REQUIRE(host.doc.entityCount() == 2);
    CHECK(geo::isClose(*model::curveLength(host.doc.entities()[0].geometry), 100.0));
    CHECK(host.prompts[host.prompts.size() - 2].contains("nic nie przerwano"));
    tool->finish(host);
    CHECK(tool->isFinished());
}

TEST_CASE("A shelter has a square in every corner", "[tools][signs][corners]") {
    FakeHost host;
    host.toolSettings.insertSource = sign(model::SignKind::AreaCorners, {
        part(polyline({{0, 0}, {20, 0}, {20, 10}, {0, 10}}, true)), part(polyline({{0, 0}, {1, 0}, {1, 1}, {0, 1}}, true)),
        part(polyline({{19, 0}, {20, 0}, {20, 1}, {19, 1}}, true)), // for the picture
    });
    auto tool = makeTool(ToolKind::DrawSign);
    tool->start(host);
    // Clockwise, the shape of an L with a point in the middle of a side.
    for (const auto& p : std::to_array<geo::Vec2>({{0, 0}, {0, 20}, {20, 20}, {20, 10}, {10, 10}, {10, 0}, {5, 0}})) {
        tool->onPoint(host, p);
    }
    tool->finish(host);
    REQUIRE(host.doc.entityCount() == 7); // the outline and six corners
    std::vector<geo::Vec2> middles;
    for (const auto& entity : host.doc.entities()) {
        const auto box = entity.boundingBox();
        if (box.max.x - box.min.x < 1.0) {
            CHECK(geo::areClose(box.max - box.min, {0.5, 0.5}, 1e-6));
            middles.push_back((box.min + box.max) / 2.0);
        }
    }
    REQUIRE(middles.size() == 6);
    for (const auto& expected : std::to_array<geo::Vec2>(
             {{0.25, 0.25}, {0.25, 19.75}, {19.75, 19.75}, {19.75, 10.25}, {9.75, 10.25}, {9.75, 0.25}}
         )) {
        CHECK(std::ranges::any_of(middles, [&](const auto& m) { return geo::areClose(m, expected, 1e-6); }));
    }
}
