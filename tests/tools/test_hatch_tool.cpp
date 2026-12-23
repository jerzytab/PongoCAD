#include "fake_host.hpp"

#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/tools/EntityProperties.hpp>
#include <microcad/tools/ToolInput.hpp>

using namespace microcad::test;

namespace {

const geo::Hatch& lastHatch(const FakeHost& host) {
    REQUIRE(host.doc.entityCount() > 0);
    return geometryOf<geo::Hatch>(host.doc.entities().back());
}

} // namespace

TEST_CASE("KRESKOWANIE fills the areas around picked points", "[tools][hatch]") {
    FakeHost host;
    host.doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {100, 60}));
    host.doc.addEntity(geo::Circle{{50, 30}, 10});
    auto tool = started(ToolKind::Hatch, host);
    CHECK_FALSE(tool->acquiresPoints());
    CHECK(tool->preview(host.doc, {}, {200, 0}).shapes.empty());
    CHECK(tool->preview(host.doc, {}, {5, 5}).shapes.size() == 1);
    tool->onPoint(host, {200, 0}); // not closed
    CHECK(host.doc.entityCount() == 2);
    tool->onPoint(host, {5, 5});
    REQUIRE(host.doc.entityCount() == 3);
    CHECK(lastHatch(host).pattern.name == "ANSI31");
    CHECK(geo::isClose(lastHatch(host).area(), 6000.0 - 100.0 * geo::kPi));

    // The new hatch does not split the next area.
    tool->onPoint(host, {50, 30});
    CHECK(geo::isClose(lastHatch(host).area(), 100.0 * geo::kPi));
    CHECK_FALSE(tool->isFinished());
    tool->finish(host);
    CHECK(tool->isFinished());
    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 3);
}

TEST_CASE("KRESKOWANIE remembers pattern, scale and angle", "[tools][hatch]") {
    FakeHost host;
    host.doc.addEntity(geo::Circle{{0, 0}, 50});
    auto tool = started(ToolKind::Hatch, host);
    REQUIRE(applyTypedInput(*tool, host, "W", {0, 0}));
    CHECK(tool->wantsText());
    tool->onText(host, "nie ma");
    CHECK(tool->wantsText());
    tool->onText(host, "ansi37");
    CHECK_FALSE(tool->wantsText());
    REQUIRE(applyTypedInput(*tool, host, "S", {0, 0}));
    CHECK_FALSE(tool->onNumber(host, 0.0, {}));
    REQUIRE(applyTypedInput(*tool, host, "2", {0, 0}));
    REQUIRE(applyTypedInput(*tool, host, "K", {0, 0}));
    REQUIRE(applyTypedInput(*tool, host, "15", {0, 0}));
    tool->onPoint(host, {0, 0});
    CHECK(lastHatch(host).pattern.name == "ANSI37");
    CHECK(geo::isClose(lastHatch(host).scale, 2.0));
    CHECK(geo::isClose(lastHatch(host).rotation.degrees(), 15.0));

    // Scales that would draw nothing, or a black blot, are refused.
    const auto count = host.doc.entityCount();
    host.toolSettings.hatchScale = 1e-6;
    started(ToolKind::Hatch, host)->onPoint(host, {0, 0});
    host.toolSettings.hatchScale = 1e6;
    host.toolSettings.hatchPattern = "BRICK";
    auto sparse = started(ToolKind::Hatch, host);
    sparse->onPoint(host, {1, 1});
    CHECK(host.doc.entityCount() <= count + 1);
}

TEST_CASE("KRESKOWANIE takes objects picked before or during the command", "[tools][hatch]") {
    FakeHost host;
    const auto square = host.doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {20, 20}));
    host.doc.addEntity(geo::Circle{{10, 10}, 5});
    host.selected = {square};
    CHECK(started(ToolKind::Hatch, host)->isFinished());
    CHECK(geo::isClose(lastHatch(host).area(), 400.0));
    CHECK(host.selected.empty());
    host.undo.undo(host.doc);

    auto tool = started(ToolKind::Hatch, host);
    REQUIRE(tool->onKeyword(host, "O"));
    tool->onPoint(host, {0, 10});
    tool->onPoint(host, {15, 10});
    CHECK(tool->preview(host.doc, {}, {}).shapes.size() == 3);
    tool->finish(host);
    CHECK(tool->isFinished());
    CHECK(geo::isClose(lastHatch(host).area(), 400.0 - 25.0 * geo::kPi));
}

