#include "fake_host.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/tools/EntityProperties.hpp>
#include <pongocad/tools/ToolInput.hpp>

#include <algorithm>
#include <string>
#include <variant>
#include <vector>

using namespace pongocad::test;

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
    CHECK(tool->onKeyword(host, "F"));
    CHECK(tool->isFinished());
    CHECK(geo::isClose(geometryOf<model::SheetView>(host.doc.entities().back()).width, 277.0));

    host.doc.setCurrentSpace(model::SpaceId::model());
    CHECK(started(ToolKind::SheetView, host)->isFinished());
    CHECK(host.doc.entityCount() == 2);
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

TEST_CASE("RZUTNIA adds several viewports at once", "[tools][layout]") {
    FakeHost host;
    openSheet(host);
    const auto views = [&] {
        std::vector<model::SheetView> out;
        for (const auto& entity : host.doc.entities()) {
            if (const auto* view = std::get_if<model::SheetView>(&entity.geometry)) {
                out.push_back(*view);
            }
        }
        return out;
    };
    const auto type = [&](auto& tool, const char* text) { return applyTypedInput(*tool, host, text, {}); };
    SECTION("three, the large one on the right") {
        const auto tool = started(ToolKind::SheetView, host);
        REQUIRE(type(tool, "T"));
        CHECK_FALSE(tool->acquiresPoints());
        CHECK_FALSE(type(tool, "Z"));
        REQUIRE(type(tool, "P"));
        tool->onPoint(host, {0.0, 0.0});
        tool->onPoint(host, {205.0, 105.0});
        CHECK(tool->isFinished());
        const auto made = views();
        REQUIRE(made.size() == 3);
        CHECK(geo::areClose(made[0].center, {155.0, 52.5}));
        CHECK(geo::isClose(made[0].height, 105.0));
        CHECK(geo::areClose(made[1].center, {50.0, 80.0}));
        CHECK(geo::areClose(made[2].center, {50.0, 25.0}));
        host.undoLast();
        CHECK(views().empty());
    }
    SECTION("two, Enter for side by side") {
        const auto tool = started(ToolKind::TwoSheetViews, host);
        tool->finish(host);
        CHECK_FALSE(tool->isFinished());
        REQUIRE(type(tool, "C"));
        REQUIRE(views().size() == 2);
        CHECK(geo::isClose(views()[0].center.y, views()[1].center.y));
        CHECK(geo::isClose(views()[0].width, 136.0));
    }
    SECTION("four do not ask how") {
        const auto tool = started(ToolKind::FourSheetViews, host);
        REQUIRE(type(tool, "C"));
        CHECK(views().size() == 4);
    }
}
