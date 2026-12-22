// ODLEG, POLE, ZMIERZPROMIEŃ, ZMIERZKĄT, ID, LISTA, PODZIEL and ZMIERZ.

#include "fake_host.hpp"

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/tools/ToolInput.hpp>

#include <algorithm>
#include <string>

using namespace microcad::test;
using geo::Vec2;

namespace {

bool said(const FakeHost& host, std::string_view text) {
    const bool found = std::ranges::any_of(host.prompts, [&](const auto& p) { return p.contains(text); });
    if (!found) {
        for (const auto& p : host.prompts) {
            UNSCOPED_INFO(p);
        }
    }
    return found;
}

} // namespace

TEST_CASE("Distance between two points and along many", "[tools][inquiry]") {
    FakeHost host;
    auto tool = started(ToolKind::Distance, host);
    tool->onPoint(host, {1, 2});
    CHECK(tool->preview(host.doc, {}, {4, 6}).labels.front().text == "5.0000");
    tool->onPoint(host, {4, 6});
    CHECK(tool->isFinished());
    CHECK(host.prompts.back() == "Odległość = 5.0000, kąt = 53.13°, przyrost X = 3.0000, przyrost Y = 4.0000");

    // Geodesists count from the North.
    host.doc.setUnits({.lengthPrecision = 2, .angle = model::AngleFormat::Grads, .clockwise = true, .zeroDirection = 90.0});
    tool = started(ToolKind::Distance, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {5, 5});
    CHECK(said(host, "Odległość = 7.07, kąt = 50.00g"));

    tool = started(ToolKind::Distance, host);
    tool->onPoint(host, {0, 0});
    REQUIRE(tool->onKeyword(host, "W"));
    tool->onPoint(host, {10, 0});
    tool->onPoint(host, {10, 99});
    REQUIRE(tool->onKeyword(host, "C"));
    tool->onPoint(host, {10, 10});
    tool->finish(host);
    CHECK(tool->isFinished());
    CHECK(said(host, "Odległość = 20.00"));
    CHECK(host.doc.entityCount() == 0);
}

TEST_CASE("Area by corners, object and inner point", "[tools][inquiry]") {
    FakeHost host;
    host.doc.addEntity(geo::Circle{{50, 0}, 10});
    host.doc.addEntity(geo::LineSegment{{100, 0}, {110, 0}});
    host.doc.addEntity(geo::Polyline::makeRectangle({0, 50}, {20, 60}));

    auto tool = started(ToolKind::Area, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {10, 0});
    tool->finish(host); // too few
    CHECK_FALSE(tool->isFinished());
    CHECK(tool->preview(host.doc, {}, {10, 10}).labels.front().text == "Pole = 50.0000");
    tool->onPoint(host, {10, 10});
    tool->finish(host);
    CHECK(tool->isFinished());
    CHECK(said(host, "Pole = 50.0000, obwód = 34.1421"));

    tool = started(ToolKind::Area, host);
    REQUIRE(tool->onKeyword(host, "O"));
    CHECK_FALSE(tool->acquiresPoints());
    tool->onPoint(host, {105, 0});
    CHECK(said(host, "nie ma pola"));
    CHECK_FALSE(tool->isFinished());
    tool->onPoint(host, {60, 0});
    CHECK(tool->isFinished());
    CHECK(said(host, "Pole = 314.1593, obwód = 62.8319"));

    // The rectangle less the circle, both by a point inside.
    tool = started(ToolKind::Area, host);
    REQUIRE(tool->onKeyword(host, "D"));
    REQUIRE(tool->onKeyword(host, "W"));
    tool->onPoint(host, {5, 55});
    CHECK(said(host, "Pole całkowite = 200.0000"));
    REQUIRE(tool->onKeyword(host, "OD"));
    tool->onPoint(host, {50, 0});
    CHECK(said(host, "Pole całkowite = -114.1593"));
    tool->onPoint(host, {500, 500});
    CHECK(said(host, "Nie znaleziono"));
    CHECK_FALSE(tool->isFinished());
    tool->finish(host);
    CHECK(tool->isFinished());
}