TEST_CASE("Properties of a hatch", "[tools][properties][hatch]") {
    FakeHost host;
    geo::Hatch h;
    h.loops = {geo::Polyline::makeRectangle({0, 0}, {10, 10})};
    h.pattern = *geo::findHatchPattern("ANSI31");
    const std::vector ids{host.doc.addEntity(h)};
    CHECK(describeSelection(host.doc, ids).title == "Kreskowanie");
    host.execute(makePropertyChange(host.doc, ids, "pattern", std::string{"NET"}));
    CHECK(lastHatch(host).pattern.lines.size() == 2);
    host.execute(makePropertyChange(host.doc, ids, "scale", 3.0));
    host.execute(makePropertyChange(host.doc, ids, "rotation", 30.0));
    CHECK(geo::isClose(lastHatch(host).scale, 3.0));
    CHECK(geo::isClose(lastHatch(host).rotation.degrees(), 30.0));
    CHECK_FALSE(makePropertyChange(host.doc, ids, "scale", -1.0));
    CHECK_FALSE(makePropertyChange(host.doc, ids, "pattern", std::string{"NET"}));
}

TEST_CASE("GRADIENT fills areas with two colours", "[tools][hatch][gradient]") {
    FakeHost host;
    host.doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {100, 60}));
    host.doc.addEntity(geo::Circle{{50, 30}, 10});
    host.toolSettings.gradient.shape = geo::GradientShape::Cylinder;
    host.toolSettings.hatchRotation = 10.0;
    host.toolSettings.hatchScale = 1e-6; // has no say here
    auto tool = started(ToolKind::Gradient, host);
    CHECK(tool->kind() == ToolKind::Gradient);
    CHECK_FALSE(tool->onKeyword(host, "P"));
    CHECK_FALSE(tool->onKeyword(host, "S"));
    REQUIRE(applyTypedInput(*tool, host, "K", {0, 0}));
    REQUIRE(applyTypedInput(*tool, host, "45", {0, 0}));
    tool->onPoint(host, {5, 5});
    REQUIRE(host.doc.entityCount() == 3);
    const auto& hatch = lastHatch(host);
    CHECK(hatch.gradient == host.toolSettings.gradient);
    CHECK(hatch.pattern.isSolid());
    CHECK(geo::isClose(hatch.rotation.degrees(), 45.0));
    CHECK(geo::isClose(hatch.area(), 6000.0 - 100.0 * geo::kPi));
    CHECK(geo::isClose(host.toolSettings.hatchRotation, 10.0));

    // A hatch after it is a hatch again.
    host.toolSettings.hatchScale = 1.0;
    started(ToolKind::Hatch, host)->onPoint(host, {5, 5});
    CHECK_FALSE(lastHatch(host).gradient);
}

TEST_CASE("Properties of a gradient", "[tools][properties][gradient]") {
    using microcad::core::model::ColorRgb;
    FakeHost host;
    geo::Hatch h;
    h.loops = {geo::Polyline::makeRectangle({0, 0}, {10, 10})};
    h.gradient.emplace();
    const std::vector ids{host.doc.addEntity(h)};
    const auto sheet = describeSelection(host.doc, ids);
    CHECK(sheet.title == "Gradient");
    CHECK(std::ranges::none_of(sheet.rows, [](const auto& r) { return r.key == "scale" || r.key == "pattern"; }));
    host.execute(makePropertyChange(host.doc, ids, "gradient_shape", std::string{"Spherical"}));
    host.execute(makePropertyChange(host.doc, ids, "gradient_first", ColorRgb{1, 2, 3}));
    host.execute(makePropertyChange(host.doc, ids, "gradient_second", ColorRgb{4, 5, 6}));
    host.execute(makePropertyChange(host.doc, ids, "gradient_centered", false));
    host.execute(makePropertyChange(host.doc, ids, "rotation", 30.0));
    CHECK(lastHatch(host).gradient == geo::HatchGradient{geo::GradientShape::Spherical, {1, 2, 3}, {4, 5, 6}, false});
    CHECK(geo::isClose(lastHatch(host).rotation.degrees(), 30.0));
    CHECK_FALSE(makePropertyChange(host.doc, ids, "gradient_first", ColorRgb{1, 2, 3}));
    CHECK_FALSE(makePropertyChange(host.doc, ids, "gradient_first", ColorRgb::fromByLayer()));
    CHECK_FALSE(makePropertyChange(host.doc, ids, "gradient_shape", std::string{"Kwadratowy"}));

    // Among hatches it is one of them; a pattern takes its place.
    h.gradient.reset();
    const auto other = host.doc.addEntity(h);
    const std::vector both{ids[0], other};
    CHECK_FALSE(makePropertyChange(host.doc, both, "gradient_centered", true));
    host.execute(makePropertyChange(host.doc, both, "pattern", std::string{"SOLID"}));
    CHECK_FALSE(std::get<geo::Hatch>(host.doc.findEntity(ids[0])->geometry).gradient);
}
