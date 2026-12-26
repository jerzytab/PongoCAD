// The array that the window of ARRAYCLASSIC describes.

#include "fake_host.hpp"

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/tools/ArrayForm.hpp>

#include <catch2/catch_approx.hpp>

#include <array>

using namespace microcad::test;
using Catch::Approx;
using microcad::tools::ArrayForm;
using microcad::tools::ArrayPick;
using enum ArrayForm::Method;

TEST_CASE("Rows and columns of an array form", "[tools][array]") {
    ArrayForm form{.rows = 2, .columns = 3, .rowSpacing = -10.0, .columnSpacing = 20.0};
    CHECK(form.problem(1) == nullptr);
    CHECK(form.problem(0) != nullptr);
    const auto level = form.placements({}, {});
    REQUIRE(level.size() == 5);
    CHECK(geo::areClose(level.back().delta, {40.0, -10.0}));
    form.angle = 90.0;
    CHECK(geo::areClose(form.placements({}, {}).back().delta, {10.0, 40.0}));
    const model::Ucs turned{{5.0, 5.0}, geo::Angle::fromDegrees(90.0)};
    CHECK(geo::areClose(form.placements(turned, {}).back().delta, {-40.0, 10.0}));
    form.columnSpacing = 0.0;
    CHECK(form.problem(1) != nullptr);
    form.columns = 1;
    CHECK(form.problem(1) == nullptr);
    form.rows = 1;
    CHECK(form.problem(1) != nullptr);
    form = {.rows = 400, .columns = 400};
    CHECK(form.problem(1) != nullptr);
}

TEST_CASE("The third value of a polar array is worked out", "[tools][array]") {
    ArrayForm form{.polar = true, .count = 6, .fill = 360.0};
    CHECK(form.completed().step == Approx(60.0));
    form.fill = -90.0;
    CHECK(form.completed().step == Approx(-18.0));
    form = {.polar = true, .method = CountAndStep, .count = 4, .step = 90.0};
    CHECK(form.completed().fill == Approx(360.0));
    form.step = 30.0;
    CHECK(form.completed().fill == Approx(90.0));
    form = {.polar = true, .method = FillAndStep, .fill = 360.0, .step = 90.0};
    CHECK(form.completed().count == 4); // the fifth would lie on the first
    form.step = 100.0;
    CHECK(form.completed().count == 4);
    form.fill = -90.0;
    form.step = 30.0;
    CHECK(form.completed().count == 4);
    CHECK(form.completed().step == Approx(-30.0));
    form.step = 0.0;
    CHECK(form.problem(1) != nullptr);
    form.step = 1e-7;
    CHECK(form.problem(1) != nullptr);
}

TEST_CASE("Items of a polar array turn or keep level", "[tools][array]") {
    ArrayForm form{.polar = true, .centre = {0.0, 0.0}, .count = 4};
    const model::EntityGeometry item = geo::LineSegment{{10.0, 0.0}, {20.0, 0.0}};
    const auto first = [&] { return std::get<geo::LineSegment>(form.placements({}, {15.0, 0.0}).front().of(item)); };
    CHECK(geo::areClose(first().end, {0.0, 20.0}));
    form.turnItems = false;
    CHECK(geo::areClose(first().start, {-5.0, 15.0}));
    form.base = geo::Vec2{10.0, 0.0};
    CHECK(geo::areClose(first().start, {0.0, 10.0}));
}

TEST_CASE("Values of an array form from the drawing", "[tools][array]") {
    ArrayForm form{.centre = {10.0, 10.0}};
    const auto take = [&](ArrayPick pick, geo::Vec2 a, geo::Vec2 b) {
        const std::array points{a, b};
        takePoints(form, pick, std::span{points}.first(microcad::tools::pointsFor(pick)), {});
    };
    take(ArrayPick::Spacings, {0.0, 0.0}, {30.0, -20.0});
    CHECK(form.columnSpacing == Approx(30.0));
    CHECK(form.rowSpacing == Approx(-20.0));
    take(ArrayPick::ColumnSpacing, {0.0, 0.0}, {-3.0, 4.0});
    CHECK(form.columnSpacing == Approx(-5.0));
    take(ArrayPick::Angle, {0.0, 0.0}, {5.0, 5.0});
    CHECK(form.angle == Approx(45.0));
    take(ArrayPick::Fill, {20.0, 10.0}, {10.0, 0.0});
    CHECK(form.fill == Approx(-90.0));
    take(ArrayPick::Centre, {1.0, 2.0}, {});
    CHECK(geo::areClose(form.centre, {1.0, 2.0}));
}

TEST_CASE("The preview of an array makes it or goes back", "[tools][array]") {
    FakeHost host;
    host.selected = {host.doc.addEntity(geo::Circle{{0.0, 0.0}, 1.0})};
    host.toolSettings.arrayForm = {.rows = 2, .columns = 2, .rowSpacing = 5.0, .columnSpacing = 5.0};
    auto tool = started(ToolKind::ArrayPreview, host);
    CHECK(tool->preview(host.doc, host.selected, {}).shapes.size() == 3);
    SECTION("back") {
        tool->onPoint(host, {1.0, 1.0});
        CHECK(tool->isFinished());
        CHECK_FALSE(host.toolSettings.arrayMade);
        CHECK(host.doc.entityCount() == 1);
    }
    SECTION("made") {
        tool->finish(host);
        CHECK(host.toolSettings.arrayMade);
        CHECK(host.doc.entityCount() == 4);
    }
}