TEST_CASE("Radius and angle of picked objects", "[tools][inquiry]") {
    FakeHost host;
    host.doc.addEntity(geo::Arc{{0, 0}, 10, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(90)});
    host.doc.addEntity(geo::LineSegment{{100, 0}, {110, 0}});
    host.doc.addEntity(geo::LineSegment{{100, 5}, {110, 15}});
    host.doc.addEntity(geo::ConstructionLine{{0, -50}, {1, 0}, false});

    auto tool = started(ToolKind::MeasureRadius, host);
    tool->onPoint(host, {105, 0});
    CHECK(said(host, "To nie jest okrąg ani łuk"));
    tool->onPoint(host, {10, 0});
    CHECK(tool->isFinished());
    CHECK(said(host, "Promień = 10.0000, średnica = 20.0000, długość łuku = 15.7080"));

    tool = started(ToolKind::MeasureAngle, host);
    tool->onPoint(host, {10, 0});
    CHECK(host.prompts.back() == "Kąt = 90.00°");

    // The lines meet at (95, 0); both were picked to the right of it.
    tool = started(ToolKind::MeasureAngle, host);
    tool->onPoint(host, {105, 0});
    tool->onPoint(host, {105, 10});
    CHECK(tool->isFinished());
    CHECK(host.prompts.back() == "Kąt = 45.00°");

    tool = started(ToolKind::MeasureAngle, host);
    tool->onPoint(host, {105, 0});
    tool->onPoint(host, {30, -50});
    CHECK(host.prompts.back() == "Linie są równoległe.");

    tool = started(ToolKind::MeasureAngle, host);
    tool->finish(host); // by a vertex
    CHECK(tool->acquiresPoints());
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {5, 0});
    tool->onPoint(host, {0, 0}); // no direction
    CHECK_FALSE(tool->isFinished());
    tool->onPoint(host, {-5, -5});
    CHECK(host.prompts.back() == "Kąt = 135.00°");
}

TEST_CASE("Coordinates and lists", "[tools][inquiry]") {
    FakeHost host;
    auto tool = started(ToolKind::PointCoordinates, host);
    tool->onPoint(host, {3, 4});
    CHECK(host.prompts.back() == "X = 3.0000, Y = 4.0000");

    const auto layer = host.doc.addLayer("Ściany", model::ColorRgb{200, 10, 10});
    host.selected = {
        host.doc.addEntity(geo::Polyline{{Vec2{0, 0}, {Vec2{10, 0}, 1.0}, Vec2{10, 10}, Vec2{0, 10}}, false}, layer),
        host.doc.addEntity(geo::Ellipse{.center = {0, 0}, .majorAxis = {10, 0}, .ratio = 0.5}),
    };
    host.prompts.clear();
    tool = started(ToolKind::List, host);
    CHECK(tool->isFinished());
    REQUIRE(host.prompts.size() == 2);
    for (const char* line : {"Warstwa: Ściany", "Kolor: JakWarstwa", "Wierzchołki: 4\n", "Zamknięta: Nie", "Długość: 35.7080",
                             "Pole po domknięciu: 139.2699", "Punkt 2: 10.0000, 0.0000, dalej łuk o promieniu 5.0000"}) {
        INFO(host.prompts[0]);
        CHECK(host.prompts[0].contains(line));
    }
    CHECK(host.prompts[1].contains("Długość: 48.4422"));
    CHECK(host.selected.size() == 2); // still selected

    host.selected.clear();
    for (int i = 0; i < 101; ++i) {
        host.selected.push_back(host.doc.addEntity(geo::Point{{static_cast<double>(i), 0}}));
    }
    started(ToolKind::List, host);
    CHECK(host.prompts.back() == "LISTA Pokazano 100 z 101 obiektów.");
}

