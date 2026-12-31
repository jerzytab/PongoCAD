#include <pongocad/geodesy/CoordinateSystems.hpp>
#include <pongocad/io/geo/PlacedMap.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <bit>
#include <cstdint>
#include <string>
#include <vector>

using namespace pongocad;
using namespace pongocad::io::geo;
using Catch::Approx;
using core::geometry::BoundingBox;
using core::geometry::Vec2;
using core::model::DataKind;
using Kind = Feature::Kind;

namespace {

void little(std::string& out, std::uint32_t value, int count = 4) {
    for (int i = 0; i < count; ++i) {
        out += static_cast<char>(static_cast<unsigned char>(value >> (8U * static_cast<unsigned>(i))));
    }
}
void big(std::string& out, std::uint32_t value) {
    little(out, std::byteswap(value));
}
void real(std::string& out, double value) {
    const auto bits = std::bit_cast<std::uint64_t>(value);
    little(out, static_cast<std::uint32_t>(bits));
    little(out, static_cast<std::uint32_t>(bits >> 32U));
}

std::string shp(const std::vector<std::string>& records) {
    std::string out;
    big(out, 9994);
    out.resize(28);
    little(out, 1000);
    out.resize(100);
    std::uint32_t number = 0;
    for (const auto& record : records) {
        big(out, ++number);
        big(out, static_cast<std::uint32_t>(record.size() / 2));
        out += record;
    }
    return out;
}

std::string point(double x, double y) {
    std::string out;
    little(out, 1);
    real(out, x);
    real(out, y);
    return out;
}

std::string rings(std::uint32_t type, const std::vector<std::vector<Vec2>>& parts) {
    std::string out;
    little(out, type);
    out.resize(36);
    std::uint32_t count = 0;
    std::string starts;
    std::string points;
    for (const auto& part : parts) {
        little(starts, count);
        count += static_cast<std::uint32_t>(part.size());
        for (const auto& p : part) {
            real(points, p.x);
            real(points, p.y);
        }
    }
    little(out, static_cast<std::uint32_t>(parts.size()));
    little(out, count);
    return out + starts + points;
}

struct Column {
    std::string name;
    char type;
    std::uint32_t size;
};

std::string dbf(const std::vector<Column>& columns, const std::vector<std::string>& rows) {
    std::string out{"\x03"};
    out.resize(4);
    little(out, static_cast<std::uint32_t>(rows.size()));
    little(out, static_cast<std::uint32_t>(33 + 32 * columns.size()), 2);
    std::uint32_t size = 1;
    for (const auto& column : columns) {
        size += column.size;
    }
    little(out, size, 2);
    out.resize(32);
    for (const auto& column : columns) {
        auto one = column.name;
        one.resize(11);
        one += column.type;
        one.resize(16);
        little(one, column.size, 1);
        one.resize(32);
        out += one;
    }
    out += '\x0d';
    for (const auto& row : rows) {
        out += row;
    }
    return out;
}

const std::vector<Vec2> kSquare{{0, 0}, {0, 10}, {10, 10}, {10, 0}, {0, 0}};
const std::vector<Vec2> kHole{{4, 4}, {6, 4}, {6, 6}, {4, 6}, {4, 4}};
const PlacedMap::Place kSame = [](const Vec2& p) { return std::optional{p}; };

} // namespace

