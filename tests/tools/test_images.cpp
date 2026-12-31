// Pictures: what can be done with them, FITIMAGE and IMAGECLIP.

#include "fake_host.hpp"

#include <pongocad/core/commands/Images.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/DrawOrder.hpp>
#include <pongocad/tools/EntityProperties.hpp>

#include <algorithm>

using namespace pongocad::test;

namespace {

/// 200 by 100 pixels, 20 units wide, its corner at 10,10.
model::RasterImage scan() {
    model::RasterImage image;
    image.file = "C:/mapy/skan.png";
    image.pixelsWide = 200;
    image.pixelsHigh = 100;
    image.position = {10.0, 10.0};
    image.u = {20.0, 0.0};
    image.v = {0.0, 10.0};
    return image;
}

const model::RasterImage& shown(const FakeHost& host) {
    const auto at = std::ranges::find_if(host.doc.entities(), [](const auto& e) { return std::holds_alternative<model::RasterImage>(e.geometry); });
    REQUIRE(at != host.doc.entities().end());
    return std::get<model::RasterImage>(at->geometry);
}

void attach(FakeHost& host, bool locked = false) {
    host.execute(pongocad::core::commands::attachImage(host.doc, scan(), locked));
}

} // namespace

TEST_CASE("Picture is moved, turned, scaled and mirrored exactly", "[images]") {
    const model::EntityGeometry image = scan();
    const auto corner = [](const model::EntityGeometry& g) { return std::get<model::RasterImage>(g).toDrawing({1.0, 1.0}); };
    CHECK(geo::areClose(corner(model::translateGeometry(image, {5.0, -5.0})), {35.0, 15.0}));
    CHECK(geo::areClose(corner(model::rotateGeometry(image, {10.0, 10.0}, geo::Angle::fromDegrees(90.0))), {0.0, 30.0}));
    CHECK(geo::areClose(corner(model::scaleGeometry(image, {10.0, 10.0}, 3.0)), {70.0, 40.0}));
    CHECK(geo::areClose(corner(model::mirrorGeometry(image, {0.0, 0.0}, {0.0, 1.0})), {-30.0, 20.0}));
    CHECK_FALSE(model::offsetGeometry(image, 1.0, {0.0, 0.0}));
}

TEST_CASE("Picture is picked by its frame and lies under everything", "[images]") {
    const model::EntityGeometry image = scan();
    model::Entity entity;
    entity.geometry = image;
    CHECK(entity.distanceToPoint({20.0, 15.0}) > 4.0);
    CHECK(entity.distanceToPoint({20.0, 10.0}) < 1e-9);
    CHECK_FALSE(model::doesGeometryCrossOrInsideBox(image, {{15.0, 12.0}, {16.0, 13.0}}));
    CHECK(model::doesGeometryCrossOrInsideBox(image, {{5.0, 12.0}, {16.0, 13.0}}));

    model::Document document;
    document.addEntity(geo::LineSegment{{0.0, 0.0}, {50.0, 50.0}});
    document.addEntity(image);
    CHECK(std::holds_alternative<model::RasterImage>(model::entitiesInDrawOrder(document).front()->geometry));
}

TEST_CASE("Grips of a picture change its size, those of a clip what is seen", "[images]") {
    auto image = scan();
    auto larger = image.withGripMoved(2, {50.0, 30.0});
    CHECK(geo::areClose(larger.position, {10.0, 10.0}));
    CHECK(geo::areClose(larger.u, {40.0, 0.0}));
    image.clip.outline = {{0.0, 0.0}, {0.5, 0.0}, {0.5, 0.5}};
    const auto clipped = image.withGripMoved(1, {30.0, 10.0});
    CHECK(geo::areClose(clipped.u, image.u));
    CHECK(geo::areClose(clipped.clip.outline[1], {1.0, 0.0}));
    CHECK(geo::areClose(image.withGripMoved(1, {10.0, 10.0}).clip.outline[1], {0.5, 0.0})); // would leave no outline
}

