#include "fake_host.hpp"

#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/tools/EntityProperties.hpp>

#include <algorithm>
#include <string>
#include <variant>
#include <vector>

using namespace opencad2d::test;

namespace {

/// A model 4000 x 3000, seen from an empty A4 sheet.
void openSheet(FakeHost& host) {
    host.doc.addEntity(geo::LineSegment{{0.0, 0.0}, {4000.0, 3000.0}});
    host.doc.setLayouts({host.doc.makeLayout()});
    host.doc.setCurrentSpace(host.doc.layouts().front().id);
}

} // namespace

TEST_CASE("RZUTNIA makes a view of the model from two corners", "[tools][layout]") {
    FakeHost host;
    openSheet(host);
    const auto tool = started(ToolKind::SheetView, host);
    CHECK(tool->acquiresPoints());
    tool->onPoint(host, {20.0, 20.0});
    tool->onPoint(host, {20.0, 90.0}); // no width
    CHECK_FALSE(tool->isFinished());
    CHECK(host.doc.entityCount() == 1);
    tool->onPoint(host, {120.0, 95.0});
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 2);
    const auto& made = host.doc.entities().back();
    CHECK(made.space == host.doc.currentSpace());
    const auto& view = geometryOf<model::SheetView>(made);
    CHECK(geo::isClose(view.width, 100.0));
    CHECK(model::scaleText(view.scale) == "1:50"); // the next standard one after 1:40
    CHECK(geo::areClose(view.viewCenter, {2000.0, 1500.0}));
}

TEST_CASE("RZUTNIA fills the sheet on request and needs a layout", "[tools][layout]") {
    FakeHost host;
    openSheet(host);
    const auto tool = started(ToolKind::SheetView, host);
    CHECK(tool->onKeyword(host, "C"));
    CHECK(tool->isFinished());
    CHECK(geo::isClose(geometryOf<model::SheetView>(host.doc.entities().back()).width, 277.0));

    host.doc.setCurrentSpace(model::SpaceId::model());
    CHECK(started(ToolKind::SheetView, host)->isFinished());
    CHECK(host.doc.entityCount() == 2);
}

TEST_CASE("BLOK leaves sheet views out", "[tools][layout][block]") {
    FakeHost host;
    openSheet(host);
    host.selected = {host.doc.addEntity(model::SheetView{})};
    CHECK(started(ToolKind::MakeBlock, host)->isFinished());
    CHECK(host.doc.blocks().empty());
}

TEST_CASE("The scale of a sheet view is edited as a ratio", "[tools][layout][properties]") {
    FakeHost host;
    openSheet(host);
    const auto id = host.doc.addEntity(model::SheetView{{100.0, 80.0}, 60.0, 40.0, {0.0, 0.0}, 0.02});
    const std::vector ids{id};
    const auto sheet = describeSelection(host.doc, ids);
    const auto row = std::ranges::find(sheet.rows, "view_scale", &PropertyRow::key);
    REQUIRE(row != sheet.rows.end());
    REQUIRE(row->value.has_value());
    CHECK(std::get<std::string>(*row->value) == "1:50");

    CHECK(makePropertyChange(host.doc, ids, "view_scale", std::string{"abc"}) == nullptr);
    CHECK(makePropertyChange(host.doc, ids, "view_scale", std::string{"1:50"}) == nullptr); // the same
    host.execute(makePropertyChange(host.doc, ids, "view_scale", std::string{"1:25"}));
    CHECK(geo::isClose(geometryOf<model::SheetView>(*host.doc.findEntity(id)).scale, 0.04));
    host.execute(makePropertyChange(host.doc, ids, "width", 90.0));
    CHECK(geo::isClose(geometryOf<model::SheetView>(*host.doc.findEntity(id)).width, 90.0));
    CHECK(makePropertyChange(host.doc, ids, "width", 0.0) == nullptr);
}
