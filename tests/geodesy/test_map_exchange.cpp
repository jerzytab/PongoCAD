// Maps written by the program and read again: GeoPackage, SHP and GeoJSON.

#include <pongocad/geodesy/CoordinateSystems.hpp>
#include <pongocad/io/geo/GeoPackage.hpp>
#include <pongocad/io/geo/MapExport.hpp>

#include "../../src/io/geo/src/Binary.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <sqlite3.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>

using namespace pongocad;
using namespace pongocad::io::geo;
using Catch::Approx;
using Kind = Feature::Kind;
namespace geom = core::geometry;
namespace model = core::model;

namespace {

constexpr const char* kPl2000 = "EPSG:2178";
const geom::Vec2 kOrigin{7500000, 5788000};

struct TempFile {
    std::filesystem::path path;
    explicit TempFile(const char* name) : path{std::filesystem::temp_directory_path() / std::filesystem::path{reinterpret_cast<const char8_t*>(name)}} { std::filesystem::remove(path); }
    ~TempFile() {
        std::error_code error;
        std::filesystem::remove(path, error);
    }
    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;
    void write(const std::string& bytes) const { std::ofstream{path, std::ios::binary}.write(bytes.data(), static_cast<std::streamsize>(bytes.size())); }
};

SystemText systemText() {
    const auto words = geodesy::wordsOf(kPl2000);
    REQUIRE(words);
    return {2178, words->name, words->wkt, words->esri};
}

geom::Polyline square(const geom::Vec2& from, double side) {
    geom::Polyline out;
    out.closed = true;
    for (const geom::Vec2& at : {geom::Vec2{0, 0}, geom::Vec2{side, 0}, geom::Vec2{side, side}, geom::Vec2{0, side}}) {
        out.vertices.push_back({from + at, 0.0});
    }
    return out;
}

/// In metres: a plot with a hole and data, a road, two trees as a text and a point, and what maps do not have.
model::Document drawing() {
    model::Document out;
    out.setCoordinateSystem({kPl2000, ""});
    out.setDataSets({{"plots", {{"number", model::DataKind::Text, {}}, {"area", model::DataKind::Number, {}}, {"date", model::DataKind::Date, {}}, {"open", model::DataKind::Flag, {}}}}});
    const auto plots = out.addLayer("Działki", model::ColorRgb{1, 2, 3});
    const auto trees = out.addLayer("Trees", model::ColorRgb{1, 2, 3});
    geom::Region region;
    region.loops = {square(kOrigin, 10), square(kOrigin + geom::Vec2{4, 4}, 2)};
    const auto plot = out.addEntity(region, plots);
    auto entity = *out.findEntity(plot);
    model::ObjectData data;
    data.sets["plots"] = {{"number", "24/7 ź"}, {"area", "96.5"}, {"date", "2026-12-31"}, {"open", "1"}};
    entity.data = std::make_shared<const model::ObjectData>(data);
    out.updateEntity(entity);
    out.addEntity(square(kOrigin + geom::Vec2{20, 0}, 5), plots);
    out.addEntity(geom::LineSegment{kOrigin, kOrigin + geom::Vec2{30, 0}}, trees);
    geom::Text text;
    text.position = kOrigin + geom::Vec2{1, 1};
    text.setContent("Oak");
    out.addEntity(text, trees);
    out.addEntity(geom::Point{kOrigin + geom::Vec2{2, 2}}, trees);
    out.addEntity(geom::ConstructionLine{}, trees);
    return out;
}

MapExport exported(const model::Document& document, const char* to, double metres = 1.0) {
    std::vector<const model::Entity*> all;
    for (const auto& one : document.entities()) {
        all.push_back(&one);
    }
    const auto way = geodesy::Conversion::fromFile(to, kPl2000, metres);
    REQUIRE(way);
    return mapExport(document, all, [&](const geom::Vec2& p) { return way->back(p); }, 0.001, {});
}

std::string valueOf(const FeatureSet& set, std::size_t feature, const char* field) {
    const auto at = std::ranges::find(set.fields, field, &model::DataField::name);
    REQUIRE((at != set.fields.end()));
    return set.features[feature].values[static_cast<std::size_t>(at - set.fields.begin())];
}

} // namespace

TEST_CASE("Objects of a drawing become layers of a map", "[geo][export]") {
    const auto out = exported(drawing(), kPl2000);
    CHECK(out.leftOut == 1);
    REQUIRE(out.sheets.size() == 3);
    CHECK(out.sheets[0].name == "Działki"); // of one kind
    CHECK(out.sheets[0].set.features.size() == 2);
    CHECK(out.sheets[1].name == "Trees points");
    CHECK(valueOf(out.sheets[1].set, 0, "text") == "Oak");
    CHECK(valueOf(out.sheets[1].set, 1, "text").empty());
    CHECK(out.sheets[2].name == "Trees lines");
    CHECK(out.sheets[2].set.features[0].parts[0][1].distanceTo(kOrigin + geom::Vec2{30, 0}) < 1e-6);
}

