// Centre marks, gaps in dimensions and viewports that follow objects.

#include "../../tools/fake_host.hpp"

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Associations.hpp>

#include <algorithm>
#include <array>
#include <cmath>

using namespace microcad::test;
namespace cmd = microcad::core::commands;

namespace {

void put(FakeHost& host, model::EntityId id, model::EntityGeometry geometry) {
    auto after = *host.doc.findEntity(id);
    after.geometry = std::move(geometry);
    host.execute(std::make_unique<cmd::ModifyEntitiesCommand>(std::vector{*host.doc.findEntity(id)}, std::vector{after}));
}

void move(FakeHost& host, const std::vector<model::EntityId>& ids, const geo::Vec2& by) {
    std::vector<model::Entity> before;
    for (const auto id : ids) {
        before.push_back(*host.doc.findEntity(id));
    }
    auto after = before;
    for (auto& entity : after) {
        entity.geometry = model::translateGeometry(entity.geometry, by);
    }
    host.execute(std::make_unique<cmd::ModifyEntitiesCommand>(before, after));
}

/// A circle at (100, 100) with a radius of 30 and its mark.
struct Marked {
    FakeHost host;
    model::EntityId circle{host.doc.addEntity(geo::Circle{{100, 100}, 30})};
    std::vector<model::EntityId> lines;

    Marked() {
        auto tool = makeTool(ToolKind::CenterMark);
        tool->start(host);
        tool->onPoint(host, {130, 100});
        for (const auto& entity : host.doc.entities()) {
            if (entity.id != circle) {
                REQUIRE(entity.links);
                lines.push_back(entity.id);
            }
        }
        REQUIRE(lines.size() == 6);
    }
    [[nodiscard]] geo::BoundingBox box() const { return boxOf(host.doc, lines); }
    [[nodiscard]] static geo::BoundingBox boxOf(const model::Document& doc, const std::vector<model::EntityId>& ids) {
        geo::BoundingBox box;
        for (const auto id : ids) {
            box.expandToInclude(doc.findEntity(id)->boundingBox());
        }
        return box;
    }
};

const geo::Dimension& dimension(const FakeHost& host, model::EntityId id) {
    return std::get<geo::Dimension>(host.doc.findEntity(id)->geometry);
}

/// A dimension 100 long at y = 20, crossed at x = 30 and broken there.
struct Broken {
    FakeHost host;
    model::EntityId id{};
    model::EntityId wall{host.doc.addEntity(geo::LineSegment{{30, 10}, {30, 30}})};

    Broken() {
        geo::Dimension d;
        d.first = {0, 0};
        d.second = {100, 0};
        d.linePoint = {50, 20};
        id = host.doc.addEntity(d);
        host.selected = {id};
        auto tool = makeTool(ToolKind::DimBreak);
        tool->start(host);
        tool->finish(host);
        REQUIRE(gap() == 30.0);
    }
    /// Where the only gap is; -1: there is none.
    [[nodiscard]] double gap() const {
        const auto& breaks = dimension(host, id).breaks;
        return breaks.size() == 1 ? std::round(breaks[0].midpoint().x * 1e6) / 1e6 : -1.0;
    }
};

/// A viewport with the shape of a triangle on a sheet.
struct Framed {
    FakeHost host;
    model::EntityId view{};
    model::EntityId shape{};

    Framed() {
        const auto layout = host.doc.makeLayout();
        host.doc.setLayouts({layout});
        host.doc.setCurrentSpace(layout.id);
        view = host.doc.addEntity(model::SheetView{{100, 100}, 100, 80, {500, 200}, 0.5});
        shape = host.doc.addEntity(triangle({200, 60}));
        host.selected = {view};
        auto tool = makeTool(ToolKind::ClipView);
        tool->start(host);
        REQUIRE(tool->onKeyword(host, "O"));
        tool->onPoint(host, {150, 60});
        REQUIRE(now().clip.size() == 3);
        REQUIRE(host.doc.findEntity(view)->links);
    }
    static geo::Polyline triangle(const geo::Vec2& corner) {
        geo::Polyline line;
        line.closed = true;
        line.vertices = {{{100, 60}, 0.0}, {corner, 0.0}, {{200, 140}, 0.0}};
        return line;
    }
    [[nodiscard]] const model::SheetView& now() const { return std::get<model::SheetView>(host.doc.findEntity(view)->geometry); }
};

} // namespace