TEST_CASE("Plots are read from a shapefile with their data", "[geo]") {
    const auto shapes = shp({rings(5, {kSquare, kHole}), rings(15, {{{20, 0}, {20, 10}, {30, 0}, {20, 0}}}), point(1, 1).substr(0, 4)});
    // Letters of Windows 1250, a number with spaces, a date and a flag.
    const auto table = dbf(
        {{"NUMER", 'C', 6}, {"POW", 'N', 8}, {"DATA", 'D', 8}, {"ZAB", 'L', 1}},
        {" 24/7 \x8c    96.520261231T", " \xaf\xf3\xb3w        12        ?", "*bad           20261231F"}
    );
    const auto read = readShapeFile({.shp = shapes, .dbf = table});
    REQUIRE(read);
    REQUIRE(read->fields.size() == 4);
    CHECK(read->fields[0].name == "NUMER");
    CHECK(read->fields[1].kind == DataKind::Number);
    CHECK(read->fields[2].kind == DataKind::Date);
    CHECK(read->fields[3].kind == DataKind::Flag);
    REQUIRE(read->features.size() == 2);
    const auto& plot = read->features[0];
    CHECK(plot.kind == Kind::Areas);
    REQUIRE(plot.parts.size() == 2);
    CHECK(plot.parts[0].size() == 4); // the first point is not there twice
    CHECK(plot.values == std::vector<std::string>{"24/7 Ś", "96.5", "2026-12-31", "1"});
    CHECK(read->features[1].values == std::vector<std::string>{"Żółw", "12", "", ""});
    CHECK(areaOf(plot) == Approx(96));

    SECTION("only what is in the project area") {
        const auto part = readShapeFile({.shp = shapes, .dbf = table}, BoundingBox{{25, 1}, {40, 5}});
        REQUIRE(part);
        REQUIRE(part->features.size() == 1);
        CHECK(part->features[0].values[0] == "Żółw"); // the row stays with its shape
    }
    SECTION("without the table") {
        const auto bare = readShapeFile({.shp = shapes});
        REQUIRE(bare);
        CHECK(bare->features.size() == 2);
        CHECK(bare->fields.empty());
    }
    SECTION("a file cut short") {
        for (std::size_t size = 0; size < shapes.size(); size += 7) {
            const auto cut = readShapeFile({.shp = std::string_view{shapes}.substr(0, size), .dbf = std::string_view{table}.substr(0, size)});
            CHECK(cut.has_value() == (size >= 100));
        }
    }
}

TEST_CASE("Points of a shapefile", "[geo]") {
    const auto read = readShapeFile({.shp = shp({point(1, 2), point(3, 4)})});
    REQUIRE(read);
    REQUIRE(read->features.size() == 2);
    CHECK(read->features[1].kind == Kind::Points);
    CHECK(read->features[1].parts[0][0].distanceTo({3, 4}) == 0.0);
}

TEST_CASE("GeoJSON is read with kinds of its data", "[geo]") {
    const auto read = readGeoJson(R"({
        "features": [
            {"properties": {"name": "Rynek \u0141ód\u017a \"A\"", "floors": 3, "since": "1990-05-01", "open": true, "more": {"a": [1, 2]}},
             "type": "Feature", "geometry": {"coordinates": [[[0,0],[10,0],[10,10],[0,10],[0,0]], [[4,4],[6,4],[6,6],[4,6],[4,4]]], "type": "Polygon"}},
            {"type": "Feature", "properties": {"floors": 2.5, "name": null, "new": "x"}, "geometry": {"type": "LineString", "coordinates": [[0, 0, 5], [3, 4, 5]]}},
            {"type": "Feature", "properties": {}, "geometry": null},
            {"type": "Feature", "properties": null, "geometry": {"type": "GeometryCollection", "geometries": [{"type": "Point", "coordinates": [1, 2]}, {"type": "Blob"}]}}
        ], "type": "FeatureCollection", "crs": {"type": "name", "properties": {"name": "urn:ogc:def:crs:EPSG::2178"}}})");
    REQUIRE(read);
    CHECK(read->system == "EPSG:2178");
    REQUIRE(read->features.size() == 3);
    CHECK(read->leftOut == 1);
    REQUIRE(read->fields.size() == 6);
    CHECK(read->fields[0].kind == DataKind::Text);
    CHECK(read->fields[1].kind == DataKind::Number);
    CHECK(read->fields[2].kind == DataKind::Date);
    CHECK(read->fields[3].kind == DataKind::Flag);
    CHECK(read->features[0].values == std::vector<std::string>{"Rynek Łódź \"A\"", "3", "1990-05-01", "1", "{\"a\": [1, 2]}", ""});
    CHECK(read->features[1].values == std::vector<std::string>{"", "2.5", "", "", "", "x"});
    CHECK(read->features[2].values.size() == 6);
    CHECK(areaOf(read->features[0]) == Approx(96));

    CHECK(readGeoJson(R"({"type":"Point","coordinates":[19.0,52.0]})")->system == "OGC:CRS84");
    CHECK(readGeoJson(R"({"type":"LineString","coordinates":[[0,0],[1e300,1],[5,5]]})")->features[0].parts[0].size() == 2);
    CHECK_FALSE(readGeoJson("{}"));
    CHECK_FALSE(readGeoJson("[[[[["));
    CHECK_FALSE(readGeoJson(R"({"type":"FeatureColl)"));
}

