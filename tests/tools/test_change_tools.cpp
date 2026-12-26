// STRETCH, MATCHPROP, ARRAY and the clipboard tools.

#include "fake_host.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Associations.hpp>

using namespace pongocad::test;

namespace {

std::unique_ptr<Tool> started(FakeHost& host, ToolKind kind) {
    auto tool = makeTool(kind);
    REQUIRE(tool);
    tool->start(host);
    return tool;
}

geo::LineSegment lineAt(const FakeHost& host, std::size_t index) {
    return std::get<geo::LineSegment>(host.doc.entities().at(index).geometry);
}

} // namespace

TEST_CASE("Stretch: window, base, target", "[tools][stretch]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    host.doc.addEntity(geo::LineSegment{{10, 0}, {10, 5}});
    auto tool = started(host, ToolKind::Stretch);
    CHECK_FALSE(tool->acquiresPoints());
    tool->onPoint(host, {8, -1});
    tool->onPoint(host, {12, 6});
    tool->onPoint(host, {10, 0});
    CHECK(tool->preview(host.doc, {}, {15, 0}).shapes.size() == 4); // window, two lines, guide
    REQUIRE(tool->onNumber(host, 5.0, {20, 0}));
    CHECK(tool->isFinished());
    CHECK(geo::areClose(lineAt(host, 0).end, {15, 0}));
    CHECK(geo::areClose(lineAt(host, 1).start, {15, 0}));
    host.undo.undo(host.doc);
    CHECK(geo::areClose(lineAt(host, 0).end, {10, 0}));
}

TEST_CASE("Stretch: the window lies as the view does", "[tools][stretch]") {
    FakeHost host;
    host.level = geo::Angle::fromDegrees(30.0);
    const auto at = [&](double x, double y) { return geo::Vec2{x, y}.rotated(host.level); };
    host.doc.addEntity(geo::LineSegment{at(0, 0), at(100, 0)});
    host.doc.addEntity(geo::LineSegment{at(0, 10), at(100, 10)}); // in a window along the world axes too
    auto tool = started(host, ToolKind::Stretch);
    tool->onPoint(host, at(80, -5));
    tool->onPoint(host, at(120, 5));
    tool->onPoint(host, at(100, 0));
    tool->onPoint(host, at(120, 0));
    CHECK(geo::areClose(lineAt(host, 0).start, at(0, 0), 1e-9));
    CHECK(geo::areClose(lineAt(host, 0).end, at(120, 0), 1e-9));
    CHECK(geo::areClose(lineAt(host, 1).end, at(100, 10), 1e-9));
}

TEST_CASE("Stretch asks again when the window is empty and leaves locked layers", "[tools][stretch]") {
    FakeHost host;
    auto layer = *host.doc.findLayer(model::LayerId{2});
    layer.locked = true;
    host.doc.updateLayer(layer);
    host.doc.addEntity(geo::LineSegment{{0, 0}, {10, 0}}, layer.id);
    auto tool = started(host, ToolKind::Stretch);
    tool->onPoint(host, {8, -1});
    tool->onPoint(host, {12, 6});
    CHECK(host.prompts.back().contains("nie ma żadnego punktu"));
    CHECK_FALSE(tool->isFinished());
}

TEST_CASE("Match copies the look and the text style", "[tools][match]") {
    FakeHost host;
    geo::Text big;
    big.height = 10.0;
    big.content = "A";
    geo::Text small = big;
    small.height = 2.0;
    small.content = "B";
    small.position = {100, 0};
    const auto source = host.doc.addEntity(big, model::LayerId{3}, model::ColorRgb{1, 2, 3});
    host.doc.addEntity(small);
    host.doc.addEntity(geo::LineSegment{{200, 0}, {210, 0}});
    host.selected = {source};
    auto tool = started(host, ToolKind::MatchProperties);
    tool->onPoint(host, {101, 1});
    tool->onPoint(host, {205, 0});
    tool->finish(host);
    CHECK(tool->isFinished());

    const auto& text = host.doc.entities()[1];
    CHECK(text.layerId == model::LayerId{3});
    CHECK(text.color == model::ColorRgb{1, 2, 3});
    CHECK(std::get<geo::Text>(text.geometry).height == 10.0);
    CHECK(std::get<geo::Text>(text.geometry).content == "B");
    CHECK(host.doc.entities()[2].layerId == model::LayerId{3});
}

