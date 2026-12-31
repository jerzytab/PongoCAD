// Regions in files saved by AutoCAD 2027, with the areas and lengths it gives:
// a plate with a hole (turned), two discs in one region (scaled) and half an
// ellipse cut by a spline (mirrored).

#include <pongocad/core/geometry/Region.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

namespace {

namespace dxf = pongocad::io::dxf;
namespace geo = pongocad::core::geometry;

std::filesystem::path sample(const char* version) {
    return std::filesystem::path{PONGOCAD_TEST_DATA} / (std::string{"autocad_regions_"} + version + ".dxf");
}

std::string contentOf(const std::filesystem::path& path) {
    std::ifstream in{path, std::ios::binary};
    return {std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
}

struct Written {
    std::filesystem::path path;
    Written(const std::string& name, const std::string& text)
        : path{std::filesystem::temp_directory_path() / ("pongocad_test_region_" + name)} {
        std::ofstream out{path, std::ios::binary};
        out << text;
    }
    ~Written() {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
    Written(const Written&) = delete;
    Written& operator=(const Written&) = delete;
};

} // namespace

TEST_CASE("DXF: regions saved by AutoCAD", "[io][dxf][region]") {
    struct Expected {
        double area;
        double perimeter;
        std::size_t loops;
    };
    constexpr std::array kExpected{
        Expected{5685.84073464, 382.83185307, 2}, Expected{6283.18530718, 376.99111843, 2}, Expected{28.97885495, 27.68937636, 1}
    };
    const auto* const version = GENERATE("2000", "2007", "2018");
    INFO(version);
    const auto result = dxf::makeDxfReader()->readFile(sample(version));
    REQUIRE(result);
    CHECK(result->report.skippedEntities == 0);
    const auto& entities = result->document.entities();
    REQUIRE(entities.size() == kExpected.size());
    for (std::size_t i = 0; i < kExpected.size(); ++i) {
        INFO("region " << i);
        const auto* region = std::get_if<geo::Region>(&entities[i].geometry);
        REQUIRE(region != nullptr);
        CHECK(region->loops.size() == kExpected[i].loops);
        CHECK(geo::isClose(region->area(), kExpected[i].area, 1e-5));
        CHECK(geo::isClose(region->perimeter(), kExpected[i].perimeter, 1e-5));
    }
    // The plate was turned by 30 degrees about the origin.
    const auto& plate = std::get<geo::Region>(entities[0].geometry);
    CHECK(geo::areClose(plate.centroid(), geo::Vec2{50, 30}.rotated(geo::Angle::fromDegrees(30)), 1e-6));
    // Mirrored about x = 300 it lies around x = 380.
    CHECK(std::get<geo::Region>(entities[2].geometry).contains({399, 0}));
}

TEST_CASE("DXF: regions go out as such and come back the same", "[io][dxf][region]") {
    geo::Polyline slot;
    slot.closed = true;
    slot.vertices = {{{0, 0}, 0.0}, {{40, 0}, 1.0}, {{40, 20}, 0.0}, {{0, 20}, 0.5}};
    const std::vector hole{geo::Polyline::makeRectangle({10, 5}, {20, 15})};
    const std::vector island{geo::Polyline::makeRectangle({12, 7}, {15, 10}), geo::Polyline::makeRectangle({100, 0}, {110, 10})};
    auto region = geo::combined(std::vector{slot}, hole, geo::RegionOperation::Subtract);
    region = geo::combined(region.loops, island, geo::RegionOperation::Union);
    // Holes and outlines the other way round. AutoCAD 2027 finds the same areas.
    const auto mirrored = pongocad::core::model::mirrorGeometry(region, {0, 0}, {0, 1});
    CHECK(geo::isClose(region.area(), 1035.96951049, 1e-7));

    pongocad::core::model::Document doc;
    doc.addEntity(slot); // stays a polyline
    doc.addEntity(region);
    doc.addEntity(mirrored);
    const Written file{"out.dxf", {}};
    const auto written = dxf::makeDxfWriter()->writeFile(doc, file.path);
    INFO((written ? std::string{} : written.error().message));
    REQUIRE(written);
    CHECK(contentOf(file.path).find("AcDbModelerGeometry") != std::string::npos);
    const auto back = dxf::makeDxfReader()->readFile(file.path);
    REQUIRE(back);
    REQUIRE(back->document.entityCount() == 3);
    CHECK(std::holds_alternative<geo::Polyline>(back->document.entities()[0].geometry));
    for (const std::size_t i : {1U, 2U}) {
        const auto& read = std::get<geo::Region>(back->document.entities()[i].geometry);
        CHECK(read.loops.size() == 4);
        CHECK(geo::isClose(read.area(), region.area(), 1e-7));
        CHECK(geo::isClose(read.perimeter(), region.perimeter(), 1e-7));
    }
}

TEST_CASE("DXF: damaged regions are skipped", "[io][dxf][region]") {
    std::mt19937 random{3};
    for (const auto* version : {"2000", "2007", "2018"}) {
        const auto whole = contentOf(sample(version));
        const auto from = whole.find("AcDbModelerGeometry");
        REQUIRE(from != std::string::npos);
        for (int i = 0; i < 60; ++i) {
            auto text = whole;
            for (int k = 0; k < 1 + i / 4; ++k) {
                const auto at = from + random() % (text.size() - from - 20);
                if (text[at] != '\n' && text[at] != '\r') {
                    text[at] = "0123456789ABCDEFlnr{"[random() % 20];
                }
            }
            const Written file{"damaged.dxf", text};
            const auto result = dxf::makeDxfReader()->readFile(file.path); // must not crash
            if (result) {
                CHECK(result->document.entityCount() <= 3);
            }
        }
    }
}

TEST_CASE("DXF: an ellipse with impossible proportions does not hang the program", "[io][dxf][region]") {
    auto text = contentOf(sample("2018"));
    const std::string ratio{"06000000000000F03F0B0B110D06636F656467650C"}; // 1.0 at the end of an ellipse
    const auto at = text.find(ratio);
    REQUIRE(at != std::string::npos);
    text.replace(at, 18, "06000000000000F06F"); // 1e231
    const Written file{"proportions.dxf", text};
    const auto begun = std::chrono::steady_clock::now();
    const auto result = dxf::makeDxfReader()->readFile(file.path);
    CHECK(std::chrono::steady_clock::now() - begun < std::chrono::seconds{10});
    REQUIRE(result);
    CHECK(result->document.entities().size() == 2); // without that one
    CHECK(result->report.skippedEntities == 1);
    CHECK(result->report.skippedByType.contains("REGION"));
}

TEST_CASE("DXF: objects of a kind that is not known are told", "[io][dxf][region]") {
    pongocad::core::model::Document doc;
    doc.addEntity(geo::Circle{{1, 2}, 3});
    const Written file{"solid.dxf", {}};
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, file.path));
    auto text = contentOf(file.path);
    const auto type = text.find("\nCIRCLE");
    REQUIRE(type != std::string::npos);
    const auto at = text.rfind('\n', type - 1) + 1;
    text.insert(at, "  0\n3DSOLID\n  5\nFFF1\n330\n1F\n100\nAcDbEntity\n  8\n0\n100\nAcDbModelerGeometry\n 70\n1\n  1\nabc\n");
    const Written with{"with_solid.dxf", text};
    const auto result = dxf::makeDxfReader()->readFile(with.path);
    REQUIRE(result);
    CHECK(result->document.entityCount() == 1);
    CHECK(result->report.skippedEntities == 1);
    CHECK(result->report.skippedByType.contains("3DSOLID"));
}

TEST_CASE("DXF: saving over an older file", "[io][dxf]") {
    const Written file{"again.dxf", "something else, and longer than nothing"};
    pongocad::core::model::Document doc;
    doc.addEntity(geo::Circle{{1, 2}, 3});
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, file.path));
    doc.addEntity(geo::Circle{{5, 2}, 3});
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, file.path));
    const auto back = dxf::makeDxfReader()->readFile(file.path);
    REQUIRE(back);
    CHECK(back->document.entityCount() == 2);
    auto beside = file.path;
    beside += ".tmp";
    CHECK_FALSE(std::filesystem::exists(beside));
}
