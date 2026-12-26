// Pictures in both formats of files.

#include "document_compare.hpp"

#include <pongocad/core/model/Block.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace pongocad;
namespace geo = core::geometry;
namespace model = core::model;
namespace fs = std::filesystem;

namespace {

struct Folder {
    fs::path path{fs::temp_directory_path() / "pongocad_test_images"};

    Folder() {
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~Folder() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

std::string plain(const fs::path& path) {
    const auto text = path.generic_u8string();
    return {text.begin(), text.end()};
}

void touch(const fs::path& file) {
    fs::create_directories(file.parent_path());
    std::ofstream{file} << "x";
}

std::string contents(const fs::path& file) {
    std::ifstream in{file, std::ios::binary};
    return {std::istreambuf_iterator<char>{in}, {}};
}

model::RasterImage scan(const fs::path& file) {
    model::RasterImage image;
    image.file = plain(file);
    image.pixelsWide = 200;
    image.pixelsHigh = 100;
    image.position = {7'512'340.25, 5'763'210.5};
    image.u = geo::Vec2::fromPolar(40.0, geo::Angle::fromDegrees(30.0));
    image.v = image.u.perpCcw() * 0.5;
    image.brightness = 60;
    image.contrast = 45;
    image.fade = 30;
    return image;
}

/// A whole one, a clipped one, one with the clip off, one in a block, one of another file of that name.
model::Document drawing(const fs::path& folder) {
    model::Document out;
    auto image = scan(folder / u8"mapy żółte" / "skan.png");
    out.addEntity(image);
    image.clip.outline = {{0.1, 0.1}, {0.9, 0.2}, {0.4, 0.75}};
    out.addEntity(image, out.addLayer("SKANY", {255, 0, 0, false}));
    model::Entity part;
    part.geometry = image;
    REQUIRE(out.defineBlock(model::makeBlock("MAPA", {}, {part})));
    out.addEntity(model::Insert{out.findBlock("MAPA"), {5.0, 5.0}, 2.0, 2.0, {}});
    image.clip.on = false;
    image.file = plain(folder / "skan.png");
    out.addEntity(image);
    return out;
}

/// Without the rest: DXF has the objects in the order of drawing, and pictures lie at the bottom.
std::vector<model::RasterImage> images(const model::Document& document) {
    std::vector<model::RasterImage> out;
    for (const auto& entity : document.entities()) {
        if (const auto* image = std::get_if<model::RasterImage>(&entity.geometry)) {
            out.push_back(*image);
        }
    }
    return out;
}

void checkSame(const model::Document& a, const model::Document& b, double eps) {
    REQUIRE(a.entities().size() == b.entities().size());
    const auto expected = images(a);
    const auto got = images(b);
    REQUIRE(expected.size() == got.size());
    for (std::size_t i = 0; i < got.size(); ++i) {
        CHECK(expected[i].file == got[i].file);
        CHECK(test::sameGeometry(expected[i], got[i], eps));
    }
    const auto block = b.findBlock("MAPA");
    REQUIRE(block);
    const auto& inBlock = std::get<model::RasterImage>(block->entities.front().geometry);
    CHECK(test::sameGeometry(a.findBlock("MAPA")->entities.front().geometry, inBlock, eps));
}

} // namespace

TEST_CASE("Native file keeps pictures and finds them after a move", "[io][native][images]") {
    const Folder folder;
    const auto original = drawing(folder.path / "a");
    touch(folder.path / "a" / u8"mapy żółte" / "skan.png");
    touch(folder.path / "a" / "skan.png");
    REQUIRE(io::native::saveFile(original, folder.path / "a" / "plan.pongo"));
    const auto text = io::native::serialize(original, folder.path / "a");
    CHECK(text.contains("\"schema_version\": 33"));
    const auto loaded = io::native::loadFile(folder.path / "a" / "plan.pongo");
    REQUIRE(loaded);
    checkSame(original, *loaded, 0.0);

    fs::rename(folder.path / "a", folder.path / "b");
    const auto moved = io::native::loadFile(folder.path / "b" / "plan.pongo");
    REQUIRE(moved);
    CHECK(std::get<model::RasterImage>(moved->entities().front().geometry).file == plain(folder.path / "b" / u8"mapy żółte" / "skan.png"));
}

TEST_CASE("Native file with a broken picture is refused", "[io][native][images]") {
    model::Document document;
    document.addEntity(scan("C:/skan.png"));
    auto text = io::native::serialize(document, {});
    const auto at = text.find("\"pixels_wide\": 200");
    REQUIRE(at != std::string::npos);
    text.replace(at, 18, "\"pixels_wide\": 0");
    CHECK_FALSE(io::native::deserialize(text));
}

TEST_CASE("DXF keeps the clip of an insert that begins a block", "[io][dxf][images][clip]") {
    const Folder folder;
    model::Document original;
    model::Entity line;
    line.geometry = geo::LineSegment{{0.0, 0.0}, {10.0, 0.0}};
    REQUIRE(original.defineBlock(model::makeBlock("A", {}, {line})));
    model::Insert insert{original.findBlock("A"), {}, 1.0, 1.0, {}};
    insert.clip.outline = {{1.0, -1.0}, {5.0, -1.0}, {5.0, 1.0}};
    model::Entity inner;
    inner.geometry = insert;
    REQUIRE(original.defineBlock(model::makeBlock("B", {}, {inner})));
    original.addEntity(model::Insert{original.findBlock("B"), {}, 1.0, 1.0, {}});
    REQUIRE(io::dxf::makeDxfWriter()->writeFile(original, folder.path / "b.dxf"));
    const auto loaded = io::dxf::makeDxfReader()->readFile(folder.path / "b.dxf");
    REQUIRE(loaded);
    CHECK(std::get<model::Insert>(loaded->document.findBlock("B")->entities.front().geometry).clip.outline.size() == 3);
}

TEST_CASE("DXF keeps pictures with their clips", "[io][dxf][images]") {
    const Folder folder;
    const auto original = drawing(folder.path);
    touch(folder.path / u8"mapy żółte" / "skan.png");
    touch(folder.path / "skan.png");
    const auto file = folder.path / "plan.dxf";
    REQUIRE(io::dxf::makeDxfWriter()->writeFile(original, file));
    const auto text = contents(file);
    CHECK(text.contains("skan_2")); // two files of one name in the dictionary
    const auto loaded = io::dxf::makeDxfReader()->readFile(file);
    REQUIRE(loaded);
    CHECK(loaded->report.skippedEntities == 0);
    checkSame(original, loaded->document, 1e-8);

    // Sent alone with its pictures it finds them beside itself.
    fs::create_directories(folder.path / "c");
    fs::rename(file, folder.path / "c" / "plan.dxf");
    fs::rename(folder.path / "skan.png", folder.path / "c" / "skan.png");
    const auto moved = io::dxf::makeDxfReader()->readFile(folder.path / "c" / "plan.dxf");
    REQUIRE(moved);
    CHECK(images(moved->document).back().file == plain(folder.path / "c" / "skan.png"));
}