TEST_CASE("Points that divide an object", "[tools][divide]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    host.doc.addEntity(geo::Text{{0, 50}, 5, {}, "A"});
    const auto tool = started(ToolKind::Divide, host);
    tool->onPoint(host, {1, 51});
    CHECK(said(host, "nie można podzielić"));
    tool->onPoint(host, {1, 0});
    CHECK_FALSE(tool->onNumber(host, 2.5, {}));
    CHECK_FALSE(tool->onNumber(host, 1, {}));
    CHECK_FALSE(tool->onNumber(host, 40'000, {}));
    REQUIRE(tool->onNumber(host, 4, {}));
    CHECK(tool->isFinished());
    CHECK(said(host, "Wstawiono punktów: 3"));
    REQUIRE(host.doc.entityCount() == 5);
    CHECK(geo::areClose(geometryOf<geo::Point>(host.doc.entities()[3]).position, {5, 0}));
    host.undo.undo(host.doc); // all at once
    CHECK(host.doc.entityCount() == 2);
}

TEST_CASE("Blocks at a distance along an object", "[tools][divide]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0, 0}, {10, 10}});
    model::Entity part;
    part.geometry = geo::LineSegment{{0, 0}, {1, 0}};
    REQUIRE(host.doc.defineBlock(model::makeBlock("Znak", {}, {part})));
    const auto measured = [&](bool align) {
        const auto tool = started(ToolKind::Measure, host);
        tool->onPoint(host, {9, 9});
        REQUIRE(tool->onKeyword(host, "B"));
        CHECK(tool->wantsText());
        tool->onText(host, "Nic");
        CHECK(said(host, "Nie ma bloku \"Nic\""));
        tool->onText(host, "Znak");
        if (align) {
            tool->finish(host); // as offered
        } else {
            REQUIRE(tool->onKeyword(host, "N"));
        }
        CHECK_FALSE(tool->onNumber(host, 0, {}));
        CHECK_FALSE(tool->onNumber(host, 15, {})); // longer than the line
        CHECK_FALSE(tool->onNumber(host, 1e-5, {})); // far too many
        // The distance is shown with two points.
        tool->onPoint(host, {100, 100});
        tool->onPoint(host, {100, 105});
        CHECK(tool->isFinished());
    };
    measured(true);
    REQUIRE(host.doc.entityCount() == 3);
    const auto first = geometryOf<model::Insert>(host.doc.entities()[1]);
    CHECK(geo::isClose(first.position.x, 6.464466, 1e-6));
    CHECK(geo::isClose(first.rotation.degrees(), 45.0, 1e-9));
    measured(false);
    REQUIRE(host.doc.entityCount() == 5);
    CHECK(geo::isZero(geometryOf<model::Insert>(host.doc.entities()[3]).rotation.degrees()));
}

TEST_CASE("One command measures again and again", "[tools][inquiry][measuregeom]") {
    FakeHost host;
    host.doc.addEntity(geo::Circle{{50, 0}, 10});
    const auto tool = started(ToolKind::MeasureGeometry, host);
    CHECK_FALSE(tool->acquiresPoints()); // sizes around the cursor come first
    REQUIRE(tool->onKeyword(host, "O"));
    CHECK(tool->acquiresPoints());

    // "@" counts from the last point.
    tool->onPoint(host, {1, 1});
    REQUIRE(applyTypedInput(*tool, host, "@3,4", {0, 0}));
    CHECK(said(host, "Odległość = 5.0000"));
    CHECK_FALSE(tool->isFinished());
    CHECK_FALSE(tool->lastPoint().has_value());
    CHECK(host.prompts.back().contains("Podaj opcję"));

    REQUIRE(tool->onKeyword(host, "P"));
    CHECK_FALSE(tool->acquiresPoints());
    tool->onPoint(host, {60, 0});
    CHECK(said(host, "Promień = 10.0000"));
    CHECK(host.prompts.back().ends_with("<Promień>:"));

    REQUIRE(tool->onKeyword(host, "E"));
    REQUIRE(tool->onKeyword(host, "O")); // the object for the area, not the distance
    tool->onPoint(host, {60, 0});
    CHECK(said(host, "Pole = 314.1593"));

    REQUIRE(tool->onKeyword(host, "K"));
    tool->finish(host); // by a vertex
    for (const Vec2 p : {Vec2{0, 0}, Vec2{5, 0}, Vec2{0, 5}}) {
        tool->onPoint(host, p);
    }
    CHECK(said(host, "Kąt = 90.00°"));

    REQUIRE(tool->onKeyword(host, "O"));
    tool->finish(host); // nothing measured: back to the options
    CHECK_FALSE(tool->isFinished());
    CHECK_FALSE(tool->onKeyword(host, "BZDURA"));
    CHECK_FALSE(tool->onNumber(host, 5, {}));
    CHECK_FALSE(said(host, "Polecenie:"));
    REQUIRE(tool->onKeyword(host, "I"));
    CHECK(tool->isFinished());
    CHECK(host.doc.entityCount() == 1);
}

TEST_CASE("A quick look at the sizes around the cursor", "[tools][inquiry][measuregeom]") {
    using Kind = microcad::tools::PreviewMeasure::Kind;
    FakeHost host;
    const auto tool = started(ToolKind::MeasureGeometry, host);
    const auto texts = [&](const Vec2& at, Kind kind) {
        std::vector<std::string> out;
        for (const auto& m : tool->preview(host.doc, {}, at).measures) {
            if (m.kind == kind) {
                out.push_back(m.text);
            }
        }
        std::ranges::sort(out);
        return out;
    };
    using Texts = std::vector<std::string>;

    SECTION("in a closed shape with a hole") {
        host.doc.addEntity(geo::Polyline{{Vec2{0, 0}, Vec2{40, 0}, Vec2{40, 30}, Vec2{0, 60}}, true});
        host.doc.addEntity(geo::Circle{{10, 10}, 5});
        const Vec2 at{30, 10};
        CHECK(texts(at, Kind::Distance) == Texts{"25", "37.5"});
        CHECK(texts(at, Kind::Edge) == Texts{"30", "40", "50"});
        CHECK(texts(at, Kind::Radius) == Texts{"R 5"});
        CHECK(texts(at, Kind::Angle) == Texts{"126.87°"});
        CHECK(texts(at, Kind::RightAngle).size() == 1);
        CHECK(tool->preview(host.doc, {}, at).labels.empty());

        // A click tells the area, which stays shown until the cursor leaves it.
        tool->onPoint(host, at);
        CHECK(said(host, "Pole = 1721.4602, obwód = 211.4159"));
        CHECK(tool->preview(host.doc, {}, at).labels.size() == 1);
        CHECK(tool->preview(host.doc, {}, {500, 0}).labels.empty());
        CHECK(tool->preview(host.doc, {}, at).labels.empty());
        CHECK_FALSE(tool->isFinished());
        tool->finish(host);
        CHECK(tool->isFinished());
    }

    SECTION("between open lines, where one runs on past the corner") {
        host.doc.addEntity(geo::Polyline{{Vec2{0, -20}, Vec2{0, 0}, Vec2{10, 10}, Vec2{30, 30}}});
        host.doc.addEntity(geo::LineSegment{{0, 0}, {60, 0}});
        host.doc.addEntity(geo::LineSegment{{10, 10}, {60, 10}});
        host.doc.addEntity(geo::LineSegment{{60, -20}, {60, 80}});
        CHECK(texts({40, 5}, Kind::Distance) == Texts{"10", "55"});
        CHECK(texts({40, 5}, Kind::Edge) == Texts{"100", "14.1421", "50", "60"});
        CHECK(texts({40, 5}, Kind::Angle) == Texts{"45°", "45°"}); // not 135 at the upper one
        CHECK(texts({40, 5}, Kind::RightAngle).size() == 2);
        CHECK(texts({-50, 500}, Kind::Distance).empty());
    }

    SECTION("arcs, ellipses, endless lines, blocks and hidden layers") {
        host.doc.addEntity(geo::Ellipse{.center = {0, 0}, .majorAxis = {10, 0}, .ratio = 0.5});
        CHECK(texts({0, 0}, Kind::Distance) == Texts{"10", "20"});
        host.doc.addEntity(geo::ConstructionLine{.base = {100, 3}, .direction = {1, 0}});
        host.doc.addEntity(geo::ConstructionLine{.base = {-100, -2}, .direction = {1, 0}, .ray = true});
        CHECK(texts({0, 0}, Kind::Distance) == Texts{"20", "5"});
        CHECK(texts({-200, 0}, Kind::Distance).empty()); // the ray does not reach there
    }
}
