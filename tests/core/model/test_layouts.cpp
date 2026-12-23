#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Document.hpp>

#include <catch2/catch_test_macros.hpp>

#include <variant>
#include <vector>

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
namespace commands = microcad::core::commands;

namespace {

/// A model 1000 x 500 and one layout with a view of it.
struct Drawing {
    model::Document doc;
    commands::UndoStack undo;
    model::SpaceId sheet;

    Drawing() {
        doc.addEntity(geo::LineSegment{{0.0, 0.0}, {1000.0, 500.0}});
        const auto layout = doc.makeLayout();
        sheet = layout.id;
        undo.executeAndPush(commands::addLayout(doc, layout), doc);
    }
    [[nodiscard]] const model::SheetView& view() const {
        return std::get<model::SheetView>(doc.entities().back().geometry);
    }
};

} // namespace

TEST_CASE("A new layout shows the whole model at a standard scale", "[core][layout]") {
    Drawing d;
    REQUIRE(d.doc.layouts().size() == 1);
    CHECK(d.doc.layouts().front().name == "Układ1");
    CHECK(d.doc.makeLayout().name == "Układ2");
    CHECK(d.doc.currentSpace().isModel());
    REQUIRE(d.doc.entityCount() == 2);
    CHECK(d.doc.entities().back().space == d.sheet);
    CHECK(model::scaleText(d.view().scale) == "1:5");
    CHECK(geo::areClose(d.view().viewCenter, {500.0, 250.0}));
    CHECK(d.view().modelBox().contains({1000.0, 500.0}));

    d.undo.undo(d.doc);
    CHECK(d.doc.layouts().empty());
    CHECK(d.doc.entityCount() == 1);
    d.undo.redo(d.doc);
    CHECK(d.doc.entities().back().space == d.sheet);
}

TEST_CASE("Objects belong to the space they were drawn in", "[core][layout]") {
    Drawing d;
    d.doc.setCurrentSpace(d.sheet);
    const auto text = d.doc.addEntity(geo::Point{{20.0, 20.0}});
    CHECK(d.doc.findEntity(text)->space == d.sheet);

    const geo::BoundingBox around{{15.0, 5.0}, {25.0, 25.0}};
    REQUIRE(d.doc.queryEntities(around).size() >= 1);
    for (const auto* entity : d.doc.queryEntities(around)) {
        CHECK(entity->space == d.sheet);
    }
    CHECK(d.doc.queryEntities(around, model::SpaceId::model()).size() == 1); // the line passes there
    CHECK(geo::isClose(d.doc.computeExtents(model::SpaceId::model()).width(), 1000.0));
    CHECK(d.doc.computeExtents().width() < 297.0);

    // The place looked at is not part of the drawing.
    const auto revision = d.doc.revision();
    d.doc.setCurrentSpace(model::SpaceId::model());
    CHECK(d.doc.revision() == revision);
}

TEST_CASE("Removing a layout takes its objects along", "[core][layout]") {
    Drawing d;
    d.doc.setCurrentSpace(d.sheet);
    d.doc.addEntity(geo::Point{{20.0, 20.0}});
    d.undo.executeAndPush(commands::removeLayout(d.doc, d.sheet), d.doc);
    CHECK(d.doc.layouts().empty());
    CHECK(d.doc.entityCount() == 1);
    CHECK(d.doc.currentSpace().isModel());
    d.undo.undo(d.doc);
    CHECK(d.doc.layouts().size() == 1);
    CHECK(d.doc.entityCount() == 3);
    CHECK(d.doc.entities().back().space == d.sheet);
}

TEST_CASE("Sheet views move and resize without changing the model shown", "[core][layout]") {
    const model::SheetView view{{100.0, 80.0}, 60.0, 40.0, {5000.0, 2000.0}, 0.02};
    CHECK(geo::areClose(view.toSheet(view.toModel({110.0, 90.0})), {110.0, 90.0}));
    CHECK(geo::isClose(view.modelBox().width(), 3000.0));

    const auto moved = std::get<model::SheetView>(model::translateGeometry(view, {10.0, 0.0}));
    CHECK(geo::areClose(moved.center, {110.0, 80.0}));
    CHECK(geo::areClose(moved.viewCenter, view.viewCenter));

    const auto wider = view.withGripMoved(3, {150.0, 120.0});
    CHECK(geo::isClose(wider.width, 80.0));
    CHECK(geo::isClose(wider.scale, view.scale));
    CHECK(geo::areClose(wider.toModel({100.0, 80.0}), view.toModel({100.0, 80.0}))); // the model stays put

    CHECK(geo::isClose(view.distanceToPoint({100.0, 80.0}), 20.0)); // picked by the frame
}

TEST_CASE("Scales are written and read as ratios", "[core][layout]") {
    CHECK(model::scaleText(0.02) == "1:50");
    CHECK(model::scaleText(2.0) == "2:1");
    CHECK(geo::isClose(*model::parseScale("1:50"), 0.02));
    CHECK(geo::isClose(*model::parseScale(" 2 : 1 "), 2.0));
    CHECK(geo::isClose(*model::parseScale("0,5"), 0.5));
    for (const char* wrong : {"", "0", "-1", "1:0", "abc", "1:2:3", "1:"}) {
        INFO(wrong);
        CHECK_FALSE(model::parseScale(wrong).has_value());
    }
}

TEST_CASE("Blocks cannot hold sheet views", "[core][layout][block]") {
    Drawing d;
    CHECK_FALSE(d.doc.canDefineBlock(model::makeBlock("Zły", {}, {d.doc.entities().back()})));
    const auto good = model::makeBlock("Dobry", {}, {d.doc.entities().front()});
    CHECK(d.doc.canDefineBlock(good));
}

TEST_CASE("Layouts change their order in one step", "[core][model][layout]") {
    model::Document doc;
    commands::UndoStack undo;
    for (const char* name : {"A", "B", "C"}) {
        auto layout = doc.makeLayout();
        layout.name = name;
        undo.executeAndPush(commands::addLayout(doc, layout), doc);
    }
    const auto order = [&] {
        std::string out;
        for (const auto& layout : doc.layouts()) {
            out += layout.name;
        }
        return out;
    };
    const auto a = doc.layouts()[0].id;
    doc.setCurrentSpace(a);
    CHECK(commands::moveLayout(doc, a, 0) == nullptr);
    CHECK(commands::moveLayout(doc, model::SpaceId::model(), 1) == nullptr);
    undo.executeAndPush(commands::moveLayout(doc, a, 1), doc);
    CHECK(order() == "BAC");
    CHECK(doc.currentSpace() == a);
    undo.executeAndPush(commands::moveLayout(doc, a, 9), doc);
    CHECK(order() == "BCA");
    undo.executeAndPush(commands::moveLayout(doc, a, 0), doc);
    CHECK(order() == "ABC");
    undo.undo(doc);
    CHECK(order() == "BCA");
}
