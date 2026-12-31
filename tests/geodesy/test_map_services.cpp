// What services of maps say about themselves, and what they are asked for.

#include <pongocad/geodesy/CoordinateSystems.hpp>
#include <pongocad/io/geo/Gml.hpp>
#include <pongocad/io/geo/MapService.hpp>
#include <pongocad/io/geo/PlotSearch.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <set>
#include <format>
#include <string>

using namespace pongocad;
using namespace pongocad::io::geo;
using core::geometry::BoundingBox;
using core::geometry::Vec2;
using Source = MapService::Source;

namespace {

const std::string kWms = R"(<?xml version="1.0" encoding="UTF-8"?>
<WMS_Capabilities version="1.3.0" xmlns="http://www.opengis.net/wms" xmlns:xlink="http://www.w3.org/1999/xlink">
  <Service><Name>WMS</Name><Title>Ewidencja &amp; budynki</Title><Fees>Brak opłat</Fees><AccessConstraints>none</AccessConstraints><MaxWidth>1000</MaxWidth><MaxHeight>4096</MaxHeight></Service>
  <Capability>
    <Request><GetMap><Format>image/jpeg</Format><Format>image/png</Format>
      <DCPType><HTTP><Get><OnlineResource xlink:href="http://mapy.example/cgi?map=a&amp;"/></Get></HTTP></DCPType></GetMap></Request>
    <Layer><Title>Wszystko</Title><CRS>EPSG:2180</CRS><CRS>EPSG:2178</CRS><CRS>CRS:84</CRS>
      <EX_GeographicBoundingBox><westBoundLongitude>14</westBoundLongitude><eastBoundLongitude>24.5</eastBoundLongitude><southBoundLatitude>49</southBoundLatitude><northBoundLatitude>55</northBoundLatitude></EX_GeographicBoundingBox>
      <Attribution><Title>GUGiK</Title></Attribution>
      <Style><Name>default</Name><Title>Zwykły</Title></Style>
      <Layer><Name>dzialki</Name><Title>Działki</Title><CRS>EPSG:3857</CRS></Layer>
      <Layer opaque="1"><Name>orto</Name><Style><Name>a b</Name></Style></Layer>
    </Layer>
  </Capability>
</WMS_Capabilities>)";

std::string tiled(const std::string& operations, const std::string& resource) {
    return R"(<Capabilities xmlns="http://www.opengis.net/wmts/1.0" xmlns:ows="http://www.opengis.net/ows/1.1" xmlns:xlink="http://www.w3.org/1999/xlink" version="1.0.0">
  <ows:ServiceIdentification><ows:Title>Orto</ows:Title></ows:ServiceIdentification>)" + operations + R"(
  <Contents>
    <Layer><ows:Title>Ortofotomapa</ows:Title><ows:Identifier>ORTO</ows:Identifier>
      <Style isDefault="true"><ows:Identifier>default</ows:Identifier></Style><Format>image/jpeg</Format>
      <TileMatrixSetLink><TileMatrixSet>PL</TileMatrixSet><TileMatrixSetLimits>
        <TileMatrixLimits><TileMatrix>PL:1</TileMatrix><MinTileRow>1</MinTileRow><MaxTileRow>2</MaxTileRow><MinTileCol>1</MinTileCol><MaxTileCol>3</MaxTileCol></TileMatrixLimits>
      </TileMatrixSetLimits></TileMatrixSetLink>)" + resource + R"(</Layer>
    <TileMatrixSet><ows:Identifier>PL</ows:Identifier><ows:SupportedCRS>urn:ogc:def:crs:EPSG::2180</ows:SupportedCRS>
      <TileMatrix><ows:Identifier>PL:0</ows:Identifier><ScaleDenominator>3571428.5714285714</ScaleDenominator><TopLeftCorner>850000.0 100000.0</TopLeftCorner>
        <TileWidth>256</TileWidth><TileHeight>256</TileHeight><MatrixWidth>4</MatrixWidth><MatrixHeight>4</MatrixHeight></TileMatrix>
      <TileMatrix><ows:Identifier>PL:1</ows:Identifier><ScaleDenominator>1785714.2857142857</ScaleDenominator><TopLeftCorner>850000.0 100000.0</TopLeftCorner>
        <TileWidth>256</TileWidth><TileHeight>256</TileHeight><MatrixWidth>8</MatrixWidth><MatrixHeight>8</MatrixHeight></TileMatrix>
    </TileMatrixSet>
  </Contents></Capabilities>)";
}