TEST_CASE("Match with several objects selected asks for the source", "[tools][match]") {
    FakeHost host;
    const auto a = host.doc.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    const auto b = host.doc.addEntity(geo::LineSegment{{0, 50}, {10, 50}});
    host.doc.addEntity(geo::LineSegment{{0, 100}, {10, 100}}, model::LayerId{4});
    host.selected = {a, b};
    auto tool = started(host, ToolKind::MatchProperties);
    tool->onPoint(host, {5, 100});
    CHECK(tool->isFinished());
    CHECK(host.doc.findEntity(a)->layerId == model::LayerId{4});
    CHECK(host.doc.findEntity(b)->layerId == model::LayerId{4});
    host.undo.undo(host.doc);
    CHECK(host.doc.findEntity(b)->layerId == model::LayerId{1});
}

TEST_CASE("Rectangular array", "[tools][array]") {
    FakeHost host;
    host.selected = {host.doc.addEntity(geo::LineSegment{{0, 0}, {4, 2}}, model::LayerId{2})};
    auto tool = started(host, ToolKind::Array);
    tool->finish(host); // rectangular
    REQUIRE(tool->onNumber(host, 3, {}));
    REQUIRE(tool->onNumber(host, 2, {}));
    CHECK(tool->preview(host.doc, host.selected, {10, 5}).shapes.size() == 6); // five copies and the guide

    SECTION("typed spacing") {
        REQUIRE(tool->onNumber(host, 10, {}));
        REQUIRE(tool->onNumber(host, -5, {}));
        REQUIRE(host.doc.entityCount() == 6);
        CHECK(geo::areClose(lineAt(host, 5).start, {20, -5}));
        CHECK(host.doc.entities()[5].layerId == model::LayerId{2});
    }
    SECTION("spacing shown with the cursor, from the corner of the object") {
        tool->onPoint(host, {7, 8});
        CHECK(geo::areClose(lineAt(host, 5).start, {14, 8}));
    }
    SECTION("Enter leaves half of the size free") {
        tool->finish(host);
        CHECK(geo::areClose(lineAt(host, 5).start, {12, 3}));
    }
    SECTION("copies on top of each other are refused") {
        tool->onPoint(host, {0, 8});
        CHECK_FALSE(tool->isFinished());
        CHECK(host.doc.entityCount() == 1);
        return;
    }
    CHECK(tool->isFinished());
    CHECK(host.toolSettings.arrayColumns == 3);
    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 1);
}

TEST_CASE("One column asks only for the distance of rows", "[tools][array]") {
    FakeHost host;
    host.selected = {host.doc.addEntity(geo::LineSegment{{0, 0}, {4, 2}})};
    auto tool = started(host, ToolKind::Array);
    REQUIRE(tool->onKeyword(host, "R"));
    REQUIRE(tool->onNumber(host, 1, {}));
    REQUIRE(tool->onNumber(host, 3, {}));
    REQUIRE(tool->onNumber(host, 6, {}));
    CHECK(tool->isFinished());
    CHECK(geo::areClose(lineAt(host, 2).start, {0, 12}));
}

TEST_CASE("Polar array", "[tools][array]") {
    FakeHost host;
    host.selected = {host.doc.addEntity(geo::LineSegment{{10, 0}, {12, 0}})};
    auto tool = started(host, ToolKind::Array);
    REQUIRE(tool->onKeyword(host, "P"));
    tool->onPoint(host, {0, 0});

    SECTION("a full circle") {
        REQUIRE(tool->onNumber(host, 4, {}));
        tool->finish(host); // 360
        CHECK(tool->preview(host.doc, host.selected, {}).shapes.size() == 3);
        tool->finish(host); // turned
        REQUIRE(host.doc.entityCount() == 4);
        CHECK(geo::areClose(lineAt(host, 1).end, {0, 12}));
        CHECK(geo::areClose(lineAt(host, 3).end, {0, -12}));
    }
    SECTION("part of a circle ends at the angle, clockwise when negative") {
        REQUIRE(tool->onNumber(host, 3, {}));
        REQUIRE(tool->onNumber(host, -90, {}));
        REQUIRE(tool->onKeyword(host, "Y"));
        CHECK(geo::areClose(lineAt(host, 2).end, {0, -12}));
    }
    SECTION("items that keep their direction") {
        REQUIRE(tool->onNumber(host, 2, {}));
        tool->finish(host);
        REQUIRE(tool->onKeyword(host, "N"));
        CHECK(geo::areClose(lineAt(host, 1).start, {-12, 0}));
        CHECK(geo::areClose(lineAt(host, 1).end, {-10, 0}));
    }
}

