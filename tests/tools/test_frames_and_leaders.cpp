// VPCLIP, IMAGEFRAME, XCLIPFRAME, IMAGEQUALITY, TRANSPARENCY and leaders with many arrows.

#include "fake_host.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Layout.hpp>
#include <pongocad/core/model/RasterImage.hpp>

#include <array>

using namespace pongocad::test;

namespace {

geo::Leader leaderOf(const FakeHost& host, model::EntityId id) {
    return geometryOf<geo::Leader>(*host.doc.findEntity(id));
}

model::EntityId addLeader(FakeHost& host, std::vector<geo::Vec2> points, const char* text) {
    geo::Leader leader;
    leader.points = std::move(points);
    leader.text = text;
    return host.doc.addEntity(leader);
}

/// The current sheet with a viewport from (50, 50) to (250, 150) at 1:50.
model::EntityId sheetWithView(FakeHost& host) {
    host.doc.setLayouts({host.doc.makeLayout()});
    host.doc.setCurrentSpace(host.doc.layouts().front().id);
    return host.doc.addEntity(model::SheetView{{150, 100}, 200, 100, {5000, 4000}, 0.02});
}

model::SheetView viewOf(const FakeHost& host, model::EntityId id) {
    return geometryOf<model::SheetView>(*host.doc.findEntity(id));
}

} // namespace

TEST_CASE("Arrows are added to a leader and removed from it", "[tools][modify][leader]") {
    FakeHost host;
    const auto id = addLeader(host, {{0, 0}, {50, 30}}, "Zawór");
    host.selected = {id};
    {
        const auto tool = started(ToolKind::AddLeaderLine, host);
        tool->onPoint(host, {0, 60});
        tool->onPoint(host, {20, 90});
        tool->finish(host);
        CHECK(tool->isFinished());
    }
    REQUIRE(leaderOf(host, id).branches.size() == 2);
    const auto parts = leaderOf(host, id).parts();
    CHECK(parts.arrows.size() == 3);
    CHECK(geo::areClose(leaderOf(host, id).lines()[1].back(), {50, 30}));

    // The grips of the added arrows follow those of the first line.
    const auto moved = leaderOf(host, id).withGripMoved(2, {5, 65});
    CHECK(geo::areClose(moved.branches[0][0], {5, 65}));
    CHECK(geo::areClose(moved.points[1], {50, 30}));

    host.selected = {id};
    const auto tool = started(ToolKind::RemoveLeaderLine, host);
    tool->onPoint(host, {1, 1}); // the first line: another takes its place
    REQUIRE(leaderOf(host, id).branches.size() == 1);
    CHECK(geo::areClose(leaderOf(host, id).points.back(), {50, 30}));
    tool->onPoint(host, {20, 88});
    CHECK(leaderOf(host, id).branches.empty());
    CHECK(geo::areClose(leaderOf(host, id).points.front(), {0, 60}));
    tool->onPoint(host, {0, 60}); // the last one stays
    CHECK(leaderOf(host, id).points.size() == 2);
    host.undoLast();
    CHECK(leaderOf(host, id).branches.size() == 1);
}

TEST_CASE("The text of a leader stays on its side when the first line is removed", "[geometry][leader]") {
    geo::Leader leader;
    leader.points = {{0, 0}, {50, 0}};
    leader.branches = {{{100, 10}}, {{0, 20}}};
    leader.text = "A";
    auto lines = leader.lines();
    lines.erase(lines.begin());
    const auto left = leader.withLines(std::move(lines));
    CHECK(geo::areClose(left.points.front(), {0, 20}));
    CHECK(geo::areClose(left.landingEnd(), leader.landingEnd()));
}

TEST_CASE("MLEADERCOLLECT makes one leader of many", "[tools][modify][leader]") {
    FakeHost host;
    const auto a = addLeader(host, {{0, 0}, {20, 10}, {50, 30}}, "Kran");
    const auto b = addLeader(host, {{0, 100}, {50, 130}}, "Pompa");
    const auto c = addLeader(host, {{0, 50}, {50, 80}}, "Kran");
    host.selected = {a, b, c};
    const auto tool = started(ToolKind::CollectLeaders, host);
    tool->onPoint(host, {100, 60});
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entities().size() == 1);
    const auto whole = geometryOf<geo::Leader>(host.doc.entities().front());
    CHECK(whole.text == "Pompa\nKran"); // from the top, the same one once
    CHECK(whole.lines().size() == 3);
    for (const auto& line : whole.lines()) {
        CHECK(line.size() == 2);
        CHECK(geo::areClose(line.back(), {100, 60}));
    }
    host.undoLast();
    CHECK(host.doc.entities().size() == 3);
}