MapService read(const std::string& text, std::string_view asked) {
    auto out = readMapService(text, asked, geodesy::hasNorthFirst);
    INFO(out.error_or("read"));
    REQUIRE(out);
    return *std::move(out);
}

} // namespace

TEST_CASE("A WMS tells its layers with what groups hand down", "[geo][service]") {
    const auto service = read(kWms, "https://mapy.example/cgi?map=a&REQUEST=GetCapabilities");
    CHECK(service.source == Source::Wms);
    CHECK(service.title == "Ewidencja & budynki");
    CHECK(service.terms == "Brak opłat");
    CHECK(service.address == "https://mapy.example/cgi?map=a&"); // encrypted, as it was asked
    CHECK(service.mostPixels == 1000);
    REQUIRE(service.layers.size() == 3);
    CHECK(service.layers[0].name.empty());
    const auto* plots = service.find("dzialki");
    REQUIRE(plots != nullptr);
    CHECK(plots->title == "Działki");
    CHECK(plots->depth == 1);
    CHECK(plots->systems == std::vector<std::string>{"EPSG:2180", "EPSG:2178", "OGC:CRS84", "EPSG:3857"});
    CHECK(plots->format == "image/png");
    CHECK(plots->attribution == "GUGiK");
    CHECK(plots->styles.front().name == "default");
    REQUIRE(plots->degrees);
    CHECK(std::abs(plots->degrees->max.x - 24.5) < 1e-9);
    CHECK(service.find("orto")->format == "image/jpeg");
}

TEST_CASE("Pictures of a WMS are asked for in pieces, with the north first where it is", "[geo][service]") {
    const auto service = read(kWms, "https://mapy.example/cgi?map=a");
    const BoundingBox box{{7500000, 5788000}, {7502000, 5789000}};
    const auto plan = planOfPicture(service, *service.find("dzialki"), {}, "EPSG:2178", true, box, 2000, 1000);
    REQUIRE(plan.pieces.size() == 2); // no more than 1000 pixels at once
    CHECK(plan.pieces[1].x == 1000);
    CHECK(plan.pieces[0].address
          == "https://mapy.example/cgi?map=a&SERVICE=WMS&VERSION=1.3.0&REQUEST=GetMap&LAYERS=dzialki&STYLES=default&CRS=EPSG:2178"
             "&BBOX=5788000,7500000,5789000,7501000&WIDTH=1000&HEIGHT=1000&FORMAT=image%2Fpng&TRANSPARENT=TRUE");
    const auto east = planOfPicture(service, *service.find("orto"), {}, "EPSG:3857", false, box, 100, 50);
    REQUIRE(east.pieces.size() == 1);
    CHECK(east.pieces[0].address.contains("BBOX=7500000,5788000,7502000,5789000&"));
    CHECK(east.pieces[0].address.contains("STYLES=a%20b&"));

    auto tiny = service; // so small pictures that there would be half a million of them
    tiny.mostPixels = 1;
    const auto coarse = planOfPicture(tiny, *tiny.find("dzialki"), {}, "EPSG:2178", true, box, 1000, 500);
    CHECK(coarse.width == 16);
    CHECK(coarse.height == 8);
    CHECK(coarse.pieces.size() == 128);

    auto old = service;
    old.version = "1.1.1";
    const auto before = planOfPicture(old, *old.find("dzialki"), "s", "EPSG:2178", true, box, 100, 50);
    CHECK(before.pieces[0].address.contains("&SRS=EPSG:2178&BBOX=7500000,5788000,"));
}