TEST_CASE("Blocks and curves on a map", "[geo][export]") {
    model::Document document;
    auto block = std::make_shared<model::BlockDefinition>();
    block->name = "Hydrant";
    geom::Text tag;
    tag.setContent("DN");
    tag.attribute = geom::AttributeDefinition{};
    model::Entity definition;
    definition.geometry = tag;
    block->entities.push_back(definition);
    model::Insert insert;
    insert.block = block;
    insert.position = kOrigin;
    insert.attributes = {{"DN", "80"}};
    document.addEntity(insert);
    document.addEntity(geom::Circle{kOrigin, 10.0});
    document.addEntity(geom::Arc{kOrigin, 10.0, geom::Angle::fromDegrees(0), geom::Angle::fromDegrees(90)});
    const auto out = exported(document, kPl2000);
    REQUIRE(out.sheets.size() == 3);
    CHECK(valueOf(out.sheets[0].set, 0, "block") == "Hydrant");
    CHECK(valueOf(out.sheets[0].set, 0, "DN") == "80");
    CHECK(out.sheets[1].set.features[0].kind == Kind::Lines);
    CHECK(areaOf(out.sheets[2].set.features[0]) == Approx(std::acos(-1.0) * 100).epsilon(0.001));
}

TEST_CASE("A GeoPackage is written and read again", "[geo][export]") {
    const auto out = exported(drawing(), kPl2000);
    const auto bytes = geoPackageOf(out.sheets, systemText());
    REQUIRE(bytes);
    const TempFile file{"pongocad działki #1.gpkg"};
    file.write(*bytes);
    const auto tables = tablesOfGeoPackage(file.path);
    REQUIRE(tables);
    REQUIRE(tables->size() == 3);
    CHECK((*tables)[0].name == "Działki");
    CHECK((*tables)[0].system == kPl2000);
    CHECK_FALSE((*tables)[0].changed.empty());

    const auto read = readGeoPackage(file.path, "Działki");
    REQUIRE(read);
    REQUIRE(read->features.size() == 2);
    CHECK(read->features[0].parts.size() == 2);
    CHECK(areaOf(read->features[0]) == Approx(96));
    CHECK(read->fields == out.sheets[0].set.fields); // of the same kinds too
    CHECK(read->features[0].values == out.sheets[0].set.features[0].values);
    CHECK(read->leftOut == 0);
    CHECK(readGeoPackage(file.path, "Działki", geom::BoundingBox{kOrigin + geom::Vec2{21, 1}, kOrigin + geom::Vec2{22, 2}})->features.size() == 1);
    CHECK(readGeoPackage(file.path, "")->features.size() == 2); // the first one
    CHECK_FALSE(readGeoPackage(file.path, "Roads"));

    file.write("not a database, though it is long enough to look like something");
    CHECK_FALSE(tablesOfGeoPackage(file.path));
    file.write(bytes->substr(0, bytes->size() / 3));
    CHECK_FALSE(readGeoPackage(file.path, "Działki"));
}

