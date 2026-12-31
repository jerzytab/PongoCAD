// GML as the Polish registers, services and other programs write it.

#include <pongocad/geodesy/CoordinateSystems.hpp>
#include <pongocad/io/geo/Gml.hpp>
#include <pongocad/io/geo/PlacedMap.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <numbers>
#include <string>

using namespace pongocad;
using namespace pongocad::io::geo;
using Catch::Approx;
using core::geometry::BoundingBox;
using core::geometry::Vec2;
using core::model::DataKind;
using Kind = Feature::Kind;

namespace {

FeatureSet read(const std::string& text, std::string_view kind = {}, const Area& area = std::nullopt) {
    auto out = readGml(text, kind, geodesy::isNorthFirst, area);
    INFO(out.error_or("read"));
    REQUIRE(out);
    return *std::move(out);
}

std::string valueOf(const FeatureSet& set, std::size_t feature, std::string_view field) {
    const auto at = std::ranges::find(set.fields, field, &core::model::DataField::name);
    REQUIRE(at != set.fields.end());
    return set.features.at(feature).values.at(static_cast<std::size_t>(at - set.fields.begin()));
}

bool isAt(const Vec2& a, const Vec2& b) {
    return a.distanceTo(b) < 1e-6;
}

std::string collection(const std::string& members) {
    return R"(<?xml version="1.0" encoding="UTF-8"?>
<!-- <gml:featureMember> in a comment -->
<gml:FeatureCollection xmlns:gml="http://www.opengis.net/gml/3.2" xmlns:egb="ewidencjaGruntowIBudynkow:1.0" gml:id="a">)" + members + "</gml:FeatureCollection>";
}

std::string line(const std::string& inside) {
    return collection(R"(<gml:member><r:Road><r:axis srsName="EPSG:2178">)" + inside + "</r:axis></r:Road></gml:member>");
}

/// Two plots, the first one with a hole; the north is first, as the standard wants.
const std::string kRegister = collection(R"(
  <gml:featureMember><egb:EGB_OsobaFizyczna gml:id="p"><egb:nazwisko>Nowak</egb:nazwisko></egb:EGB_OsobaFizyczna></gml:featureMember>
  <gml:featureMember><egb:EGB_DzialkaEwidencyjna gml:id="d1">
    <gml:boundedBy><gml:Envelope srsName="EPSG:1"><gml:lowerCorner>1 1</gml:lowerCorner></gml:Envelope></gml:boundedBy>
    <egb:idIIP><bt:BT_Identyfikator><bt:lokalnyId>abc</bt:lokalnyId></bt:BT_Identyfikator></egb:idIIP>
    <egb:idDzialki>146501_8.0001.24/7</egb:idDzialki>
    <egb:poleEwidencyjne uom="ha">0.0096</egb:poleEwidencyjne>
    <egb:dataUtworzenia>2026-12-31</egb:dataUtworzenia>
    <egb:klasouzytek><egb:EGB_Klasouzytek><egb:OFU>R</egb:OFU></egb:EGB_Klasouzytek></egb:klasouzytek>
    <egb:klasouzytek><egb:EGB_Klasouzytek><egb:OFU>Ł</egb:OFU></egb:EGB_Klasouzytek></egb:klasouzytek>
    <egb:numerKW xsi:nil="true" nilReason="missing"/>
    <egb:JRG xlink:href="urn:jrg:1"/>
    <egb:punkt><gml:Point srsName="urn:ogc:def:crs:EPSG::2178"><gml:pos>5788001 7500001</gml:pos></gml:Point></egb:punkt>
    <egb:geometria><gml:Surface srsName="urn:ogc:def:crs:EPSG::2178"><gml:patches><gml:PolygonPatch>
      <gml:exterior><gml:LinearRing><gml:posList>5788000 7500000 5788000 7500010 5788010 7500010 5788010 7500000 5788000 7500000</gml:posList></gml:LinearRing></gml:exterior>
      <gml:interior><gml:LinearRing><gml:pos>5788004 7500004</gml:pos><gml:pos>5788004 7500006</gml:pos><gml:pos>5788006 7500006</gml:pos><gml:pos>5788004 7500004</gml:pos></gml:LinearRing></gml:interior>
    </gml:PolygonPatch></gml:patches></gml:Surface></egb:geometria>
  </egb:EGB_DzialkaEwidencyjna></gml:featureMember>
  <gml:featureMember><egb:EGB_Budynek gml:id="b1"><egb:geometria><gml:Polygon srsName="urn:ogc:def:crs:EPSG::2178"><gml:exterior><gml:LinearRing>
    <gml:posList srsDimension="3">5788001 7500001 5 5788001 7500002 5 5788002 7500002 5 5788001 7500001 5</gml:posList></gml:LinearRing></gml:exterior></gml:Polygon></egb:geometria></egb:EGB_Budynek></gml:featureMember>
  <gml:featureMember><egb:EGB_DzialkaEwidencyjna gml:id="d2"><egb:idDzialki>146501_8.0001.24/8</egb:idDzialki><egb:poleEwidencyjne>1.5</egb:poleEwidencyjne>
    <egb:geometria><gml:Polygon srsName="http://www.opengis.net/def/crs/EPSG/0/2178"><gml:exterior><gml:LinearRing>
    <gml:posList>5788000 7500010 5788000 7500020 5788010 7500020 5788000 7500010</gml:posList></gml:LinearRing></gml:exterior></gml:Polygon></egb:geometria>
  </egb:EGB_DzialkaEwidencyjna></gml:featureMember>)");

} // namespace

