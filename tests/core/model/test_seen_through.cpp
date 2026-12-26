// Snapping to the model and measuring it from a sheet, through its views.

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/commands/Paste.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Associations.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/EditGeometry.hpp>
#include <pongocad/core/model/SeenThrough.hpp>
#include <pongocad/core/snap/SnapEngine.hpp>
#include <pongocad/core/snap/Tracking.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <vector>

namespace geo = pongocad::core::geometry;
namespace snap = pongocad::core::snap;
using namespace pongocad::core::model;
using namespace pongocad::core::commands;
using Catch::Approx;

namespace {

/// A line 1000 long and a circle, seen at 1:20. On the sheet the line goes
/// from (75, 90) to (125, 90) and the circle, 5 in radius, is at (100, 105).
struct Sheet {
    Document doc;
    UndoStack undo;
    EntityId line;
    EntityId circle;
    EntityId view;
    LayerId walls;

    Sheet() {
        walls = doc.addLayer("Sciany", {});
        line = doc.addEntity(geo::LineSegment{{0, 0}, {1000, 0}}, walls);
        circle = doc.addEntity(geo::Circle{{500, 300}, 100});
        const auto layout = doc.makeLayout();
        doc.setLayouts({layout});
        doc.setCurrentSpace(layout.id);
        view = doc.addEntity(SheetView{{100, 100}, 100, 100, {500, 200}, 0.05});
    }
    EntityId add(EntityGeometry geometry) {
        auto command = std::make_unique<AddEntityCommand>(std::move(geometry));
        const auto& ref = *command;
        undo.executeAndPush(std::move(command), doc);
        return ref.createdEntityId();
    }
    void change(const std::vector<std::pair<EntityId, EntityGeometry>>& changes) {
        std::vector<Entity> before;
        std::vector<Entity> after;
        for (const auto& [id, geometry] : changes) {
            before.push_back(*doc.findEntity(id));
            after.push_back(before.back());
            after.back().geometry = geometry;
        }
        undo.executeAndPush(std::make_unique<ModifyEntitiesCommand>(before, after), doc);
    }
    /// Along the line, `linePoint` being below it.
    EntityId dimension() {
        geo::Dimension d;
        d.first = {75, 90};
        d.second = {125, 90};
        d.linePoint = {100, 80};
        d.viewFactor = viewFactorOf(doc, d, doc.currentSpace());
        return add(d);
    }
    [[nodiscard]] const geo::Dimension& at(EntityId id) const { return std::get<geo::Dimension>(doc.findEntity(id)->geometry); }
    [[nodiscard]] SheetView shown() const { return std::get<SheetView>(doc.findEntity(view)->geometry); }
    [[nodiscard]] snap::SnapResult snapAt(const geo::Vec2& p) const { return snap::SnapEngine{}.findBestSnap(doc, p, 1.0); }
};

} // namespace

TEST_CASE("The cursor on a sheet snaps to the model behind a view", "[core][snap][layout]") {
    Sheet s;
    auto hit = s.snapAt({75.4, 90.3});
    CHECK(hit.type == snap::SnapType::Endpoint);
    CHECK(geo::areClose(hit.point, {75, 90}));
    CHECK(geo::areClose(s.snapAt({100.3, 90.2}).point, {100, 90}));
    hit = s.snapAt({105.2, 105.1}); // on the circle
    CHECK(hit.type == snap::SnapType::Center);
    CHECK(geo::areClose(hit.point, {100, 105}));

    // With an object of the sheet across it.
    s.add(geo::LineSegment{{90, 80}, {90, 99}});
    hit = s.snapAt({90.3, 90.2});
    CHECK(hit.type == snap::SnapType::Intersection);
    CHECK(geo::areClose(hit.point, {90, 90}));

    CHECK(snap::extensionDirectionsAt(s.doc, {125, 90}, 0.1).size() == 1);

    s.doc.setCurrentSpace(SpaceId::model());
    CHECK_FALSE(s.snapAt({75.4, 90.3}).isValid());
}