TEST_CASE("A centre mark follows its circle", "[model][links][centre]") {
    Marked m;
    const auto before = m.box();
    put(m.host, m.circle, geo::Circle{{200, 150}, 30});
    CHECK(geo::areClose(m.box().min, before.min + geo::Vec2{100, 50}, 1e-9));
    m.host.undoLast();
    CHECK(geo::areClose(m.box().min, before.min, 1e-9));
    CHECK(geo::areClose(m.box().max, before.max, 1e-9));

    put(m.host, m.circle, geo::Circle{{100, 100}, 50});
    CHECK(geo::areClose(m.box().max, before.max + geo::Vec2{20, 20}, 1e-9));
    put(m.host, m.circle, geo::Circle{{100, 100}, 1}); // smaller than the cross
    for (const auto id : m.lines) {
        const auto line = std::get<geo::LineSegment>(m.host.doc.findEntity(id)->geometry);
        CHECK(line.length() > 0.1);
        CHECK(std::ranges::all_of(m.host.doc.entities(), [](const auto& e) { return std::holds_alternative<geo::Circle>(e.geometry) || e.links; }));
    }
}

TEST_CASE("A line of a centre mark moved along itself stays, moved off is let go", "[model][links][centre]") {
    Marked m;
    const auto across = *std::ranges::find_if(m.lines, [&](auto id) {
        const auto box = m.host.doc.findEntity(id)->boundingBox();
        return box.max.x > 130 && box.height() < 1e-9;
    });
    move(m.host, {across}, {3, 0});
    CHECK(m.host.doc.findEntity(across)->links);
    move(m.host, {across}, {0, 3});
    CHECK_FALSE(m.host.doc.findEntity(across)->links);

    auto all = m.lines;
    all.push_back(m.circle);
    std::erase(all, across);
    const auto left = m.box().min;
    move(m.host, all, {-10, 0});
    CHECK(geo::areClose(m.box().min, left + geo::Vec2{-10, 0}, 1e-9)); // once, not twice
    move(m.host, {m.circle}, {-10, 0});
    CHECK(geo::areClose(m.box().min, left + geo::Vec2{-20, 0}, 1e-9));
}

TEST_CASE("Copies of a centre mark follow the copy of the circle", "[model][links][centre]") {
    Marked m;
    std::vector<cmd::AddEntitiesCommand::NewEntitySpec> specs;
    for (const auto& entity : m.host.doc.entities()) {
        auto& spec = specs.emplace_back();
        spec.geometry = model::scaleGeometry(entity.geometry, {0, 0}, 2.0);
        spec.links = entity.links;
    }
    m.host.execute(std::make_unique<cmd::AddEntitiesCommand>(std::move(specs)));
    const auto copy = std::ranges::find_if(m.host.doc.entities(), [&](const auto& e) {
        return e.id != m.circle && std::holds_alternative<geo::Circle>(e.geometry);
    })->id;
    const auto following = std::ranges::count_if(m.host.doc.entities(), [&](const auto& e) { return e.links && e.links->centred->round == copy; });
    CHECK(following == 6);
}

TEST_CASE("A dimension on a centre line comes along in the same step", "[model][links][centre]") {
    Marked m;
    const auto right = m.box().max.x;
    geo::Dimension d;
    d.first = {right, 100};
    d.second = {right + 50, 100};
    d.linePoint = {right, 160};
    m.host.execute(std::make_unique<cmd::AddEntityCommand>(d));
    const auto id = m.host.doc.entities().back().id;
    REQUIRE(m.host.doc.findEntity(id)->links);
    move(m.host, {m.circle}, {0, -20});
    CHECK(geo::areClose(dimension(m.host, id).first, {right, 80}, 1e-9));
    m.host.undoLast();
    CHECK(geo::areClose(dimension(m.host, id).first, {right, 100}, 1e-9));
}