TEST_CASE("Tiles of a WMTS are chosen by the sharpness and the limits of the layer", "[geo][service]") {
    const auto service = read(tiled(R"(<ows:OperationsMetadata><ows:Operation name="GetTile"><ows:DCP><ows:HTTP><ows:Get xlink:href="https://orto.example/wmts?"/></ows:HTTP></ows:DCP></ows:Operation></ows:OperationsMetadata>)", ""),
                              "https://orto.example/wmts");
    CHECK(service.source == Source::Wmts);
    REQUIRE(service.sets.size() == 1);
    CHECK(service.sets[0].system == "EPSG:2180");
    REQUIRE(service.sets[0].levels.size() == 2);
    CHECK(service.sets[0].levels[0].corner.distanceTo({100000, 850000}) < 1e-6); // it is written with the north first
    CHECK(std::abs(service.sets[0].levels[1].unitsPerPixel - 500.0) < 1e-6);
    const auto* layer = service.find("ORTO");
    REQUIRE(layer != nullptr);
    CHECK(layer->opaque);

    const BoundingBox all{{0, 0}, {1000000, 1000000}};
    const auto fine = planOfTiles(service, *layer, {}, layer->tiles[0], all, 500.0, 1e9);
    CHECK(fine.pieces.size() == 6); // of 64, only those that the layer has
    CHECK(fine.width == 3 * 256);
    CHECK(fine.height == 2 * 256);
    CHECK(fine.box.min.distanceTo({228000, 466000}) < 1e-3);
    CHECK(fine.pieces[0].address
          == "https://orto.example/wmts?SERVICE=WMTS&REQUEST=GetTile&VERSION=1.0.0&LAYER=ORTO&STYLE=default&FORMAT=image%2Fjpeg&TILEMATRIXSET=PL&TILEMATRIX=PL:1&TILEROW=1&TILECOL=1");
    CHECK(planOfTiles(service, *layer, {}, layer->tiles[0], all, 1.0, 1e9).width == fine.width);           // there is nothing finer
    CHECK(planOfTiles(service, *layer, {}, layer->tiles[0], fine.box.inflated(-1.0), 500.0, 5.0 * 65536).pieces.size() == 4); // of the coarser one
    CHECK(planOfTiles(service, *layer, {}, layer->tiles[0], all, 500.0, 65536).pieces.empty());            // too much even of the coarsest
    CHECK(planOfTiles(service, *layer, {}, layer->tiles[0], {{-9e9, -9e9}, {-8e9, -8e9}}, 500.0, 1e9).pieces.empty());
}

TEST_CASE("Tiles come from an address with names in braces too", "[geo][service]") {
    const auto service = read(tiled("", R"(<ResourceURL format="image/jpeg" resourceType="tile" template="https://orto.example/{Style}/{TileMatrixSet}/{TileMatrix}/{TileRow}/{TileCol}.jpg"/>)"),
                              "https://orto.example/1.0.0/WMTSCapabilities.xml");
    const auto* layer = service.find("ORTO");
    REQUIRE(layer != nullptr);
    const auto plan = planOfTiles(service, *layer, {}, layer->tiles[0], {{100001, 849000}, {100002, 849999}}, 1000.0, 1e9);
    REQUIRE(plan.pieces.size() == 1);
    CHECK(plan.pieces[0].address == "https://orto.example/default/PL/PL:0/0/0.jpg");

    const auto web = tileService("https://tile.openstreetmap.org/{z}/{x}/{y}.png");
    CHECK(web.layers.front().attribution.contains("OpenStreetMap"));
    const auto one = planOfTiles(web, web.layers.front(), {}, web.layers.front().tiles.front(), {{2337000, 6841000}, {2337100, 6841100}}, 10.0, 1e9);
    REQUIRE_FALSE(one.pieces.empty());
    CHECK(one.pieces.front().address == "https://tile.openstreetmap.org/14/9147/5395.png");
}

TEST_CASE("Addresses are cleaned of what is asked for", "[geo][service]") {
    CHECK(bareAddress(" https://a.pl/wms?map=x&request=GetCapabilities&LAYERS=y#z ") == "https://a.pl/wms?map=x");
    CHECK(bareAddress("https://a.pl/wms?SERVICE=WMS") == "https://a.pl/wms");
    CHECK(capabilitiesAddress("https://a.pl/wms?map=x&", Source::Wms) == "https://a.pl/wms?map=x&SERVICE=WMS&REQUEST=GetCapabilities");
    CHECK(capabilitiesAddress("https://a.pl/WMTSCapabilities.xml", Source::Wmts) == "https://a.pl/WMTSCapabilities.xml");
}

TEST_CASE("Troubles are told in the words of the server", "[geo][service]") {
    CHECK(troubleToldBy(R"(<?xml version="1.0"?><ServiceExceptionReport version="1.3.0"><ServiceException code="LayerNotDefined"> Nie ma &quot;x&quot; </ServiceException></ServiceExceptionReport>)")
          == "Nie ma \"x\"");
    CHECK(troubleToldBy(R"(<ows:ExceptionReport><ows:Exception exceptionCode="A"><ows:ExceptionText>Brak kafla</ows:ExceptionText></ows:Exception></ows:ExceptionReport>)") == "Brak kafla");
    CHECK(troubleToldBy("\x89PNG\r\n").empty());
    CHECK_FALSE(readMapService("<html><body>404</body></html>", "https://a.pl", geodesy::hasNorthFirst));
    CHECK_FALSE(readMapService("", "https://a.pl", geodesy::hasNorthFirst));
}

namespace {

const char* const kWfs = R"(<?xml version="1.0" encoding="UTF-8"?>
<wfs:WFS_Capabilities version="2.0.0" xmlns:wfs="http://www.opengis.net/wfs/2.0" xmlns:ows="http://www.opengis.net/ows/1.1" xmlns:xlink="http://www.w3.org/1999/xlink">
  <ows:ServiceIdentification><ows:Title>EGiB</ows:Title><ows:Fees>Brak opłat</ows:Fees><ows:AccessConstraints/></ows:ServiceIdentification>
  <ows:OperationsMetadata>
    <ows:Operation name="GetCapabilities"><ows:DCP><ows:HTTP><ows:Get xlink:href="http://egib.example/other?"/></ows:HTTP></ows:DCP></ows:Operation>
    <ows:Operation name="GetFeature"><ows:DCP><ows:HTTP><ows:Get xlink:href="http://egib.example/wfs?language=pol&amp;"/><ows:Post xlink:href="http://egib.example/post"/></ows:HTTP></ows:DCP></ows:Operation>
    <ows:Constraint name="ImplementsResultPaging"><ows:NoValues/><ows:DefaultValue>TRUE</ows:DefaultValue></ows:Constraint>
    <ows:Constraint name="CountDefault"><ows:NoValues/><ows:DefaultValue>1000</ows:DefaultValue></ows:Constraint>
  </ows:OperationsMetadata>
  <wfs:FeatureTypeList><wfs:FeatureType><wfs:Name>ms:dzialki</wfs:Name><wfs:Title>Działki</wfs:Title>
    <wfs:DefaultCRS>urn:ogc:def:crs:EPSG::2180</wfs:DefaultCRS><wfs:OtherCRS>urn:ogc:def:crs:EPSG::2178</wfs:OtherCRS>
    <ows:WGS84BoundingBox><ows:LowerCorner>14 49</ows:LowerCorner><ows:UpperCorner>24.5 55</ows:UpperCorner></ows:WGS84BoundingBox>
  </wfs:FeatureType></wfs:FeatureTypeList>
</wfs:WFS_Capabilities>)";

std::string plotAnswer(const char* id, double north) {
    return std::format(R"(<?xml version='1.0' encoding="UTF-8" ?><wfs:FeatureCollection xmlns:ms="m" xmlns:gml="g" xmlns:wfs="w" numberReturned="1"><wfs:member><ms:dzialki gml:id="{0}"><ms:geom>
        <gml:Polygon srsName="urn:ogc:def:crs:EPSG::2180"><gml:exterior><gml:LinearRing><gml:posList>{1} 637000 {2} 637000 {2} 637010 {1} 637000</gml:posList></gml:LinearRing></gml:exterior></gml:Polygon>
        </ms:geom><ms:ID>{0}</ms:ID></ms:dzialki></wfs:member></wfs:FeatureCollection>)", id, north, north + 10.0);
}

} // namespace

TEST_CASE("A WFS tells its layers and is asked for objects in a box", "[geo][service][wfs]") {
    const auto service = read(kWfs, "https://egib.example/wfs?SERVICE=WFS");
    CHECK(service.source == Source::Wfs);
    CHECK(service.title == "EGiB");
    CHECK(service.terms == "Brak opłat");
    CHECK(service.pages);
    CHECK(service.mostObjects == 1000);
    const auto* plots = service.find("ms:dzialki");
    REQUIRE(plots != nullptr);
    CHECK(plots->title == "Działki");
    CHECK(plots->systems == std::vector<std::string>{"EPSG:2180", "EPSG:2178"});
    REQUIRE(plots->degrees);

    const BoundingBox box{{637000, 486000}, {637500, 486400}};
    CHECK(addressOfObjects(service, *plots, "EPSG:2180", geodesy::hasNorthFirst, box, 1000, 500)
          == "https://egib.example/wfs?language=pol&SERVICE=WFS&VERSION=2.0.0&REQUEST=GetFeature&TYPENAMES=ms:dzialki&SRSNAME=urn:ogc:def:crs:EPSG::2180"
             "&BBOX=486000,637000,486400,637500,urn:ogc:def:crs:EPSG::2180&COUNT=500&STARTINDEX=1000");

    auto old = service;
    old.version = "1.0.0";
    old.layers.front().ownSystem = "EPSG:2180";
    CHECK(addressOfObjects(old, old.layers.front(), "EPSG:2180", geodesy::hasNorthFirst, box, 0, 500)
          == "https://egib.example/wfs?language=pol&SERVICE=WFS&VERSION=1.0.0&REQUEST=GetFeature&TYPENAME=ms:dzialki&BBOX=637000,486000,637500,486400&MAXFEATURES=500");
    CHECK(capabilitiesAddress("https://a.pl/ows", Source::Wfs) == "https://a.pl/ows?SERVICE=WFS&REQUEST=GetCapabilities");
    CHECK(bareAddress("https://a.pl/ows?map=x&service=WFS&TYPENAMES=a&COUNT=5") == "https://a.pl/ows?map=x");
}

TEST_CASE("An old WFS tells the same in its own way", "[geo][service][wfs]") {
    const auto service = read(R"(<WFS_Capabilities version="1.0.0"><Service><Name>WFS</Name><Title>Powiat</Title></Service>
        <Capability><Request><GetFeature><DCPType><HTTP><Get onlineResource="https://powiat.example/ows?"/></HTTP></DCPType><DCPType><HTTP><Post onlineResource="https://powiat.example/post"/></HTTP></DCPType></GetFeature></Request></Capability>
        <FeatureTypeList><FeatureType><Name>budynki</Name><SRS>EPSG:2178</SRS><LatLongBoundingBox minx="20" miny="52" maxx="21" maxy="53"/></FeatureType></FeatureTypeList></WFS_Capabilities>)",
                              "https://powiat.example/ows");
    CHECK(service.title == "Powiat");
    CHECK(service.address == "https://powiat.example/ows?");
    CHECK_FALSE(service.pages);
    REQUIRE(service.layers.size() == 1);
    CHECK(service.layers[0].ownSystem == "EPSG:2178");
    CHECK(service.layers[0].degrees);
}