TEST_CASE("VPCLIP gives a viewport the shape of a polygon and takes it back", "[tools][layout][viewport]") {
    FakeHost host;
    const auto id = sheetWithView(host);
    const auto before = viewOf(host, id);
    host.selected = {id};
    {
        const auto tool = started(ToolKind::ClipView, host);
        REQUIRE(tool->onKeyword(host, "P"));
        for (const geo::Vec2 p : {geo::Vec2{100, 60}, {200, 60}, {200, 140}}) {
            tool->onPoint(host, p);
        }
        tool->finish(host);
    }
    const auto view = viewOf(host, id);
    REQUIRE(view.clip.size() == 3);
    CHECK(geo::areClose(view.center, {150, 100}));
    CHECK(geo::isClose(view.width, 100));
    CHECK(geo::isClose(view.height, 80));
    CHECK(geo::areClose(view.toModel({123, 77}), before.toModel({123, 77}), 1e-6)); // the model stays
    CHECK(view.contains({190, 70}));
    CHECK_FALSE(view.contains({110, 130}));

    // A corner reshapes the frame; the model stays again.
    const auto wider = view.withGripMoved(3, {240, 140});
    CHECK(geo::isClose(wider.width, 140));
    CHECK(geo::areClose(wider.toModel({123, 77}), before.toModel({123, 77}), 1e-6));

    host.selected = {id};
    const auto tool = started(ToolKind::ClipView, host);
    REQUIRE(tool->onKeyword(host, "D"));
    CHECK_FALSE(viewOf(host, id).isClipped());
    CHECK(geo::isClose(viewOf(host, id).width, 100));
}

TEST_CASE("VPCLIP takes a circle and turns with the sheet", "[tools][layout][viewport]") {
    FakeHost host;
    const auto id = sheetWithView(host);
    host.doc.addEntity(geo::Circle{{150, 100}, 40});
    host.selected = {id};
    const auto tool = started(ToolKind::ClipView, host);
    REQUIRE(tool->onKeyword(host, "O"));
    tool->onPoint(host, {190, 100});
    const auto view = viewOf(host, id);
    REQUIRE(view.clip.size() > 20);
    CHECK(geo::isClose(view.width, 80, 0.1));

    const auto shape = view.clippedTo({{100, 60}, {200, 60}, {200, 140}});
    const auto turned = std::get<model::SheetView>(model::rotateGeometry(shape, {0, 0}, geo::Angle::fromDegrees(90)));
    CHECK(geo::isClose(turned.width, 80));
    CHECK(geo::isClose(turned.height, 100));
    CHECK(turned.contains({-70, 190}));
    CHECK_FALSE(turned.contains({-130, 110}));
    const auto mirrored = std::get<model::SheetView>(model::mirrorGeometry(shape, {150, 0}, {150, 10}));
    CHECK(mirrored.contains({110, 70}));
    CHECK_FALSE(mirrored.contains({190, 130}));
    const auto larger = std::get<model::SheetView>(model::scaleGeometry(shape, {0, 0}, 2.0));
    CHECK(larger.contains({380, 140}));
    CHECK_FALSE(larger.contains({220, 260}));
}

TEST_CASE("VPCLIP needs a sheet", "[tools][layout][viewport]") {
    FakeHost host;
    CHECK(started(ToolKind::ClipView, host)->isFinished());
}

TEST_CASE("Frames and the quality of images are set for the whole drawing", "[tools][image]") {
    FakeHost host;
    CHECK(started(ToolKind::ImageFrames, host)->onKeyword(host, "H"));
    CHECK(host.doc.imageSettings().imageFrames == model::FrameMode::Hidden);
    CHECK(started(ToolKind::ReferenceFrames, host)->onNumber(host, 1.0, {}));
    CHECK(host.doc.imageSettings().clipFrames == model::FrameMode::Printed);
    CHECK_FALSE(started(ToolKind::ReferenceFrames, host)->onNumber(host, 3.0, {}));
    CHECK(started(ToolKind::ImageQuality, host)->onKeyword(host, "D"));
    CHECK(host.doc.imageSettings().draft);
    host.undoLast();
    CHECK_FALSE(host.doc.imageSettings().draft);
    CHECK(host.doc.imageSettings().clipFrames == model::FrameMode::Printed);
}

TEST_CASE("TRANSPARENCY changes only the selected images", "[tools][image]") {
    FakeHost host;
    model::RasterImage image;
    image.file = "a.png";
    image.pixelsWide = image.pixelsHigh = 10;
    image.u = {10, 0};
    image.v = {0, 10};
    const auto first = host.doc.addEntity(image);
    const auto second = host.doc.addEntity(image);
    host.selected = {first};
    CHECK(started(ToolKind::ImageTransparency, host)->onKeyword(host, "N"));
    CHECK_FALSE(geometryOf<model::RasterImage>(*host.doc.findEntity(first)).transparent);
    CHECK(geometryOf<model::RasterImage>(*host.doc.findEntity(second)).transparent);
}