TEST_CASE("Plots and buildings of the Polish land register", "[geo][gml]") {
    const auto kinds = tablesOfGml(kRegister);
    REQUIRE(kinds);
    REQUIRE(kinds->size() == 2); // persons have no shapes
    CHECK((*kinds)[0].name == "EGB_DzialkaEwidencyjna");
    CHECK((*kinds)[1].name == "EGB_Budynek");
    CHECK(systemOfGml(kRegister, "EGB_Budynek") == "EPSG:2178");

    const auto plots = read(kRegister);
    CHECK(plots.system == "EPSG:2178");
    CHECK(plots.leftOut == 0);
    REQUIRE(plots.features.size() == 2);
    const auto& first = plots.features[0];
    CHECK(first.kind == Kind::Areas); // rather than the point of its number
    REQUIRE(first.parts.size() == 2);
    REQUIRE(first.parts[0].size() == 4);
    CHECK(isAt(first.parts[0][1], {7500010, 5788000}));
    CHECK(areaOf(first) == Approx(98.0));
    CHECK(valueOf(plots, 0, "idDzialki") == "146501_8.0001.24/7");
    CHECK(valueOf(plots, 0, "lokalnyId") == "abc");
    CHECK(valueOf(plots, 0, "OFU") == "R, Ł");
    CHECK(valueOf(plots, 0, "numerKW").empty());
    CHECK(valueOf(plots, 0, "JRG") == "urn:jrg:1");
    CHECK(valueOf(plots, 1, "poleEwidencyjne") == "1.5");
    CHECK(valueOf(plots, 1, "OFU").empty());
    CHECK(std::ranges::find(plots.fields, "poleEwidencyjne", &core::model::DataField::name)->kind == DataKind::Number);
    CHECK(std::ranges::find(plots.fields, "dataUtworzenia", &core::model::DataField::name)->kind == DataKind::Date);

    const auto buildings = read(kRegister, "EGB_Budynek");
    REQUIRE(buildings.features.size() == 1);
    CHECK(isAt(buildings.features[0].parts[0][1], {7500002, 5788001}));

    const auto part = read(kRegister, {}, BoundingBox{{7500012, 5788000}, {7500013, 5788001}});
    REQUIRE(part.features.size() == 1);
    CHECK(valueOf(part, 0, "idDzialki") == "146501_8.0001.24/8");
    CHECK(readGml(kRegister, "EGB_Obreb", geodesy::isNorthFirst).error() == "This layer is no longer in the file.");
}