TEST_CASE("Picture in a stretched and turned block", "[images]") {
    model::Entity part;
    part.geometry = scan();
    const auto block = model::makeBlock("SKAN", {10.0, 10.0}, {part});
    model::Entity whole;
    whole.geometry = model::Insert{block, {100.0, 0.0}, 2.0, 3.0, geo::Angle::fromDegrees(90.0)};
    const auto parts = model::partsOf(whole);
    REQUIRE(parts.size() == 1);
    const auto& image = geometryOf<model::RasterImage>(parts.front());
    CHECK(geo::areClose(image.position, {100.0, 0.0}));
    CHECK(geo::areClose(image.u, {0.0, 40.0}));
    CHECK(geo::areClose(image.v, {-30.0, 0.0}));
}

TEST_CASE("Two known points put the picture in its place", "[images][tools]") {
    FakeHost host;
    attach(host, true);
    CHECK(host.doc.findLayer(host.doc.entities().front().layerId)->locked);
    auto tool = started(ToolKind::AlignImage, host);
    tool->onPoint(host, {10.0, 10.0}); // the lower left corner
    CHECK(tool->preview(host.doc, {}, {500.0, 600.0}).shapes.size() == 2);
    tool->onPoint(host, {1000.0, 2000.0});
    tool->onPoint(host, {10.0, 10.0}); // the same one again
    CHECK_FALSE(tool->isFinished());
    tool->onPoint(host, {30.0, 10.0}); // the lower right one
    CHECK(tool->preview(host.doc, {}, {1000.0, 2100.0}).shapes.size() == 3);
    tool->onPoint(host, {1000.0, 2100.0});
    REQUIRE(tool->isFinished());
    CHECK(geo::areClose(shown(host).position, {1000.0, 2000.0}));
    CHECK(geo::areClose(shown(host).u, {0.0, 100.0}));
    CHECK(geo::areClose(shown(host).v, {-50.0, 0.0}));
    CHECK(host.prompts.back().contains("skala 5"));
    host.undoLast();
    CHECK(geo::areClose(shown(host).u, {20.0, 0.0}));

    tool = started(ToolKind::AlignImage, host); // one point only moves it
    tool->onPoint(host, {10.0, 10.0});
    tool->onPoint(host, {0.0, 0.0});
    tool->finish(host);
    CHECK(geo::areClose(shown(host).position, {0.0, 0.0}));
    CHECK(geo::areClose(shown(host).u, {20.0, 0.0}));
}

TEST_CASE("The frame of a picture goes with the cursor until its place is given", "[images][tools]") {
    FakeHost host;
    model::RasterImage image;
    image.u = {20.0, 0.0};
    image.v = {0.0, 10.0};
    host.settings().pickImage = image;
    auto tool = started(ToolKind::PickPoint, host);
    const auto preview = tool->preview(host.doc, {}, {500.0, 600.0});
    REQUIRE(preview.shapes.size() == 1);
    CHECK(geo::areClose(std::get<model::RasterImage>(preview.shapes.front().geometry).position, {500.0, 600.0}));
    CHECK(started(ToolKind::PickPoint, host)->preview(host.doc, {}, {}).shapes.empty()); // not for the next question
}

TEST_CASE("Fitting needs a picture", "[images][tools]") {
    FakeHost host;
    CHECK(started(ToolKind::AlignImage, host)->isFinished());
}

TEST_CASE("Picture is clipped, also by the command for underlays", "[images][tools]") {
    for (const auto kind : {ToolKind::ClipImage, ToolKind::ClipInsert}) {
        FakeHost host;
        attach(host, true);
        auto tool = started(kind, host);
        tool->onPoint(host, {15.0, 12.0});
        tool->onPoint(host, {20.0, 15.0});
        REQUIRE(tool->isFinished());
        CHECK(shown(host).isClipped());
        CHECK(geo::areClose(shown(host).clip.outline.front(), {0.25, 0.2}));
        CHECK(geo::areClose(shown(host).boundingBox().max, {20.0, 15.0}));
        CHECK(started(kind, host)->onKeyword(host, "N"));
        CHECK(geo::areClose(shown(host).boundingBox().max, {30.0, 20.0}));
        CHECK(started(kind, host)->onKeyword(host, "D"));
        CHECK_FALSE(shown(host).clip.isSet());
    }
}