TEST_CASE("A placed map is asked for what is at a point", "[geo]") {
    FeatureSet file;
    file.features.push_back({Kind::Areas, {{{0, 0}, {10, 0}, {10, 10}, {0, 10}}, {{4, 4}, {6, 4}, {6, 6}, {4, 6}}}, {}});
    file.features.push_back({Kind::Areas, {{{4, 4}, {6, 4}, {6, 6}, {4, 6}}}, {}});
    file.features.push_back({Kind::Lines, {{{0, 20}, {20, 20}}}, {}});
    const PlacedMap map{file, kSame};
    CHECK(map.boundingBox().width() == 20.0);
    CHECK(map.at({5, 5}, 0.1) == std::vector<std::size_t>{1}); // the first one has a hole there
    CHECK(map.at({1, 1}, 0.1) == std::vector<std::size_t>{0});
    CHECK(map.at({5, 19.95}, 0.1) == std::vector<std::size_t>{2});
    CHECK(map.at({30, 5}, 0.1).empty());
    CHECK(map.touching({{1, 1}, {2, 2}}) == std::vector<std::size_t>{0}); // it is wholly inside
    CHECK(map.touching({{4.5, 4.5}, {5, 5}}) == std::vector<std::size_t>{1});
    CHECK(map.touching({{5, 15}, {6, 25}}) == std::vector<std::size_t>{2});
    CHECK(map.near({10, 5}, 0.5).size() == 1);

    const auto objects = objectsOf(map.features()[0]);
    REQUIRE(objects.size() == 1);
    CHECK(std::get<core::geometry::Region>(objects[0]).area() == Approx(96));
    CHECK(std::get<core::geometry::Polyline>(objectsOf(map.features()[1])[0]).closed);
}

TEST_CASE("The system of a map file is recognized", "[geo][geodesy]") {
    // As ArcGIS and QGIS write it beside a shapefile.
    const std::string esri{
        R"(PROJCS["ETRS_1989_Poland_CS2000_Zone_7",GEOGCS["GCS_ETRS_1989",DATUM["D_ETRS_1989",SPHEROID["GRS_1980",6378137.0,298.257222101]],PRIMEM["Greenwich",0.0],UNIT["Degree",0.0174532925199433]],PROJECTION["Transverse_Mercator"],PARAMETER["False_Easting",7500000.0],PARAMETER["False_Northing",0.0],PARAMETER["Central_Meridian",21.0],PARAMETER["Scale_Factor",0.999923],PARAMETER["Latitude_Of_Origin",0.0],UNIT["Meter",1.0]])"
    };
    const auto known = geodesy::describeSystem(esri);
    REQUIRE(known);
    CHECK(known->code == "EPSG:2178");
    CHECK(geodesy::describeSystem("OGC:CRS84"));
    CHECK_FALSE(geodesy::describeSystem("+proj=pipeline +step +proj=axisswap"));
    CHECK_FALSE(geodesy::describeSystem("+init=file:x"));
    CHECK_FALSE(geodesy::describeSystem(""));

    const Vec2 warsaw{7500683.2023, 5788489.8425};
    const auto same = geodesy::Conversion::fromFile(esri, "EPSG:2178", 0.001); // a drawing in millimetres
    REQUIRE(same);
    CHECK((*same)(warsaw)->distanceTo(warsaw * 1000.0) < 1.0);
    CHECK(same->back(warsaw * 1000.0)->distanceTo(warsaw) < 0.001);
    const auto other = geodesy::Conversion::fromFile(esri, "EPSG:2180", 1.0);
    REQUIRE(other);
    CHECK((*other)(warsaw)->distanceTo({637231.0903, 486786.3937}) < 0.01);
    const auto degrees = geodesy::Conversion::fromFile("OGC:CRS84", "EPSG:2178", 1.0);
    REQUIRE(degrees);
    REQUIRE((*degrees)({21.01, 52.23}));
    CHECK((*degrees)({21.01, 52.23})->distanceTo(warsaw) < 0.01);
    CHECK(degrees->back(warsaw)->distanceTo({21.01, 52.23}) < 1e-6);
}