TEST_CASE("The order of coordinates is found out", "[geo][gml][geodesy]") {
    const Vec2 northFirst{5788000, 7500000};
    const Vec2 eastFirst{7500000, 5788000};
    for (const bool byStandard : {false, true}) { // what the file says is often not true
        CHECK(geodesy::isNorthFirst("EPSG:2178", byStandard, northFirst));
        CHECK_FALSE(geodesy::isNorthFirst("EPSG:2178", byStandard, eastFirst));
        CHECK_FALSE(geodesy::isNorthFirst("OGC:CRS84", byStandard, {21, 52}));
        CHECK_FALSE(geodesy::isNorthFirst("", byStandard, {1, 2}));
    }
    // Both orders lie in Poland, so only the file can tell.
    CHECK(geodesy::isNorthFirst("EPSG:2180", true, {487000, 637000}));
    CHECK_FALSE(geodesy::isNorthFirst("EPSG:2180", false, {637000, 487000}));
    CHECK(geodesy::isNorthFirst("EPSG:4326", true, {52, 21}));
    CHECK_FALSE(geodesy::isNorthFirst("EPSG:4326", false, {21, 52}));
    CHECK_FALSE(geodesy::isNorthFirst("EPSG:4326", true, {151, -33}));
}

TEST_CASE("Older GML from a service, in the letters of Windows", "[geo][gml]") {
    const std::string text = "<?xml version=\"1.0\" encoding='windows-1250' ?>\r\n"
        "<wfs:FeatureCollection><gml:boundedBy><gml:Box srsName=\"http://www.opengis.net/gml/srs/epsg.xml#2180\"><gml:coordinates>1,1 2,2</gml:coordinates></gml:Box></gml:boundedBy>\r\n"
        "<gml:featureMember><ms:dzialki fid=\"1\"><ms:msGeometry><gml:MultiPolygon><gml:polygonMember><gml:Polygon>"
        "<gml:outerBoundaryIs><gml:LinearRing><gml:coordinates>637000,487000 637010,487000 \n 637010,487010 637000,487000</gml:coordinates></gml:LinearRing></gml:outerBoundaryIs>"
        "</gml:Polygon></gml:polygonMember></gml:MultiPolygon></ms:msGeometry>"
        "<ms:NUMER>007</ms:NUMER><ms:OBREB>\xa3\xb9ka &amp; <![CDATA[<las>]]> &#321;&bad;</ms:OBREB></ms:dzialki></gml:featureMember></wfs:FeatureCollection>";
    CHECK(systemOfGml(text, {}) == "EPSG:2180");
    const auto set = read(text);
    CHECK(set.system == "EPSG:2180");
    REQUIRE(set.features.size() == 1);
    CHECK(set.features[0].parts[0].size() == 3);
    CHECK(isAt(set.features[0].parts[0][1], {637010, 487000}));
    CHECK(valueOf(set, 0, "NUMER") == "007");
    CHECK(valueOf(set, 0, "OBREB") == "Łąka & <las> Ł&bad;");
}