TEST_CASE("Answers in parts are read as one", "[geo][service][wfs]") {
    const auto one = plotAnswer("a", 486000.0);
    const auto two = plotAnswer("b", 486100.0);
    CHECK(objectsIn(one) == 1);
    CHECK(objectsIn("<wfs:FeatureCollection numberReturned=\"0\"></wfs:FeatureCollection>") == 0);
    CHECK_FALSE(objectsIn("<ows:ExceptionReport/>"));
    CHECK_FALSE(objectsIn("nic"));
    const auto northFirst = [](const std::string& system, bool byStandard, const core::geometry::Vec2& first) { return geodesy::isNorthFirst(system, byStandard, first); };
    const auto all = readGml(joinedAnswers({one, two}, "EPSG:2180"), {}, northFirst);
    REQUIRE(all);
    CHECK(all->system == "EPSG:2180");
    REQUIRE(all->features.size() == 2);
    CHECK(all->features[1].parts.front().front().distanceTo({637000, 486100}) < 1e-6);
    const auto none = readGml(joinedAnswers({"<wfs:FeatureCollection/>"}, "EPSG:2180"), {}, northFirst);
    REQUIRE(none);
    CHECK(none->features.empty());
}

TEST_CASE("Plots found by their numbers are read with their outlines", "[geo][service][plots]") {
    CHECK(addressOfPlots("https://uldk.example/", " Krzewina 134/2 ").contains("?request=GetParcelByIdOrNr&id=Krzewina%20134%2F2&"));
    const PlotNames names{"Id", "Number", "District", "Commune", "County", "Voivodeship"};
    const auto found = readPlots("2\nSRID=2180;POLYGON((0 0,10 0,10 10,0 10,0 0),(2 2,4 2,4 4,2 2))|0225.134|134|Krzewina|Bogatynia|powiat|dolnośląskie\n"
                                 "SRID=2180;MULTIPOLYGON(((20 0,30 0,30 10,20 0)),((40 0,50 0,50 10,40 0)))|0226.134|134|Krzewina|Inna|powiat|dolnośląskie\nzly|1|2\n\n", names);
    REQUIRE(found);
    REQUIRE(found->features.size() == 2);
    CHECK(found->leftOut == 1);
    CHECK(found->features[0].parts.size() == 2);
    CHECK(found->features[0].parts[0].size() == 4);
    CHECK(found->features[1].parts.size() == 2);
    CHECK(found->features[0].values == std::vector<std::string>{"0225.134", "134", "Krzewina", "Bogatynia", "powiat", "dolnośląskie"});
    const auto none = readPlots("-1 brak wyników\n", names);
    REQUIRE(none);
    CHECK(none->features.empty());
    CHECK(readPlots("-1 błędny format", names).error() == "błędny format");
    CHECK_FALSE(readPlots("<html>", names));
    CHECK_FALSE(readPlots("", names));
}
