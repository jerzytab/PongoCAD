// Files of maps. The first byte tells which one; a shapefile and its table are cut out of the rest.
#include "../../src/io/geo/src/Binary.hpp"

#include <pongocad/io/geo/Gml.hpp>
#include <pongocad/io/geo/MapService.hpp>
#include <pongocad/io/geo/PlotSearch.hpp>
#include <pongocad/io/geo/PlacedMap.hpp>

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace {

/// What a service says of itself, and what it would be asked for.
void useService(std::string_view text) {
    using namespace pongocad::io::geo;
    static_cast<void>(troubleToldBy(text));
    static_cast<void>(objectsIn(text));
    const auto service = readMapService(text, "https://a.example/b?c=d", [](const std::string& system) { return system.ends_with('0'); });
    if (!service) {
        return;
    }
    const pongocad::core::geometry::BoundingBox box{{100000, 200000}, {101000, 200500}};
    std::size_t left = 20;
    for (const auto& layer : service->layers) {
        if (left-- == 0) {
            return;
        }
        static_cast<void>(planOfPicture(*service, layer, {}, "EPSG:2180", true, box, 1000, 500));
        for (const auto& system : layer.systems) {
            static_cast<void>(addressOfObjects(*service, layer, system, [](const std::string& one) { return one.ends_with('0'); }, box, 0, 1000));
            break;
        }
        for (const auto& tiles : layer.tiles) {
            static_cast<void>(planOfTiles(*service, layer, {}, tiles, box, 1.0, 16e6));
        }
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace pongocad::io::geo;
    if (size < 3) {
        return 0;
    }
    const std::string_view all{reinterpret_cast<const char*>(data), size};
    std::expected<FeatureSet, std::string> read;
    if (all.front() == 'S') {
        const std::size_t shapes = static_cast<std::size_t>(data[1]) * 256 + data[2];
        const auto rest = all.substr(3);
        read = readShapeFile({.shp = rest.substr(0, shapes), .dbf = shapes < rest.size() ? rest.substr(shapes) : std::string_view{}});
    } else if (all.starts_with("GP")) { // one shape of a GeoPackage; the database itself is left to SQLite
        FeatureSet one;
        one.features = shapesIn(all, one.leftOut);
        for (const auto& feature : one.features) {
            static_cast<void>(binaryOf(feature, 2178, true));
        }
        read = std::move(one);
    } else if (all.front() == '<') {
        useService(all);
        const auto kinds = tablesOfGml(all);
        static_cast<void>(systemOfGml(all, {}));
        read = readGml(objectsIn(all) ? joinedAnswers({all, all}, "EPSG:2180") : std::string{all}, {}, [](const std::string&, bool byStandard, const auto&) { return byStandard; });
    } else if (all.front() == '-' || (all.front() >= '0' && all.front() <= '9')) {
        read = readPlots(all, {"a", "b", "c", "d", "e", "f"});
    } else {
        read = readGeoJson(all);
    }
    if (read) {
        const PlacedMap map{std::move(*read), [](const auto& p) { return std::optional{p}; }};
        static_cast<void>(map.near({}, 10.0));
        for (const auto i : map.at({1.0, 1.0}, 1.0)) {
            static_cast<void>(objectsOf(map.features()[i]));
        }
    }
    return 0;
}