TEST_CASE("The list of places in a GeoPackage is used, also while another program writes", "[geo]") {
    const TempFile file{"pongocad_rtree.gpkg"};
    file.write(*geoPackageOf(exported(drawing(), kPl2000).sheets, systemText()));
    sqlite3* made = nullptr;
    REQUIRE(sqlite3_open(file.path.string().c_str(), &made) == SQLITE_OK);
    std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db{made, &sqlite3_close};
    const auto run = [&](const char* sql) { return sqlite3_exec(db.get(), sql, nullptr, nullptr, nullptr) == SQLITE_OK; };
    // Only the second plot is on the list, which shows that the list was asked.
    REQUIRE(run(R"(CREATE VIRTUAL TABLE "rtree_Działki_geom" USING rtree(id, minx, maxx, miny, maxy);
        INSERT INTO "rtree_Działki_geom" VALUES (2, 7500020, 7500025, 5788000, 5788005))"));
    CHECK(readGeoPackage(file.path, "Działki", geom::BoundingBox{kOrigin, kOrigin + geom::Vec2{30, 30}})->features.size() == 1);
    CHECK(readGeoPackage(file.path, "Działki")->features.size() == 2);

    // As QGIS keeps it open: the newest changes are in a file beside it.
    REQUIRE(run("PRAGMA journal_mode = WAL"));
    REQUIRE(run(R"(DELETE FROM "Działki" WHERE fid = 1)"));
    CHECK(readGeoPackage(file.path, "Działki")->features.size() == 1);
    db.reset();
    CHECK(readGeoPackage(file.path, "Działki")->features.size() == 1);
    auto beside = file.path;
    beside += "-shm";
    CHECK_FALSE(std::filesystem::exists(beside)); // reading leaves nothing behind
}

TEST_CASE("Shapes of databases are read in all their forms", "[geo]") {
    const auto header = std::string{"GP\0\1\0\0\0\0", 8};
    const auto number = [](std::uint32_t value) { return std::string{static_cast<char>(value & 255U), static_cast<char>((value >> 8U) & 255U), '\0', '\0'}; };
    const auto real = [](double value) { return std::string{reinterpret_cast<const char*>(&value), 8}; };
    const auto begin = [&](std::uint32_t type) { return "\1" + number(type); };
    std::size_t leftOut = 0;

    // A half of a circle through three points, with heights.
    auto arc = header + begin(1008) + number(3);
    for (const double value : {0.0, 0.0, 9.0, 1.0, 1.0, 9.0, 2.0, 0.0, 9.0}) {
        arc += real(value);
    }
    auto shapes = shapesIn(arc, leftOut);
    REQUIRE(shapes.size() == 1);
    CHECK(std::ranges::all_of(shapes[0].parts[0], [](const geom::Vec2& p) { return p.y > -1e-9 && std::abs(p.distanceTo({1, 0}) - 1.0) < 1e-9; }));
    CHECK(shapes[0].parts[0].size() > 50);

    // A collection gives several features; a polygon of curves is a circle here.
    const auto circle = begin(10) + number(1) + begin(8) + number(3) + real(0) + real(0) + real(2) + real(0) + real(0) + real(0);
    shapes = shapesIn(header + begin(7) + number(2) + begin(1) + real(5) + real(6) + circle, leftOut);
    REQUIRE(shapes.size() == 2);
    CHECK(shapes[0].kind == Kind::Points);
    CHECK(areaOf(shapes[1]) == Approx(std::acos(-1.0)).epsilon(0.001));
    CHECK(leftOut == 0);

    CHECK(shapesIn(header + begin(2) + number(60000), leftOut).empty()); // more points than there is data
    CHECK(shapesIn(header + begin(99), leftOut).empty());
    CHECK(shapesIn("GP", leftOut).empty());
    CHECK(leftOut == 3);
    CHECK(shapesIn(header + begin(1) + real(std::nan("")) + real(std::nan("")), leftOut).empty()); // an empty point is no damage
    CHECK(leftOut == 3);
}

TEST_CASE("A shapefile is written and read again", "[geo][export]") {
    const auto out = exported(drawing(), kPl2000);
    for (const auto& sheet : out.sheets) {
        const auto files = shapeFileOf(sheet, systemText());
        REQUIRE(files);
        REQUIRE(files->size() == 5);
        CHECK((*files)[1].contents.size() == 100 + 8 * sheet.set.features.size());
        const auto read = readShapeFile({(*files)[0].contents, (*files)[2].contents, (*files)[3].contents, (*files)[4].contents});
        REQUIRE(read);
        REQUIRE(read->features.size() == sheet.set.features.size());
        CHECK(read->features[0].kind == sheet.set.features[0].kind);
        CHECK(areaOf(read->features[0]) == Approx(areaOf(sheet.set.features[0])));
        CHECK(geodesy::describeSystem(read->system)->code == kPl2000);
        if (sheet.set.features[0].kind == Kind::Areas) {
            CHECK(read->fields == sheet.set.fields);
            CHECK(read->features[0].values == sheet.set.features[0].values);
        }
    }
    MapSheet long1{"x", {}};
    long1.set.fields = {{"wysokość najwyższa", model::DataKind::Number, {}}, {"wysokość najniższa", model::DataKind::Number, {}}};
    long1.set.features.push_back({Kind::Points, {{{1, 2}}}, {"-12.125", "3"}});
    const auto files = shapeFileOf(long1, systemText());
    const auto read = readShapeFile({(*files)[0].contents, (*files)[2].contents, {}, (*files)[4].contents});
    CHECK(read->fields[0].name == "wysokość");
    CHECK(read->fields[1].name == "wysokoś_2");
    CHECK(read->features[0].values == std::vector<std::string>{"-12.125", "3"});
}

TEST_CASE("GeoJSON is written in degrees and read again", "[geo][export]") {
    const auto text = geoJsonOf(exported(drawing(), "OGC:CRS84").sheets, "layer");
    const auto read = readGeoJson(text);
    REQUIRE(read);
    CHECK(read->system == "OGC:CRS84");
    REQUIRE(read->features.size() == 5);
    CHECK(valueOf(*read, 0, "layer") == "Działki");
    CHECK(valueOf(*read, 0, "number") == "24/7 ź");
    CHECK(valueOf(*read, 0, "area") == "96.5");
    CHECK(valueOf(*read, 0, "open") == "1");
    const auto way = geodesy::Conversion::fromFile("OGC:CRS84", kPl2000, 1.0);
    const PlacedMap map{*read, [&](const geom::Vec2& p) { return (*way)(p); }};
    CHECK(areaOf(map.features()[0]) == Approx(96).epsilon(1e-4));
    CHECK(map.boundingBox().min.distanceTo(kOrigin) < 0.001);
}

TEST_CASE("A drawing in millimetres is written in metres", "[geo][export]") {
    model::Document document;
    document.addEntity(geom::Point{kOrigin * 1000.0});
    const auto out = exported(document, kPl2000, 0.001);
    CHECK(out.sheets[0].set.features[0].parts[0][0].distanceTo(kOrigin) < 1e-6);
}