TEST_CASE("Array refuses wrong and huge counts", "[tools][array]") {
    FakeHost host;
    host.selected = {host.doc.addEntity(geo::LineSegment{{0, 0}, {4, 2}})};
    auto tool = started(host, ToolKind::Array);
    REQUIRE(tool->onKeyword(host, "R"));
    REQUIRE(tool->onNumber(host, 2.5, {}));
    CHECK(host.prompts.back().contains("liczbę kolumn"));
    REQUIRE(tool->onNumber(host, 100000, {}));
    REQUIRE(tool->onNumber(host, 100000, {}));
    CHECK(host.prompts.back().contains("liczbę kolumn")); // from the start
    CHECK(host.doc.entityCount() == 1);
}

TEST_CASE("Copy, cut and paste", "[tools][clipboard]") {
    FakeHost host;
    host.selected = {host.doc.addEntity(geo::LineSegment{{10, 20}, {30, 40}})};

    SECTION("copy takes the lower left corner as base") {
        started(host, ToolKind::CopyClip);
        CHECK(geo::areClose(host.toolSettings.pastedBase, {10, 20}));
        auto paste = started(host, ToolKind::Paste);
        CHECK(paste->preview(host.doc, {}, {0, 0}).shapes.size() == 1);
        paste->onPoint(host, {0, 0});
        CHECK(paste->isFinished());
        REQUIRE(host.doc.entityCount() == 2);
        CHECK(geo::areClose(lineAt(host, 1).end, {20, 20}));
    }
    SECTION("cut removes the objects; the clipboard keeps them after undo") {
        started(host, ToolKind::CutClip);
        CHECK(host.doc.entityCount() == 0);
        CHECK(host.selected.empty());
        host.undo.undo(host.doc);
        CHECK(host.doc.entityCount() == 1);
        CHECK(host.toolSettings.pasted->entityCount() == 1);
    }
    SECTION("with a base point") {
        auto copy = started(host, ToolKind::CopyBase);
        CHECK_FALSE(copy->isFinished());
        copy->onPoint(host, {30, 40});
        CHECK(copy->isFinished());
        CHECK(geo::areClose(host.toolSettings.pastedBase, {30, 40}));
    }
}

TEST_CASE("Paste says when the clipboard is empty", "[tools][clipboard]") {
    FakeHost host;
    CHECK(started(host, ToolKind::Paste)->isFinished());
    CHECK(host.prompts.back().contains("nie ma obiektów"));
}

TEST_CASE("Previews show the dimensions and hatches that follow", "[tools][preview]") {
    FakeHost host;
    const auto wall = host.doc.addEntity(geo::LineSegment{{0, 0}, {100, 0}});
    geo::Dimension d;
    d.second = {100, 0};
    d.linePoint = {50, 20};
    const auto id = host.doc.addEntity(d);
    host.doc.setLinks(id, model::linksOf(host.doc, *host.doc.findEntity(id)));
    REQUIRE(host.doc.findEntity(id)->links);
    const auto measured = [](const ToolPreview& preview) {
        std::vector<double> out;
        for (const auto& shape : preview.shapes) {
            if (const auto* dimension = std::get_if<geo::Dimension>(&shape.geometry)) {
                CHECK(shape.style == PreviewStyle::Ghost);
                out.push_back(dimension->value());
            }
        }
        return out;
    };

    host.selected = {wall};
    const auto scale = makeTool(ToolKind::Scale);
    scale->start(host);
    scale->onPoint(host, {0, 0});
    const auto scaled = measured(scale->preview(host.doc, host.selected, {100, 0})); // twice as long
    REQUIRE(scaled.size() == 1);
    CHECK(geo::isClose(scaled[0], 200.0));

    const auto copy = makeTool(ToolKind::Copy);
    copy->start(host);
    copy->onPoint(host, {0, 0});
    CHECK(measured(copy->preview(host.doc, host.selected, {0, 50})).empty()); // the original stays

    const auto stretch = makeTool(ToolKind::Stretch);
    stretch->start(host);
    for (const auto p : {geo::Vec2{90, -5}, geo::Vec2{110, 5}, geo::Vec2{0, 0}}) {
        stretch->onPoint(host, p);
    }
    const auto stretched = measured(stretch->preview(host.doc, {}, {30, 0}));
    REQUIRE(stretched.size() == 1); // once, also when it is in the window itself
    CHECK(geo::isClose(stretched[0], 130.0));
}