TEST_CASE("Curves, borders of neighbours and links", "[geo][gml]") {
    // A half circle that ends where a straight piece, written the other way round, begins.
    const auto curved = read(line(R"(<gml:Curve><gml:segments>
        <gml:ArcString><gml:posList>7500000 5788000 7500005 5788005 7500010 5788000</gml:posList></gml:ArcString>
        <gml:LineStringSegment><gml:posList>7500020 5788000 7500010 5788000</gml:posList></gml:LineStringSegment></gml:segments></gml:Curve>)"));
    REQUIRE(curved.features.size() == 1);
    CHECK(curved.features[0].kind == Kind::Lines);
    const auto& points = curved.features[0].parts[0];
    CHECK(points.size() > 50);
    CHECK(isAt(points.back(), {7500020, 5788000}));
    CHECK(std::ranges::all_of(points, [](const Vec2& p) { return p.x > 7500010 || std::abs(p.distanceTo({7500005, 5788000}) - 5.0) < 1e-6; }));

    for (const char* circle : {"<gml:Circle><gml:posList>7500001 5788000 7500000 5788001 7499999 5788000</gml:posList></gml:Circle>",
                               "<gml:CircleByCenterPoint><gml:pointProperty><gml:Point><gml:pos>7500000 5788000</gml:pos></gml:Point></gml:pointProperty><gml:radius uom=\"m\">1</gml:radius></gml:CircleByCenterPoint>"}) {
        const auto round = read(line(std::string{"<gml:Polygon><gml:exterior><gml:Ring><gml:curveMember><gml:Curve><gml:segments>"} + circle
                                     + "</gml:segments></gml:Curve></gml:curveMember></gml:Ring></gml:exterior></gml:Polygon>"));
        REQUIRE(round.features.size() == 1);
        CHECK(areaOf(round.features[0]) == Approx(std::numbers::pi).epsilon(0.001));
    }

    const auto shared = read(collection(R"(
      <gml:member><r:Plot><r:shape><gml:Polygon srsName="EPSG:2178"><gml:exterior><gml:Ring>
        <gml:curveMember><gml:LineString gml:id="border"><gml:posList>7500010 5788000 7500010 5788010</gml:posList></gml:LineString></gml:curveMember>
        <gml:curveMember><gml:LineString><gml:posList>7500010 5788010 7500000 5788000 7500010 5788000</gml:posList></gml:LineString></gml:curveMember></gml:Ring></gml:exterior></gml:Polygon></r:shape></r:Plot></gml:member>
      <gml:member><r:Plot><r:shape><gml:Polygon srsName="EPSG:2178"><gml:exterior><gml:Ring><gml:curveMember xlink:href="#border"/>
        <gml:curveMember><gml:LineString><gml:posList>7500010 5788000 7500020 5788000 7500010 5788010</gml:posList></gml:LineString></gml:curveMember></gml:Ring></gml:exterior></gml:Polygon></r:shape></r:Plot></gml:member>
      <gml:member><r:Plot><r:shape><gml:Polygon srsName="EPSG:2178"><gml:exterior><gml:Ring><gml:curveMember xlink:href="#nothing"/></gml:Ring></gml:exterior></gml:Polygon></r:shape></r:Plot></gml:member>)"));
    REQUIRE(shared.features.size() == 2);
    CHECK(areaOf(shared.features[0]) == Approx(50.0));
    CHECK(areaOf(shared.features[1]) == Approx(50.0));
    CHECK(shared.leftOut == 1); // rather than a half of its border
}

TEST_CASE("Damaged GML and what is not GML", "[geo][gml]") {
    const auto error = [](std::string_view text) { return readGml(text, {}, geodesy::isNorthFirst).error_or("read"); };
    CHECK(error("") == "This is not a GML file.");
    CHECK(error("{\"type\": 1}") == "This is not a GML file.");
    CHECK(error("<html><body>Not found</body></html>") == "This is not a GML file.");
    CHECK(error(std::string_view{kRegister}.substr(0, kRegister.size() / 2)) == "The file could not be read to its end.");
    CHECK(tablesOfGml(collection(""))->empty());
    CHECK(read(collection("")).features.empty());
    for (const char* wrong : {"<gml:LineString><gml:posList>7500000 5788000 7500001</gml:posList></gml:LineString>", "<gml:LineString><gml:posList>7500000 a 1 1</gml:posList></gml:LineString>",
                              "<gml:LineString><gml:posList>nan inf 1e300 2</gml:posList></gml:LineString>", "<gml:Curve><gml:segments><gml:Bezier/></gml:segments></gml:Curve>",
                              "<gml:MultiCurve gml:id=\"x\"><gml:curveMember xlink:href=\"#y\"/><gml:curveMember gml:id=\"y\"><gml:Curve><gml:segments xlink:href=\"#y\"/></gml:Curve></gml:curveMember></gml:MultiCurve>"}) {
        const auto set = read(line(wrong));
        CHECK(set.features.empty());
        CHECK(set.leftOut == 1);
    }
}
