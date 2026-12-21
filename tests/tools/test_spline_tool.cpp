#include "fake_host.hpp"

#include <opencad2d/core/geometry/Spline.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/tools/EntityProperties.hpp>
#include <opencad2d/tools/ToolInput.hpp>

using namespace opencad2d::test;

namespace {

const geo::Spline& lastSpline(const FakeHost& host) {
    REQUIRE(host.doc.entityCount() > 0);
    return geometryOf<geo::Spline>(host.doc.entities().back());
}

} // namespace

TEST_CASE("SPLAJN draws a curve through the points", "[tools][spline]") {
    FakeHost host;
    auto tool = started(ToolKind::Spline, host);
    CHECK(tool->preview(host.doc, {}, {1, 1}).shapes.empty());
    tool->onPoint(host, {0, 0});
    REQUIRE(applyTypedInput(*tool, host, "10,8", {}));
    tool->onPoint(host, {50, 50});
    REQUIRE(applyTypedInput(*tool, host, "C", {})); // takes the last one back
    REQUIRE(applyTypedInput(*tool, host, "@10,-8", {}));
    CHECK(tool->preview(host.doc, {}, {30, 5}).shapes.size() == 1);
    CHECK(host.doc.entityCount() == 0);
    tool->finish(host);
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 1);
    const auto& through = lastSpline(host).fitPoints;
    REQUIRE(through.size() == 3);
    CHECK(geo::areClose(through[1], {10, 8}));
    CHECK(geo::areClose(through[2], {20, 0}));
    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 0);
}

TEST_CASE("SPLAJN closes and takes control points", "[tools][spline]") {
    FakeHost host;
    auto tool = started(ToolKind::Spline, host);
    REQUIRE(applyTypedInput(*tool, host, "W", {}));
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {10, 0});
    CHECK_FALSE(applyTypedInput(*tool, host, "Z", {}));
    tool->onPoint(host, {10, 10});
    CHECK(tool->preview(host.doc, {}, {0, 10}).shapes.size() == 2); // the curve and its control polygon
    REQUIRE(applyTypedInput(*tool, host, "Z", {}));
    CHECK(tool->isFinished());
    CHECK(lastSpline(host).closed);
    CHECK(lastSpline(host).fitPoints.empty());

    // The method is remembered.
    auto next = started(ToolKind::Spline, host);
    next->onPoint(host, {0, 0});
    next->onPoint(host, {5, 5});
    next->onPoint(host, {9, 0});
    next->cancel(host); // Esc keeps the curve
    CHECK(host.doc.entityCount() == 2);
    CHECK(lastSpline(host).fitPoints.empty());

    // One point is no curve.
    auto single = started(ToolKind::Spline, host);
    single->onPoint(host, {0, 0});
    single->finish(host);
    CHECK(single->isFinished());
    CHECK(host.doc.entityCount() == 2);
}

TEST_CASE("PRZETNIJ and properties of splines", "[tools][spline]") {
    FakeHost host;
    host.doc.addEntity(*geo::Spline::throughPoints(std::vector<geo::Vec2>{{0, 0}, {10, 10}, {20, -10}, {30, 0}}, false));
    host.doc.addEntity(geo::LineSegment{{12, -20}, {12, 20}});
    const auto sheet = opencad2d::tools::describeSelection(host.doc, std::array{host.doc.entities()[0].id});
    CHECK(sheet.title == "Splajn");
    const double whole = geometryOf<geo::Spline>(host.doc.entities()[0]).length();
    auto tool = started(ToolKind::Trim, host);
    tool->onPoint(host, geometryOf<geo::Spline>(host.doc.entities()[0]).pointAt(2.0));
    REQUIRE(host.doc.entityCount() == 2);
    for (const auto& entity : host.doc.entities()) {
        if (const auto* left = std::get_if<geo::Spline>(&entity.geometry)) {
            CHECK(geo::isClose(left->startPoint().x, 12.0, 1e-7));
            CHECK(geo::areClose(left->endPoint(), {30, 0}));
            CHECK(left->length() < whole);
        }
    }
}
