// Frames, transparency, leaders with many arrows and viewports of any shape in both formats.

#include <pongocad/core/geometry/Leader.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Layout.hpp>
#include <pongocad/core/model/RasterImage.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>

namespace dxf = pongocad::io::dxf;
namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace native = pongocad::io::native;

namespace {

model::Document drawing() {
    model::Document doc;
    doc.setImageSettings({model::FrameMode::Hidden, model::FrameMode::Printed, true});
    model::RasterImage image;
    image.file = "plan.png";
    image.pixelsWide = image.pixelsHigh = 100;
    image.u = {10, 0};
    image.v = {0, 10};
    image.transparent = false;
    doc.addEntity(image);
    image.position = {50, 0};
    image.transparent = true;
    doc.addEntity(image);
    geo::Leader leader;
    leader.points = {{0, 0}, {50, 30}};
    leader.branches = {{{0, 60}, {30, 40}}, {{20, 90}}};
    leader.text = "Valve";
    doc.addEntity(leader);
    leader.branches.clear();
    leader.points = {{200, 0}, {250, 30}};
    doc.addEntity(leader);
    leader.text.clear();
    leader.points = {{200, 60}, {250, 30}}; // meets the one before, but is on its own
    doc.addEntity(leader);
    doc.setLayouts({doc.makeLayout()});
    doc.setCurrentSpace(doc.layouts().front().id);
    const model::SheetView whole{{150, 100}, 200, 100, {5000, 4000}, 0.02};
    doc.addEntity(whole);
    doc.addEntity(whole.clippedTo({{100, 60}, {200, 60}, {200, 140}}));
    doc.addEntity(geo::Polyline::makeRectangle({10, 10}, {20, 20}));
    return doc;
}

template <typename Kind>
std::vector<Kind> all(const model::Document& doc) {
    std::vector<Kind> out;
    for (const auto& entity : doc.entities()) {
        if (const auto* own = std::get_if<Kind>(&entity.geometry)) {
            out.push_back(*own);
        }
    }
    return out;
}

void check(const model::Document& doc) {
    CHECK(doc.imageSettings() == model::ImageSettings{model::FrameMode::Hidden, model::FrameMode::Printed, true});
    const auto images = all<model::RasterImage>(doc);
    REQUIRE(images.size() == 2);
    CHECK_FALSE(images[0].transparent);
    CHECK(images[1].transparent);

    const auto leaders = all<geo::Leader>(doc);
    REQUIRE(leaders.size() == 3);
    CHECK(leaders[0].text == "Valve");
    REQUIRE(leaders[0].branches.size() == 2);
    REQUIRE(leaders[0].branches[0].size() == 2);
    CHECK(geo::areClose(leaders[0].branches[0][1], {30, 40}));
    CHECK(geo::areClose(leaders[0].branches[1][0], {20, 90}));
    CHECK(geo::areClose(leaders[0].points.back(), {50, 30}, 1e-6));
    CHECK(leaders[1].branches.empty());
    CHECK(leaders[2].text.empty());

    const auto views = all<model::SheetView>(doc);
    REQUIRE(views.size() == 2);
    CHECK_FALSE(views[0].isClipped());
    REQUIRE(views[1].clip.size() == 3);
    CHECK(geo::isClose(views[1].width, 100));
    CHECK(geo::areClose(views[1].toModel(views[1].center), {5000, 4000}, 1e-6));
    CHECK(views[1].contains(views[1].center + geo::Vec2{40, -30}));
    CHECK_FALSE(views[1].contains(views[1].center + geo::Vec2{-40, 30}));
    CHECK(all<geo::Polyline>(doc).size() == 1); // the outline is not an object
}

} // namespace

TEST_CASE("Frames, arrows and clipped viewports survive a .pongo file", "[io][native][image][leader][viewport]") {
    const auto bytes = native::serialize(drawing());
    CHECK(bytes.contains("\"schema_version\": 58"));
    const auto doc = native::deserialize(bytes);
    REQUIRE(doc);
    check(*doc);
    CHECK(native::serialize(*doc) == bytes);
}

TEST_CASE("Frames, arrows and clipped viewports survive a DXF file", "[io][dxf][image][leader][viewport]") {
    const auto path = std::filesystem::temp_directory_path() / "pongocad_frames_test.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(drawing(), path));
    const auto result = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(result);
    CHECK(result->report.skippedEntities == 0);
    check(result->document);
}

TEST_CASE("A clip of a viewport that crosses itself is refused", "[io][native][viewport]") {
    model::Document doc;
    doc.setLayouts({doc.makeLayout()});
    doc.setCurrentSpace(doc.layouts().front().id);
    model::SheetView view{{0, 0}, 10, 10, {0, 0}, 1.0};
    view.clip = {{-5, -5}, {5, 5}, {5, -5}, {-5, 5}};
    doc.addEntity(view);
    CHECK_FALSE(native::deserialize(native::serialize(doc)));
}
