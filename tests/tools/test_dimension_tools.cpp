#include "fake_host.hpp"

#include <microcad/core/geometry/Dimension.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/tools/EntityProperties.hpp>
#include <microcad/tools/ToolInput.hpp>

using namespace microcad::test;
using geo::DimensionKind;

namespace {

const geo::Dimension& lastDimension(const FakeHost& host) {
    REQUIRE(host.doc.entityCount() > 0);
    return geometryOf<geo::Dimension>(host.doc.entities().back());
}

} // namespace

TEST_CASE("WYMLINIOWY follows the cursor between horizontal and vertical", "[tools][dimension]") {
    FakeHost host;
    auto tool = started(ToolKind::DimLinear, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {40, 30});
    auto shown = tool->preview(host.doc, {}, {20, 50});
    REQUIRE(shown.shapes.size() == 1);
    CHECK(std::get<geo::Dimension>(shown.shapes[0].geometry).measuredText() == "40");
    tool->onPoint(host, {60, 15});
    CHECK(tool->isFinished());
    CHECK(lastDimension(host).measuredText() == "30");
    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 0);
}

TEST_CASE("WYMLINIOWY takes keywords, a distance, an angle and its own text", "[tools][dimension]") {
    FakeHost host;
    auto tool = started(ToolKind::DimLinear, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {40, 30});
    REQUIRE(applyTypedInput(*tool, host, "PO", {60, 15}));
    REQUIRE(applyTypedInput(*tool, host, "T", {60, 15}));
    CHECK(tool->wantsText());
    tool->onText(host, "2x <>");
    CHECK_FALSE(tool->wantsText());
    REQUIRE(applyTypedInput(*tool, host, "12", {20, 80}));
    CHECK(tool->isFinished());
    CHECK(lastDimension(host).displayedText() == "2x 40");
    CHECK(geo::isClose(lastDimension(host).lineEnds()[0].y, 42.0));

    tool = started(ToolKind::DimLinear, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {40, 40});
    REQUIRE(applyTypedInput(*tool, host, "O", {0, 0}));
    REQUIRE(applyTypedInput(*tool, host, "45", {0, 0}));
    tool->onPoint(host, {-10, 30});
    CHECK(geo::isClose(lastDimension(host).value(), geo::Vec2{40, 40}.length()));
}

TEST_CASE("Linear and aligned dimensions of a picked object", "[tools][dimension]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0, 0}, {30, 40}});
    auto tool = started(ToolKind::DimAligned, host);
    tool->finish(host); // Enter: pick an object
    CHECK_FALSE(tool->isFinished());
    CHECK_FALSE(tool->acquiresPoints());
    tool->onPoint(host, {500, 500}); // nothing there
    tool->onPoint(host, {15, 20});
    tool->onPoint(host, {0, 30});
    CHECK(lastDimension(host).kind == DimensionKind::Aligned);
    CHECK(lastDimension(host).measuredText() == "50");
}

TEST_CASE("Radius and diameter need a round object", "[tools][dimension]") {
    FakeHost host;
    host.doc.addEntity(geo::Circle{{0, 0}, 10.0});
    host.doc.addEntity(geo::LineSegment{{100, 0}, {150, 0}});
    auto tool = started(ToolKind::DimRadius, host);
    tool->onPoint(host, {120, 0});
    CHECK(tool->preview(host.doc, {}, {0, 0}).shapes.empty());
    tool->onPoint(host, {10, 0});
    tool->onPoint(host, {0, 25});
    CHECK(lastDimension(host).measuredText() == "R10");
    CHECK(geo::areClose(lastDimension(host).second, {0, 10}));

    tool = started(ToolKind::DimDiameter, host);
    tool->onPoint(host, {10, 0});
    tool->onPoint(host, {5, 0});
    CHECK(lastDimension(host).measuredText() == "Ø20");
}

TEST_CASE("WYMKAT from two lines, an arc and three points", "[tools][dimension]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{10, 0}, {50, 0}});
    host.doc.addEntity(geo::LineSegment{{0, 10}, {0, 50}});
    host.doc.addEntity(geo::LineSegment{{10, 80}, {50, 80}});
    auto tool = started(ToolKind::DimAngular, host);
    tool->onPoint(host, {30, 0});
    tool->onPoint(host, {30, 80}); // parallel: asked again
    tool->onPoint(host, {0, 30});
    tool->onPoint(host, {20, 20});
    CHECK(lastDimension(host).measuredText() == "90°");

    host.doc.addEntity(geo::Arc{{200, 0}, 20.0, geo::Angle{}, geo::Angle::fromDegrees(120.0)});
    tool = started(ToolKind::DimAngular, host);
    tool->onPoint(host, {220, 0});
    tool->onPoint(host, {200, 30});
    CHECK(lastDimension(host).measuredText() == "120°");

    tool = started(ToolKind::DimAngular, host);
    tool->finish(host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {10, 0});
    tool->onPoint(host, {10, 10});
    tool->onPoint(host, {-5, 0});
    CHECK(lastDimension(host).measuredText() == "315°");
}

TEST_CASE("WYMIAR chooses the kind by the object, also inside a polyline", "[tools][dimension]") {
    FakeHost host;
    host.doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {60, 20}));
    host.doc.addEntity(geo::Circle{{200, 0}, 10.0});
    auto tool = started(ToolKind::Dimension, host);
    tool->onPoint(host, {30, 20});
    tool->onPoint(host, {30, 35});
    CHECK(lastDimension(host).kind == DimensionKind::Linear);
    CHECK(lastDimension(host).measuredText() == "60");
    tool = started(ToolKind::Dimension, host);
    tool->onPoint(host, {210, 0});
    tool->onPoint(host, {205, 0});
    CHECK(lastDimension(host).kind == DimensionKind::Diameter);
}

