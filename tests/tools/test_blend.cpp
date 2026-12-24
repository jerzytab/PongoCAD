// BLEND: a spline between the ends of two objects.

#include "fake_host.hpp"

#include <microcad/core/model/Blend.hpp>

#include <cmath>

using namespace microcad::test;
using model::BlendContinuity;

namespace {

bool isParallel(const geo::Vec2& a, const geo::Vec2& b) {
    return std::abs(a.cross(b)) < 1e-6 * a.length() * b.length() && a.dot(b) > 0.0;
}

/// Signed, going along the curve.
double curvatureAt(const geo::Spline& s, double at) {
    constexpr double kStep = 1e-5;
    const auto t = s.tangentAt(at);
    const auto next = s.tangentAt(at + kStep);
    return t.cross(next) / (t.length() * next.length()) / (s.pointAt(at + kStep) - s.pointAt(at)).length();
}

} // namespace

TEST_CASE("A blend goes on in the direction of both objects", "[tools][blend]") {
    const geo::LineSegment left{{0, 0}, {10, 0}};
    const geo::LineSegment right{{30, 20}, {30, 50}};
    for (const auto continuity : {BlendContinuity::Tangent, BlendContinuity::Smooth}) {
        const auto out = model::blendCurves(left, {9, 0}, right, {30, 21}, continuity);
        REQUIRE(out.has_value());
        REQUIRE(out->isValid());
        CHECK(geo::areClose(out->startPoint(), {10, 0}));
        CHECK(geo::areClose(out->endPoint(), {30, 20}));
        CHECK(isParallel(out->tangentAt(out->startParam()), {1, 0}));
        CHECK(isParallel(out->tangentAt(out->endParam()), {0, 1}));
    }
    // The other end of the line, and so the other way.
    const auto back = model::blendCurves(left, {1, 0}, right, {30, 21}, BlendContinuity::Tangent);
    REQUIRE(back.has_value());
    CHECK(geo::areClose(back->startPoint(), {0, 0}));
    CHECK(isParallel(back->tangentAt(back->startParam()), {-1, 0}));
}

TEST_CASE("A smooth blend bends like the objects do", "[tools][blend]") {
    const geo::Arc arc{{0, 0}, 10.0, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(90)};
    const geo::LineSegment line{{-40, 30}, {-80, 30}};
    geo::Polyline bulged;
    bulged.vertices = {{{0, -10}, std::tan(geo::Angle::fromDegrees(22.5).radians())}, {{10, 0}}, }; // a quarter of the same circle
    const auto spline = geo::Spline::fromEllipse({{0, 0}, {10, 0}, 1.0, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(90)});

    const auto fromArc = model::blendCurves(arc, {0, 10}, line, {-41, 30}, BlendContinuity::Smooth);
    REQUIRE(fromArc.has_value());
    CHECK(geo::areClose(fromArc->startPoint(), {0, 10}));
    CHECK(isParallel(fromArc->tangentAt(fromArc->startParam()), {-1, 0}));
    CHECK(std::abs(curvatureAt(*fromArc, 0.0) - 0.1) < 1e-3);
    CHECK(std::abs(curvatureAt(*fromArc, 1.0 - 1e-5)) < 1e-3);

    const auto fromSpline = model::blendCurves(spline, {0, 10}, line, {-41, 30}, BlendContinuity::Smooth);
    REQUIRE(fromSpline.has_value());
    CHECK(std::abs(curvatureAt(*fromSpline, 0.0) - 0.1) < 1e-3);

    // Clockwise from its start.
    const auto fromStart = model::blendCurves(arc, {10, 0}, line, {-41, 30}, BlendContinuity::Smooth);
    REQUIRE(fromStart.has_value());
    CHECK(isParallel(fromStart->tangentAt(0.0), {0, -1}));
    CHECK(std::abs(curvatureAt(*fromStart, 0.0) + 0.1) < 1e-3);

    const auto fromPolyline = model::blendCurves(bulged, {10, 0}, line, {-41, 30}, BlendContinuity::Smooth);
    REQUIRE(fromPolyline.has_value());
    CHECK(isParallel(fromPolyline->tangentAt(0.0), {0, 1}));
    CHECK(std::abs(curvatureAt(*fromPolyline, 0.0) - 0.1) < 1e-3);
}

TEST_CASE("Closed objects and ends that meet cannot be blended", "[tools][blend]") {
    const geo::LineSegment line{{0, 0}, {10, 0}};
    CHECK_FALSE(model::blendCurves(line, {9, 0}, geo::Circle{{30, 0}, 5}, {25, 0}, BlendContinuity::Tangent).has_value());
    CHECK_FALSE(model::blendCurves(line, {9, 0}, geo::LineSegment{{10, 0}, {10, 9}}, {10, 1}, BlendContinuity::Tangent).has_value());
    CHECK_FALSE(model::blendCurves(line, {9, 0}, line, {9, 0}, BlendContinuity::Tangent).has_value());
}

TEST_CASE("BLEND adds a spline and remembers the continuity", "[tools][blend]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    host.doc.addEntity(geo::LineSegment{{30, 20}, {60, 20}});
    host.doc.addEntity(geo::Circle{{100, 0}, 5});
    auto tool = started(ToolKind::Blend, host);
    REQUIRE(tool->onKeyword(host, "C"));
    REQUIRE(tool->onKeyword(host, "S"));
    tool->onPoint(host, {95, 0}); // a circle has no ends
    tool->onPoint(host, {10, 0});
    CHECK(host.doc.entities().size() == 3);
    tool->onPoint(host, {30, 20});
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entities().size() == 4);
    CHECK(geometryOf<geo::Spline>(host.doc.entities().back()).degree == 5);
    CHECK(host.settings().blendSmooth);
    host.undo.undo(host.doc);
    CHECK(host.doc.entities().size() == 3);
}
