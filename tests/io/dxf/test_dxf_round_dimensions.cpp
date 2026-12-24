// Arc lengths, ordinates and radii with a jog in DXF and .mcad files.

#include <microcad/core/geometry/Dimension.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/io/dxf/DxfFactory.hpp>
#include <microcad/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace dxf = microcad::io::dxf;
namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
namespace native = microcad::io::native;

namespace {

std::vector<geo::Dimension> samples() {
    geo::Dimension arc;
    arc.kind = geo::DimensionKind::ArcLength;
    arc.first = {100, 0};
    arc.second = {0, -100}; // three quarters of a circle
    arc.linePoint = {-90, 90};

    geo::Dimension jogged;
    jogged.kind = geo::DimensionKind::JoggedRadius;
    jogged.first = {0, 0};
    jogged.second = {0, 1000};
    jogged.vertex = {60, 900};
    jogged.linePoint = {0, 970};
    jogged.jog = 0.4;

    geo::Dimension x;
    x.kind = geo::DimensionKind::Ordinate;
    x.vertex = {10, 20};
    x.first = {30, 80};
    x.linePoint = {35, 120};
    auto y = x;
    y.rotation = geo::Angle::fromDegrees(90);
    y.linePoint = {70, 85};
    auto turned = x; // in a coordinate system turned by 30 degrees
    turned.level = geo::Angle::fromDegrees(30);
    turned.rotation = geo::Angle::fromDegrees(30);
    return {arc, jogged, x, y, turned};
}

model::Document drawing() {
    model::Document doc;
    for (auto d : samples()) {
        d.style = doc.currentDimensionStyle();
        doc.addEntity(d);
    }
    return doc;
}

std::string contentOf(const std::filesystem::path& path) {
    std::ifstream in{path, std::ios::binary};
    return {std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
}

void checkAll(const model::Document& doc) {
    const auto wanted = samples();
    REQUIRE(doc.entityCount() == wanted.size());
    for (std::size_t i = 0; i < wanted.size(); ++i) {
        INFO(i);
        const auto* d = std::get_if<geo::Dimension>(&doc.entities()[i].geometry);
        REQUIRE(d != nullptr);
        CHECK(d->kind == wanted[i].kind);
        CHECK(geo::isClose(d->value(), wanted[i].value(), 1e-6));
        CHECK(geo::areClose(d->vertex, wanted[i].vertex, 1e-6));
        CHECK(geo::areClose(d->definitionPoints()[0], wanted[i].definitionPoints()[0], 1e-6));
        CHECK(geo::areClose(d->parts().text.position, wanted[i].parts().text.position, 1e-6));
        CHECK(geo::isClose(d->jog, wanted[i].jog, 1e-6));
    }
}

} // namespace

TEST_CASE("The new dimensions come back from .mcad", "[io][native][dimension]") {
    const auto text = native::serialize(drawing());
    CHECK(text.contains("\"schema_version\": 56"));
    const auto back = native::deserialize(text);
    REQUIRE(back);
    checkAll(*back);
}

TEST_CASE("The new dimensions come back from DXF as what AutoCAD has", "[io][dxf][dimension]") {
    const auto path = std::filesystem::temp_directory_path() / "microcad_round_dimensions.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(drawing(), path));
    const auto text = contentOf(path);
    for (const auto* record : {"ARC_DIMENSION", "LARGE_RADIAL_DIMENSION", "AcDbOrdinateDimension"}) {
        CHECK(text.find(record) != std::string::npos);
    }
    const auto back = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(back);
    CHECK(back->report.skippedEntities == 0);
    checkAll(back->document);
}