TEST_CASE("Another file keeps the width of the picture", "[images]") {
    FakeHost host;
    attach(host);
    model::Entity part;
    part.geometry = scan();
    REQUIRE(host.doc.defineBlock(model::makeBlock("SKAN", {}, {part})));
    host.doc.addEntity(model::Insert{host.doc.findBlock("SKAN"), {}, 1.0, 1.0, {}});
    namespace commands = pongocad::core::commands;
    const auto files = commands::imageFiles(host.doc);
    REQUIRE(files.size() == 1);
    CHECK(files.front().images == 1);
    CHECK(files.front().inBlocks == 1);
    CHECK_FALSE(commands::setImageFile(host.doc, scan().file, scan().file, {{0, {200, 100}}}));
    host.execute(commands::setImageFile(host.doc, scan().file, "C:/nowy.tif", {{0, {400, 400}}}));
    CHECK(shown(host).file == "C:/nowy.tif");
    CHECK(geo::areClose(shown(host).v, {0.0, 20.0}));
    CHECK(std::get<model::RasterImage>(host.doc.findBlock("SKAN")->entities.front().geometry).pixelsWide == 400);
    host.undoLast();
    CHECK(shown(host).pixelsHigh == 100);
    host.execute(commands::detachImage(host.doc, scan().file));
    CHECK(commands::imageFiles(host.doc).front().images == 0);
}

TEST_CASE("Pages of one PDF have their own sizes and names", "[images][pdf]") {
    FakeHost host;
    auto page = scan();
    page.file = "C:/plan.pdf";
    for (const int number : {1, 3}) {
        page.page = number;
        host.doc.addEntity(page);
    }
    namespace commands = pongocad::core::commands;
    const auto files = commands::imageFiles(host.doc);
    REQUIRE(files.size() == 1);
    CHECK(files.front().pages == std::set{1, 3});
    host.execute(commands::setImageFile(host.doc, page.file, page.file, {{1, {200, 100}}, {3, {100, 100}}}));
    CHECK(geo::areClose(std::get<model::RasterImage>(host.doc.entities().front().geometry).v, {0.0, 10.0}));
    CHECK(geo::areClose(std::get<model::RasterImage>(host.doc.entities().back().geometry).v, {0.0, 20.0}));

    const std::vector ids{host.doc.entities().back().id};
    const auto sheet = describeSelection(host.doc, ids);
    CHECK(sheet.title == "Podkład PDF");
    const auto row = std::ranges::find(sheet.rows, "page", &PropertyRow::key);
    REQUIRE(row != sheet.rows.end());
    CHECK(row->value == PropertyValue{std::string{"3"}});
}

TEST_CASE("Properties of a picture", "[images][properties]") {
    FakeHost host;
    attach(host);
    const std::vector ids{host.doc.entities().front().id};
    const auto set = [&](const char* key, double value) {
        auto change = makePropertyChange(host.doc, ids, key, value);
        if (change) {
            host.execute(std::move(change));
            return true;
        }
        return false;
    };
    CHECK(set("width", 40.0));
    CHECK(geo::areClose(shown(host).v, {0.0, 20.0}));
    CHECK(set("rotation", 90.0));
    CHECK(geo::areClose(shown(host).u, {0.0, 40.0}));
    CHECK(set("fade", 60.0));
    CHECK(shown(host).fade == 60);
    CHECK_FALSE(set("fade", 101.0));
    CHECK_FALSE(set("width", 0.0));
}