TEST_CASE("Snapping through a view skips what it does not show", "[core][snap][layout]") {
    Sheet s;
    auto view = s.shown();
    SECTION("layers frozen in it") {
        view.frozenLayers = {s.walls};
        s.change({{s.view, view}});
        CHECK_FALSE(s.snapAt({75.4, 90.3}).isValid());
    }
    SECTION("hidden layers") {
        auto layer = *s.doc.findLayer(s.walls);
        layer.visible = false;
        s.doc.updateLayer(layer);
        CHECK_FALSE(s.snapAt({75.4, 90.3}).isValid());
    }
    SECTION("what is beyond its frame") {
        view.width = 49.6; // from 75.2
        s.change({{s.view, view}});
        const auto hit = s.snapAt({75.4, 90.1});
        CHECK((!hit.isValid() || hit.point.x > 75.1));
    }
    SECTION("but the frame may be on a hidden layer") {
        const auto frames = s.doc.addLayer("Ramki", {});
        auto entity = *s.doc.findEntity(s.view);
        entity.layerId = frames;
        s.undo.executeAndPush(
            std::make_unique<ModifyEntitiesCommand>(std::vector{*s.doc.findEntity(s.view)}, std::vector{entity}), s.doc
        );
        auto layer = *s.doc.findLayer(frames);
        layer.visible = false;
        s.doc.updateLayer(layer);
        CHECK(s.snapAt({75.4, 90.3}).isValid());
    }
}

TEST_CASE("A dimension on a sheet tells the length in the model", "[core][dimension][layout]") {
    Sheet s;
    CHECK(s.at(s.dimension()).measuredText() == "1000");

    geo::Dimension radius;
    radius.kind = geo::DimensionKind::Radius;
    radius.first = {100, 105};
    radius.second = {105, 105};
    CHECK(viewFactorOf(s.doc, radius, s.doc.currentSpace()) == Approx(20.0));

    // Not at an end, though on the line.
    geo::Dimension part;
    part.first = {80, 90};
    part.second = {110, 90};
    CHECK(viewFactorOf(s.doc, part, s.doc.currentSpace()) == Approx(20.0));
    part.first = {80, 95}; // on nothing
    CHECK(viewFactorOf(s.doc, part, s.doc.currentSpace()) == Approx(1.0));

    // An object of the sheet itself is measured on paper.
    s.add(geo::LineSegment{{75, 90}, {125, 90}});
    CHECK(s.at(s.dimension()).measuredText() == "50");
}

TEST_CASE("A dimension on a sheet follows the model", "[core][dimension][layout]") {
    Sheet s;
    const auto id = s.dimension();
    REQUIRE(s.doc.findEntity(id)->links);
    REQUIRE(s.doc.findEntity(id)->links->through);
    CHECK(s.doc.findEntity(id)->links->points[1]->object == s.line);

    s.change({{s.line, geo::LineSegment{{0, 0}, {800, 0}}}});
    CHECK(s.at(id).measuredText() == "800");
    CHECK(geo::areClose(s.at(id).second, {115, 90}));
    CHECK(geo::areClose(s.at(id).lineEnds()[0], {75, 80}));
    s.undo.undo(s.doc);
    CHECK(s.at(id).measuredText() == "1000");

    // Something else in the model does not matter.
    s.change({{s.circle, geo::Circle{{500, 300}, 50}}});
    CHECK(geo::areClose(s.at(id).second, {125, 90}));

    s.undo.executeAndPush(std::make_unique<RemoveEntitiesCommand>(std::vector{s.line}), s.doc);
    CHECK_FALSE(s.doc.findEntity(id)->links);
    CHECK(s.at(id).measuredText() == "1000");
}

TEST_CASE("A dimension on a sheet follows its view", "[core][dimension][layout]") {
    Sheet s;
    const auto id = s.dimension();
    auto view = s.shown();

    SECTION("moved") {
        view.center += {10, 5};
        s.change({{s.view, view}});
        CHECK(geo::areClose(s.at(id).first, {85, 95}));
        CHECK(geo::areClose(s.at(id).lineEnds()[0], {85, 85}));
        CHECK(s.at(id).measuredText() == "1000");
    }
    SECTION("at another scale the line stays as far on paper") {
        view.scale = 0.025;
        s.change({{s.view, view}});
        CHECK(geo::areClose(s.at(id).first, {87.5, 95}));
        CHECK(geo::areClose(s.at(id).lineEnds()[0], {87.5, 85}));
        CHECK(s.at(id).measuredText() == "1000");
        // And goes on following the model.
        s.change({{s.line, geo::LineSegment{{0, 0}, {400, 0}}}});
        CHECK(s.at(id).measuredText() == "400");
        CHECK(geo::areClose(s.at(id).second, {97.5, 95}));
    }
    SECTION("moved together with the dimension") {
        view.center += {10, 5};
        s.change({{s.view, view}, {id, translateGeometry(s.at(id), {10, 5})}});
        CHECK(geo::areClose(s.at(id).first, {85, 95}));
        CHECK(s.doc.findEntity(id)->links);
        view.center += {-10, -5};
        s.change({{s.view, view}});
        CHECK(geo::areClose(s.at(id).first, {75, 90}));
    }
    SECTION("a corner of the frame moves nothing") {
        s.change({{s.view, view.withGripMoved(3, {170, 170})}});
        CHECK(geo::areClose(s.at(id).first, {75, 90}));
        CHECK(s.doc.findEntity(id)->links);
    }
    SECTION("but lets go when it is taken elsewhere or the view is gone") {
        s.change({{id, translateGeometry(s.at(id), {3, 3})}});
        CHECK_FALSE(s.doc.findEntity(id)->links);
        CHECK(s.at(id).measuredText() == "1000");
        s.undo.undo(s.doc);
        REQUIRE(s.doc.findEntity(id)->links);
        s.undo.executeAndPush(std::make_unique<RemoveEntitiesCommand>(std::vector{s.view}), s.doc);
        CHECK_FALSE(s.doc.findEntity(id)->links);
        s.undo.undo(s.doc);
        CHECK(s.doc.findEntity(id)->links);
    }
    SECTION("already while the view is dragged") {
        const std::vector moving{s.view};
        const auto shown = followersOf(s.doc, moving, [](const Entity& e) { return translateGeometry(e.geometry, {10, 5}); });
        REQUIRE(shown.size() == 1);
        CHECK(geo::areClose(std::get<geo::Dimension>(shown[0].geometry).first, {85, 95}));
    }
}

