// SOLID and TRACE from DXF: filled areas.

#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/io/dxf/DxfFactory.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>

namespace dxf = microcad::io::dxf;
namespace geo = microcad::core::geometry;
using Catch::Approx;

namespace {

std::string solid(const std::string& kind, const std::string& corners, const std::string& more = {}) {
    return "0\n" + kind + "\n8\n0\n" + corners + more;
}

} // namespace

TEST_CASE("Solids and traces of a DXF are filled areas", "[dxf][solid]") {
    const std::string square = // its corners go in a zigzag
        "10\n0\n20\n0\n11\n10\n21\n0\n12\n0\n22\n10\n13\n10\n23\n10\n";
    const std::string triangle = "10\n20\n20\n0\n11\n30\n21\n0\n12\n20\n22\n10\n13\n20\n23\n10\n";
    const std::string crossed = "10\n0\n20\n0\n11\n10\n21\n0\n12\n10\n22\n10\n13\n0\n23\n10\n";
    const auto path = std::filesystem::temp_directory_path() / "microcad_solids.dxf";
    {
        std::ofstream file{path, std::ios::binary};
        file << "0\nSECTION\n2\nENTITIES\n" << solid("SOLID", square, "62\n1\n") << solid("TRACE", square)
             << solid("SOLID", triangle) << solid("SOLID", crossed) << solid("SOLID", square, "210\n0\n220\n0\n230\n-1\n")
             << "0\nENDSEC\n0\nEOF\n";
    }
    const auto read = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(read);
    const auto& entities = read->document.entities();
    REQUIRE(entities.size() == 5);
    const double areas[] = {100, 100, 50, 50, 100};
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const auto& hatch = std::get<geo::Hatch>(entities[i].geometry);
        CHECK(hatch.pattern.name == "SOLID");
        CHECK(hatch.area() == Approx(areas[i]));
    }
    CHECK(std::get<geo::Hatch>(entities[3].geometry).loops.size() == 2);
    CHECK(entities[4].boundingBox().min.x == Approx(-10.0)); // drawn from behind
}