TEST_CASE("WYMSZEREG and WYMBAZA go on from the last dimension", "[tools][dimension]") {
    FakeHost host;
    auto nothing = started(ToolKind::DimContinue, host);
    CHECK_FALSE(nothing->acquiresPoints()); // asks which dimension
    auto tool = started(ToolKind::DimLinear, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {10, 0});
    tool->onPoint(host, {5, 20});

    auto chain = started(ToolKind::DimContinue, host);
    chain->onPoint(host, {25, 0});
    chain->onPoint(host, {45, 3});
    CHECK_FALSE(chain->isFinished());
    chain->finish(host);
    CHECK(lastDimension(host).measuredText() == "20");
    CHECK(geo::isClose(lastDimension(host).lineEnds()[0].y, 20.0));

    auto base = started(ToolKind::DimBaseline, host);
    base->onKeyword(host, "W");
    base->onPoint(host, {5, 20});
    base->onPoint(host, {25, 0});
    CHECK(lastDimension(host).measuredText() == "25");
    CHECK(geo::isClose(lastDimension(host).lineEnds()[0].y, 23.75));
}

TEST_CASE("New dimensions take the current style", "[tools][dimension]") {
    FakeHost host;
    auto styles = host.doc.dimensionStyles();
    styles.styles.push_back(styles.styles[0]);
    styles.styles[1].name = "Duzy";
    styles.styles[1].scale = 10.0;
    styles.current = 1;
    host.doc.setDimensionStyles(styles);
    auto tool = started(ToolKind::DimAligned, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {100, 0});
    tool->onPoint(host, {0, 50});
    CHECK(lastDimension(host).style.name == "Duzy");
}

TEST_CASE("Properties of a dimension: text, style and measurement", "[tools][properties][dimension]") {
    FakeHost host;
    geo::Dimension d;
    d.second = {40, 0};
    d.linePoint = {0, 20};
    const std::vector ids{host.doc.addEntity(d)};
    auto styles = host.doc.dimensionStyles();
    styles.styles.push_back(styles.styles[0]);
    styles.styles[1].name = "Drugi";
    host.doc.setDimensionStyles(styles);

    const auto sheet = describeSelection(host.doc, ids);
    CHECK(sheet.title == "Wymiar liniowy");
    const auto row = [&](std::string_view key) {
        for (const auto& r : sheet.rows) {
            if (r.key == key) {
                return r;
            }
        }
        return PropertyRow{};
    };
    CHECK(std::get<std::string>(*row("content").value) == "<>");
    CHECK(std::get<std::string>(*row("dim_style").value) == "ISO-25");
    CHECK(row("measurement").readOnly);

    host.execute(makePropertyChange(host.doc, ids, "content", std::string{"<> H7"}));
    CHECK(lastDimension(host).displayedText() == "40 H7");
    host.execute(makePropertyChange(host.doc, ids, "content", std::string{""}));
    CHECK(lastDimension(host).text.empty());
    host.execute(makePropertyChange(host.doc, ids, "dim_style", std::string{"Drugi"}));
    CHECK(lastDimension(host).style.name == "Drugi");
    CHECK_FALSE(makePropertyChange(host.doc, ids, "dim_style", std::string{"Brak"}));
}

TEST_CASE("Dimension commands on a sheet measure the model", "[tools][dimension][layout]") {
    /// Picks what the view shows, like the canvas.
    struct SheetHost : FakeHost {
        model::EntityId view;
        std::optional<ViewPick> pickThroughView(const geo::Vec2& p) const override {
            const auto at = std::get<model::SheetView>(doc.findEntity(view)->geometry).toModel(p);
            for (const auto& e : doc.entities()) {
                if (e.space.isModel() && e.distanceToPoint(at) < 5.0) {
                    return ViewPick{view, e.id};
                }
            }
            return std::nullopt;
        }
    } host;
    host.doc.addEntity(geo::LineSegment{{0, 0}, {1000, 0}});
    host.doc.addEntity(geo::Circle{{500, 300}, 100});
    const auto layout = host.doc.makeLayout();
    host.doc.setLayouts({layout});
    host.doc.setCurrentSpace(layout.id);
    host.view = host.doc.addEntity(model::SheetView{{100, 100}, 100, 100, {500, 200}, 0.05});

    auto tool = started(ToolKind::DimLinear, host);
    tool->onPoint(host, {75, 90});
    tool->onPoint(host, {100, 90});
    const auto shown = tool->preview(host.doc, {}, {90, 80});
    CHECK(std::get<geo::Dimension>(shown.shapes[0].geometry).measuredText() == "500");
    tool->onPoint(host, {90, 80});
    CHECK(lastDimension(host).measuredText() == "500");

    tool = started(ToolKind::DimContinue, host);
    tool->onPoint(host, {125, 90});
    CHECK(lastDimension(host).measuredText() == "500");
    tool->finish(host);

    tool = started(ToolKind::DimRadius, host);
    tool->onPoint(host, {100, 110});
    tool->onPoint(host, {110, 110});
    CHECK(tool->isFinished());
    CHECK(lastDimension(host).measuredText() == "R100");
    CHECK(host.doc.entities().back().links);

    tool = started(ToolKind::DimAligned, host);
    tool->finish(host);
    tool->onPoint(host, {80, 90});
    tool->onPoint(host, {80, 85});
    CHECK(lastDimension(host).measuredText() == "1000");

    // The factor can be put right by hand.
    const std::vector ids{host.doc.entities().back().id};
    host.execute(makePropertyChange(host.doc, ids, "viewFactor", 2.0));
    CHECK(lastDimension(host).measuredText() == "100");
    CHECK_FALSE(makePropertyChange(host.doc, ids, "viewFactor", 0.0));
}