TEST_CASE("Gaps of a dimension follow the objects that cross it", "[model][links][breaks]") {
    Broken b;
    move(b.host, {b.wall}, {15, 0});
    CHECK(b.gap() == 45.0);
    move(b.host, {b.wall}, {500, 0});
    CHECK(b.gap() == -1.0);
    move(b.host, {b.wall}, {-490, 0});
    CHECK(b.gap() == 55.0); // it is back
    move(b.host, {b.id}, {5, 0});
    CHECK(b.gap() == 55.0); // the wall has not moved
    b.host.undoLast();

    b.host.execute(std::make_unique<cmd::ReplaceEntitiesCommand>(
        std::vector{b.wall}, std::vector<cmd::AddEntitiesCommand::NewEntitySpec>{
            {.geometry = geo::LineSegment{{55, 10}, {55, 25}}}, {.geometry = geo::LineSegment{{55, 25}, {55, 30}}}}
    ));
    CHECK(b.gap() == 55.0);
    const auto piece = std::ranges::find_if(b.host.doc.entities(), [](const auto& e) { return geo::isClose(e.boundingBox().min.y, 10); })->id;
    move(b.host, {piece}, {5, 0});
    CHECK(b.gap() == 60.0);
    b.host.execute(std::make_unique<cmd::ReplaceEntitiesCommand>(std::vector{piece}, std::vector<cmd::AddEntitiesCommand::NewEntitySpec>{}));
    CHECK(b.gap() == -1.0);
}

TEST_CASE("Removed breaks do not come back", "[model][links][breaks]") {
    Broken b;
    b.host.selected = {b.id};
    auto tool = makeTool(ToolKind::DimBreak);
    tool->start(b.host);
    REQUIRE(tool->onKeyword(b.host, "R"));
    move(b.host, {b.wall}, {15, 0});
    CHECK(dimension(b.host, b.id).breaks.empty());
}

TEST_CASE("A viewport follows the object that gives it its shape", "[model][links][viewport]") {
    Framed f;
    const auto before = f.now();
    move(f.host, {f.shape}, {30, 10});
    CHECK(geo::areClose(f.now().center, before.center + geo::Vec2{30, 10}));
    CHECK(geo::areClose(f.now().viewCenter, before.viewCenter)); // the view went along
    f.host.undoLast();
    CHECK(geo::areClose(f.now().center, before.center));

    const auto seen = before.toModel({180, 80});
    put(f.host, f.shape, Framed::triangle({260, 60}));
    CHECK(geo::isClose(f.now().width, 160));
    CHECK(geo::areClose(f.now().toModel({180, 80}), seen, 1e-9)); // the model stays

    move(f.host, {f.shape, f.view}, {5, 5});
    CHECK(f.host.doc.findEntity(f.view)->links);
    move(f.host, {f.view}, {5, 5});
    CHECK_FALSE(f.host.doc.findEntity(f.view)->links);
}

TEST_CASE("A viewport keeps its shape when the object is deleted", "[model][links][viewport]") {
    Framed f;
    f.host.execute(std::make_unique<cmd::ReplaceEntitiesCommand>(std::vector{f.shape}, std::vector<cmd::AddEntitiesCommand::NewEntitySpec>{}));
    CHECK(f.now().clip.size() == 3);
    CHECK_FALSE(f.host.doc.findEntity(f.view)->links);
}

TEST_CASE("A round viewport turns with its circle and so does a copy", "[model][links][viewport]") {
    Framed f;
    put(f.host, f.shape, geo::Circle{{150, 100}, 40});
    CHECK(geo::isClose(f.now().width, 80, 0.2));
    std::vector<model::Entity> before{*f.host.doc.findEntity(f.shape), *f.host.doc.findEntity(f.view)};
    auto after = before;
    std::vector<cmd::AddEntitiesCommand::NewEntitySpec> specs;
    for (auto& entity : after) {
        entity.geometry = model::rotateGeometry(entity.geometry, {0, 0}, geo::Angle::fromDegrees(33));
        auto& spec = specs.emplace_back();
        spec.geometry = model::translateGeometry(entity.geometry, {300, 0});
        spec.links = entity.links;
    }
    f.host.execute(std::make_unique<cmd::ModifyEntitiesCommand>(before, after));
    REQUIRE(f.host.doc.findEntity(f.view)->links);

    f.host.execute(std::make_unique<cmd::AddEntitiesCommand>(std::move(specs)));
    const auto& copy = f.host.doc.entities().back();
    REQUIRE(copy.links);
    CHECK(copy.links->frame != f.shape);
}