TEST_CASE("Radii and angles on a sheet follow the model", "[core][dimension][layout]") {
    Sheet s;
    geo::Dimension d;
    d.kind = geo::DimensionKind::Diameter;
    d.first = {95, 105};
    d.second = {105, 105};
    d.linePoint = {110, 105};
    d.viewFactor = 20.0;
    const auto diameter = s.add(d);
    s.doc.setCurrentSpace(SpaceId::model());
    const auto up = s.doc.addEntity(geo::LineSegment{{0, 0}, {0, 200}});
    s.doc.setCurrentSpace(s.doc.layouts().front().id);
    d.kind = geo::DimensionKind::Angular;
    d.vertex = {75, 90};
    d.first = {125, 90};
    d.second = {75, 100};
    d.linePoint = {80, 95};
    d.viewFactor = 1.0;
    const auto angle = s.add(d);
    REQUIRE(s.doc.findEntity(angle)->links);

    s.change({{s.circle, geo::Circle{{500, 300}, 160}}, {up, geo::LineSegment{{0, 0}, {200, 200}}}});
    CHECK(s.at(diameter).measuredText() == "Ø320");
    CHECK(geo::areClose(s.at(diameter).linePoint, {113, 105}));
    CHECK(s.at(angle).measuredText() == "45°");

    auto view = s.shown();
    view.scale = 0.1;
    s.change({{s.view, view}});
    CHECK(s.at(diameter).measuredText() == "Ø320");
    CHECK(geo::areClose(s.at(diameter).first.distanceTo(s.at(diameter).second) * geo::Vec2{1, 0}, {32, 0}));
    CHECK(s.at(angle).measuredText() == "45°");
}

TEST_CASE("Copies of a dimension follow the copy of the view", "[core][dimension][layout]") {
    Sheet s;
    const auto id = s.dimension();
    std::vector<AddEntitiesCommand::NewEntitySpec> specs;
    for (const auto from : {s.view, id}) {
        const auto& e = *s.doc.findEntity(from);
        AddEntitiesCommand::NewEntitySpec spec;
        spec.geometry = translateGeometry(e.geometry, {0, 110});
        spec.layerId = e.layerId;
        spec.links = e.links;
        specs.push_back(spec);
    }
    s.undo.executeAndPush(std::make_unique<AddEntitiesCommand>(specs), s.doc);
    const auto& copy = s.doc.entities().back();
    REQUIRE(copy.links);
    REQUIRE(copy.links->through);
    CHECK(copy.links->through->view != s.view);
    s.change({{s.line, geo::LineSegment{{0, 0}, {800, 0}}}});
    CHECK(s.at(id).measuredText() == "800");
    CHECK(s.at(s.doc.entities().back().id).measuredText() == "800");
}

TEST_CASE("Blocks are seen through a view with their layers", "[core][snap][layout]") {
    Sheet s;
    Entity part;
    part.layerId = s.walls;
    part.geometry = geo::LineSegment{{0, 0}, {100, 0}};
    s.doc.setCurrentSpace(SpaceId::model());
    Insert insert;
    insert.block = makeBlock("Belka", {}, {part});
    insert.position = {200, 500};
    s.doc.addEntity(insert);
    s.doc.setCurrentSpace(s.doc.layouts().front().id);
    // (300, 500) is at (90, 115).
    CHECK(geo::areClose(s.snapAt({90.2, 115.1}).point, {90, 115}));
    auto view = s.shown();
    view.frozenLayers = {s.walls};
    s.change({{s.view, view}});
    CHECK_FALSE(s.snapAt({90.2, 115.1}).isValid());
}
