// Wipeouts in DXF and .pongo files.

#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace dxf = pongocad::io::dxf;
namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace native = pongocad::io::native;

namespace {

/// A plain hatch, a line and a wipeout over it, then a hatch again.
model::Document drawing() {
    model::Document doc;
    const auto layer = doc.addLayer("Opisy", model::ColorRgb{255, 0, 0});
    geo::Hatch plain;
    plain.loops = {geo::Polyline::makeRectangle({0, 0}, {5, 5})};
    geo::Hatch cover;
    cover.cover = true;
    cover.loops = {geo::Polyline{{{{10, 20}}, {{50, 20}}, {{30, 35}}}, true}};
    doc.addEntity(plain);
    doc.addEntity(geo::LineSegment{{0, 25}, {60, 25}});
    doc.addEntity(cover, layer);
    doc.addEntity(plain);
    return doc;
}

std::string contentOf(const std::filesystem::path& path) {
    std::ifstream in{path, std::ios::binary};
    return {std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
}

void checkCover(const model::Document& doc) {
    int covers = 0;
    int plain = 0;
    for (const auto& entity : doc.entities()) {
        const auto* hatch = std::get_if<geo::Hatch>(&entity.geometry);
        if (hatch == nullptr) {
            continue;
        }
        ++(hatch->cover ? covers : plain);
        if (hatch->cover) {
            REQUIRE(hatch->loops.size() == 1);
            REQUIRE(hatch->loops[0].vertices.size() == 3);
            CHECK(geo::areClose(hatch->loops[0].vertices[0].position, {10, 20}, 1e-6));
            CHECK(geo::areClose(hatch->loops[0].vertices[2].position, {30, 35}, 1e-6));
            CHECK(doc.findLayer(entity.layerId)->name == "Opisy");
        }
    }
    CHECK(covers == 1);
    CHECK(plain == 2);
}

} // namespace

TEST_CASE("DXF: wipeouts go out as such and come back", "[io][dxf][wipeout]") {
    const auto path = std::filesystem::temp_directory_path() / "pongocad_test_wipeout.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(drawing(), path));
    const auto content = contentOf(path);
    CHECK(content.contains("AcDbWipeout"));
    const auto result = dxf::makeDxfReader()->readFile(path);
    std::error_code ec;
    std::filesystem::remove(path, ec);
    REQUIRE(result);
    CHECK(result->report.skippedEntities == 0);
    checkCover(result->document);
}

TEST_CASE("Wipeouts are kept in .pongo files", "[io][native][wipeout]") {
    const auto bytes = native::serialize(drawing());
    CHECK(bytes.contains("\"schema_version\": 55"));
    const auto loaded = native::deserialize(bytes);
    REQUIRE(loaded);
    checkCover(*loaded);
}
