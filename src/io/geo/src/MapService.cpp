#include <pongocad/io/geo/MapService.hpp>

#include "Addresses.hpp"
#include "FieldNames.hpp"
#include "SystemNames.hpp"
#include "Xml.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <functional>
#include <iterator>
#include <utility>

namespace pongocad::io::geo {

namespace {

using core::geometry::BoundingBox;
using core::geometry::Vec2;
using Source = MapService::Source;
using Parameters = std::vector<std::pair<std::string_view, std::string>>;

constexpr std::string_view kSpaces{" \t\r\n"};
constexpr std::size_t kMostLayers = 20'000;
constexpr std::size_t kMostLevels = 64;
constexpr int kDeepest = 32;

XmlElement child(const XmlElement& element, std::string_view name) noexcept {
    XmlElement out;
    eachChild(element.inside, [&](const XmlElement& one) {
        if (one.name == name) {
            out = one;
        }
        return one.name != name;
    });
    return out;
}

XmlElement at(XmlElement element, std::initializer_list<std::string_view> path) noexcept {
    for (const auto name : path) {
        element = child(element, name);
    }
    return element;
}

template <typename Visit>
void each(const XmlElement& element, std::string_view name, Visit visit) {
    eachChild(element.inside, [&](const XmlElement& one) {
        if (one.name == name) {
            visit(one);
        }
        return true;
    });
}

std::vector<double> numbersIn(std::string_view text) {
    std::vector<double> out;
    for (auto from = text.find_first_not_of(kSpaces); from != std::string_view::npos; from = text.find_first_not_of(kSpaces, from)) {
        double value = 0.0;
        const auto read = std::from_chars(text.data() + from, text.data() + text.size(), value);
        if (read.ec != std::errc{} || !std::isfinite(value)) {
            return {};
        }
        out.push_back(value);
        from = static_cast<std::size_t>(read.ptr - text.data());
    }
    return out;
}

std::optional<double> numberIn(std::string_view text) {
    const auto all = numbersIn(text);
    return all.size() == 1 ? std::optional{all.front()} : std::nullopt;
}

/// 0 for what is no whole number of a sensible size.
std::int64_t wholeIn(std::string_view text) {
    constexpr double kMost = 1e12;
    const double value = numberIn(text).value_or(0.0);
    return value > 0.0 && value < kMost ? static_cast<std::int64_t>(value) : 0;
}

std::optional<BoundingBox> boxOf(std::optional<double> west, std::optional<double> south, std::optional<double> east, std::optional<double> north) {
    if (!west || !south || !east || !north || *west >= *east || *south >= *north) {
        return std::nullopt;
    }
    return BoundingBox{{*west, *south}, {*east, *north}};
}

bool sameWord(std::string_view a, std::string_view b) noexcept {
    return isSameName(a, b);
}

/// The address without parameters for which `drops(name)`.
template <typename Drops>
std::string without(std::string_view address, Drops drops) {
    address = address.substr(0, address.find('#'));
    const auto question = address.find('?');
    if (question == std::string_view::npos) {
        return std::string{address};
    }
    std::string out{address.substr(0, question)};
    char before = '?';
    for (auto rest = address.substr(question + 1); !rest.empty();) {
        const auto end = std::min(rest.find('&'), rest.size());
        const auto one = rest.substr(0, end);
        rest.remove_prefix(std::min(end + 1, rest.size()));
        if (!one.empty() && !drops(one.substr(0, one.find('=')))) {
            out += std::exchange(before, '&');
            out += one;
        }
    }
    return out;
}

std::string withParameters(std::string_view address, const Parameters& parameters) {
    auto out = without(address, [&](std::string_view name) { return std::ranges::any_of(parameters, [&](const auto& one) { return sameWord(one.first, name); }); });
    char before = out.contains('?') ? '&' : '?';
    for (const auto& [name, value] : parameters) {
        out += std::exchange(before, '&');
        out += std::format("{}={}", name, encodedInAddress(value));
    }
    return out;
}

std::string_view hostOf(std::string_view address) noexcept {
    const auto scheme = address.find("://");
    const auto rest = scheme == std::string_view::npos ? std::string_view{} : address.substr(scheme + 3);
    return rest.substr(0, rest.find_first_of("/?#"));
}

/// Servers behind others often give the address by which they know themselves, without encryption.
std::string reached(std::string address, std::string_view asked) {
    if (address.empty()) {
        return bareAddress(asked);
    }
    const bool sameHost = sameWord(hostOf(address), hostOf(asked));
    if (sameHost && address.starts_with("http://") && asked.starts_with("https://")) {
        address.replace(0, 4, "https");
    }
    return address;
}

class Reader {
public:
    Reader(std::string_view text, std::string_view asked, const HasNorthFirst& hasNorthFirst)
        : letters_{lettersOfXml(text)}, asked_{asked}, hasNorthFirst_{hasNorthFirst} {}

    std::expected<MapService, std::string> read(std::string_view text) {
        const auto root = takeElement(text);
        if (root && (root->name == "WMS_Capabilities" || root->name == "WMT_MS_Capabilities")) {
            readWms(*root);
        } else if (root && root->name == "Capabilities") {
            readWmts(*root);
        } else if (root && root->name == "WFS_Capabilities") {
            readWfs(*root);
        } else {
            return std::unexpected{"There is no map service at this address."};
        }
        if (std::ranges::none_of(out_.layers, [](const ServiceLayer& layer) { return !layer.name.empty(); })) {
            return std::unexpected{"This service has no maps that can be shown."};
        }
        return std::move(out_);
    }

private:
    std::string text(const XmlElement& element) const { return xmlText(element.inside, letters_); }
    std::string link(const XmlElement& element) const { return xmlText(attribute(element, "href"), letters_); }

    std::string termsOf(const XmlElement& about) const {
        std::string out;
        for (const char* const name : {"Fees", "AccessConstraints"}) {
            const auto one = text(child(about, name));
            if (!one.empty() && !sameWord(one, "none")) {
                out += (out.empty() ? "" : "\n") + one;
            }
        }
        return out;
    }

    void readWms(const XmlElement& root) {
        out_.source = Source::Wms;
        out_.version = std::string{attribute(root, "version")};
        const auto about = child(root, "Service");
        out_.title = text(child(about, "Title"));
        out_.terms = termsOf(about);
        const auto width = wholeIn(child(about, "MaxWidth").inside);
        const auto height = wholeIn(child(about, "MaxHeight").inside);
        constexpr std::int64_t kLarge = 1 << 20;
        out_.mostPixels = static_cast<int>(std::min({kLarge, width > 0 ? width : kLarge, height > 0 ? height : kLarge}));
        const auto capability = child(root, "Capability");
        const auto map = at(capability, {"Request", "GetMap"});
        out_.address = reached(link(at(map, {"DCPType", "HTTP", "Get", "OnlineResource"})), asked_);
        each(map, "Format", [&](const XmlElement& format) { formats_.push_back(text(format)); });
        each(capability, "Layer", [&](const XmlElement& layer) { addWmsLayer(layer, {}, 0); });
    }

    void addWmsLayer(const XmlElement& element, ServiceLayer layer, int depth) { // `layer` comes with what groups hand down
        if (out_.layers.size() >= kMostLayers || depth > kDeepest) {
            return;
        }
        layer.name = text(child(element, "Name"));
        layer.title = text(child(element, "Title"));
        layer.title = layer.title.empty() ? layer.name : layer.title;
        layer.depth = depth;
        if (const auto opaque = attribute(element, "opaque"); !opaque.empty()) {
            layer.opaque = opaque == "1" || opaque == "true";
        }
        layer.format = formatOf(layer.opaque);
        for (const char* const name : {"CRS", "SRS"}) {
            each(element, name, [&](const XmlElement& system) { addSystems(layer.systems, text(system)); });
        }
        std::vector<ServiceStyle> styles;
        each(element, "Style", [&](const XmlElement& style) { styles.push_back({text(child(style, "Name")), text(child(style, "Title"))}); });
        layer.styles = styles.empty() ? layer.styles : std::move(styles);
        if (const auto credit = text(at(element, {"Attribution", "Title"})); !credit.empty()) {
            layer.attribution = credit;
        }
        const auto box = child(element, "EX_GeographicBoundingBox");
        const auto old = child(element, "LatLonBoundingBox");
        const auto side = [&](std::string_view name) { return numberIn(child(box, name).inside); };
        const auto oldSide = [&](std::string_view name) { return numberIn(attribute(old, name)); };
        auto place = boxOf(side("westBoundLongitude"), side("southBoundLatitude"), side("eastBoundLongitude"), side("northBoundLatitude"));
        place = place ? place : boxOf(oldSide("minx"), oldSide("miny"), oldSide("maxx"), oldSide("maxy"));
        layer.degrees = place ? place : layer.degrees;
        out_.layers.push_back(layer);
        each(element, "Layer", [&](const XmlElement& inner) { addWmsLayer(inner, layer, depth + 1); });
    }

    /// Old services list several in one element.
    static void addSystems(std::vector<std::string>& systems, std::string_view names) {
        while (!names.empty()) {
            const auto end = std::min(names.find_first_of(kSpaces), names.size());
            auto name = names.substr(0, end) == "CRS:84" ? std::string{"OGC:CRS84"} : systemNamed(names.substr(0, end));
            constexpr std::size_t kMost = 10'000;
            if (!name.empty() && systems.size() < kMost && !std::ranges::contains(systems, name)) {
                systems.push_back(std::move(name));
            }
            names.remove_prefix(std::min(end + 1, names.size()));
        }
    }

    /// Photos are smaller in JPEG, and nothing shows through them; others need PNG to be transparent.
    std::string formatOf(bool opaque) const {
        const auto wanted = opaque ? std::to_array<std::string_view>({"image/jpeg", "image/png", "image/webp", "image/gif"})
                                   : std::to_array<std::string_view>({"image/png", "image/webp", "image/gif", "image/jpeg"});
        for (const auto one : wanted) {
            if (std::ranges::contains(formats_, one)) {
                return std::string{one};
            }
        }
        const auto png = std::ranges::find_if(formats_, [](const std::string& one) { return one.starts_with("image/png"); });
        return png != formats_.end() ? *png : "image/png";
    }

    void readWmts(const XmlElement& root) {
        out_.source = Source::Wmts;
        out_.version = "1.0.0";
        const auto about = child(root, "ServiceIdentification");
        out_.title = text(child(about, "Title"));
        out_.terms = termsOf(about);
        out_.address = reached(tileAddress(child(root, "OperationsMetadata")), asked_);
        const auto contents = child(root, "Contents");
        each(contents, "TileMatrixSet", [&](const XmlElement& set) { addSet(set); });
        each(contents, "Layer", [&](const XmlElement& layer) { addTiledLayer(layer); });
    }

    void readWfs(const XmlElement& root) {
        out_.source = Source::Wfs;
        out_.version = std::string{attribute(root, "version")};
        const auto about = child(root, "ServiceIdentification");
        const auto old = child(root, "Service");
        out_.title = text(child(about.name.empty() ? old : about, "Title"));
        out_.terms = termsOf(about.name.empty() ? old : about);
        const auto operations = child(root, "OperationsMetadata");
        std::string address;
        each(operations, "Operation", [&](const XmlElement& operation) {
            if (attribute(operation, "name") == "GetFeature") {
                address = link(at(operation, {"DCP", "HTTP", "Get"}));
            }
        });
        if (operations.name.empty()) { // of version 1.0
            each(at(root, {"Capability", "Request", "GetFeature"}), "DCPType", [&](const XmlElement& way) {
                const auto one = xmlText(attribute(at(way, {"HTTP", "Get"}), "onlineResource"), letters_);
                address = one.empty() ? address : one;
            });
        }
        out_.address = reached(std::move(address), asked_);
        const auto limit = [&](const XmlElement& one) {
            const auto name = attribute(one, "name");
            const auto value = text(child(one, "DefaultValue"));
            if (name == "CountDefault" || name == "DefaultMaxFeatures") {
                const auto told = value.empty() ? text(child(one, "Value")) : value;
                out_.mostObjects = static_cast<std::size_t>(wholeIn(told));
            } else if (name == "ImplementsResultPaging") {
                out_.pages = sameWord(value, "true");
            }
        };
        each(operations, "Constraint", limit);
        each(operations, "Operation", [&](const XmlElement& operation) {
            if (attribute(operation, "name") == "GetFeature") {
                each(operation, "Constraint", limit);
            }
        });
        each(child(root, "FeatureTypeList"), "FeatureType", [&](const XmlElement& type) { addObjects(type); });
    }

    void addObjects(const XmlElement& type) {
        ServiceLayer layer{.name = text(child(type, "Name")), .title = text(child(type, "Title"))};
        layer.title = layer.title.empty() ? layer.name : layer.title;
        for (const char* const name : {"DefaultCRS", "DefaultSRS", "SRS", "OtherCRS", "OtherSRS"}) {
            each(type, name, [&](const XmlElement& system) {
                const auto written = text(system);
                layer.ownSystem = layer.ownSystem.empty() ? written : layer.ownSystem;
                addSystems(layer.systems, written);
            });
        }
        const auto box = child(type, "WGS84BoundingBox");
        const auto lower = numbersIn(child(box, "LowerCorner").inside);
        const auto upper = numbersIn(child(box, "UpperCorner").inside);
        if (lower.size() == 2 && upper.size() == 2) {
            layer.degrees = boxOf(lower[0], lower[1], upper[0], upper[1]);
        }
        const auto old = child(type, "LatLongBoundingBox");
        const auto side = [&](std::string_view name) { return numberIn(attribute(old, name)); };
        layer.degrees = layer.degrees ? layer.degrees : boxOf(side("minx"), side("miny"), side("maxx"), side("maxy"));
        if (!layer.name.empty() && !layer.systems.empty() && out_.layers.size() < kMostLayers) {
            out_.layers.push_back(std::move(layer));
        }
    }

    std::string tileAddress(const XmlElement& operations) const {
        std::string out;
        each(operations, "Operation", [&](const XmlElement& operation) {
            if (attribute(operation, "name") == "GetTile") {
                each(at(operation, {"DCP", "HTTP"}), "Get", [&](const XmlElement& get) {
                    const bool withParameters = !get.inside.contains("Encoding") || get.inside.contains("KVP");
                    out = out.empty() && withParameters ? link(get) : out;
                });
            }
        });
        return out;
    }

    void addSet(const XmlElement& element) {
        const auto crs = text(child(element, "SupportedCRS"));
        TileSet set{text(child(element, "Identifier")), systemNamed(crs), {}};
        if (set.system == "EPSG:900913" || set.system == "EPSG:102100") { // names from before it had a number
            set.system = "EPSG:3857";
        }
        const bool degrees = set.system == "OGC:CRS84" || set.system == "EPSG:4326" || set.system == "EPSG:4258";
        // Not guessed from the numbers, as of GML: a corner often lies far from where the system is used.
        const bool northFirst = isByStandard(crs) && hasNorthFirst_(set.system);
        each(element, "TileMatrix", [&](const XmlElement& matrix) {
            constexpr double kPixel = 0.00028; // metres, by the standard
            constexpr double kMetresInDegree = 6378137.0 * 3.14159265358979323846 / 180.0;
            const auto corner = numbersIn(child(matrix, "TopLeftCorner").inside);
            TileLevel level{.name = text(child(matrix, "Identifier"))};
            level.unitsPerPixel = numberIn(child(matrix, "ScaleDenominator").inside).value_or(0.0) * kPixel / (degrees ? kMetresInDegree : 1.0);
            level.columns = wholeIn(child(matrix, "MatrixWidth").inside);
            level.rows = wholeIn(child(matrix, "MatrixHeight").inside);
            const auto width = wholeIn(child(matrix, "TileWidth").inside);
            const auto height = wholeIn(child(matrix, "TileHeight").inside);
            constexpr std::int64_t kLargest = 4096;
            if (corner.size() != 2 || !(level.unitsPerPixel > 0.0) || level.columns < 1 || level.rows < 1 || width < 1 || height < 1 || width > kLargest || height > kLargest
                || set.levels.size() >= kMostLevels) {
                return;
            }
            level.tileWidth = static_cast<int>(width);
            level.tileHeight = static_cast<int>(height);
            const Vec2 written{corner[0], corner[1]};
            level.corner = northFirst ? Vec2{written.y, written.x} : written;
            set.levels.push_back(std::move(level));
        });
        std::ranges::stable_sort(set.levels, std::greater{}, &TileLevel::unitsPerPixel);
        if (!set.levels.empty()) {
            out_.sets.push_back(std::move(set));
        }
    }

    void addTiledLayer(const XmlElement& element) {
        ServiceLayer layer{.name = text(child(element, "Identifier")), .title = text(child(element, "Title"))};
        layer.title = layer.title.empty() ? layer.name : layer.title;
        formats_.clear();
        each(element, "Format", [&](const XmlElement& format) { formats_.push_back(text(format)); });
        layer.format = formatOf(false);
        layer.opaque = layer.format == "image/jpeg";
        each(element, "Style", [&](const XmlElement& style) {
            const ServiceStyle one{text(child(style, "Identifier")), text(child(style, "Title"))};
            layer.styles.insert(attribute(style, "isDefault") == "true" ? layer.styles.begin() : layer.styles.end(), one);
        });
        const auto box = child(element, "WGS84BoundingBox");
        const auto lower = numbersIn(child(box, "LowerCorner").inside);
        const auto upper = numbersIn(child(box, "UpperCorner").inside);
        if (lower.size() == 2 && upper.size() == 2) {
            layer.degrees = boxOf(lower[0], lower[1], upper[0], upper[1]);
        }
        each(element, "TileMatrixSetLink", [&](const XmlElement& one) {
            LayerTiles tiles{text(child(one, "TileMatrixSet")), {}};
            each(child(one, "TileMatrixSetLimits"), "TileMatrixLimits", [&](const XmlElement& limits) {
                const auto number = [&](std::string_view name) { return wholeIn(child(limits, name).inside); };
                if (tiles.ranges.size() < kMostLevels) {
                    tiles.ranges.push_back({text(child(limits, "TileMatrix")), {number("MinTileCol"), number("MaxTileCol"), number("MinTileRow"), number("MaxTileRow")}});
                }
            });
            if (std::ranges::contains(out_.sets, tiles.set, &TileSet::name)) {
                layer.tiles.push_back(std::move(tiles));
            }
        });
        each(element, "ResourceURL", [&](const XmlElement& one) {
            if (attribute(one, "resourceType") == "tile" && (layer.address.empty() || attribute(one, "format") == layer.format)) {
                layer.address = reached(xmlText(attribute(one, "template"), letters_), asked_);
            }
        });
        each(element, "Dimension", [&](const XmlElement& one) { // the time of the map, for one; as the service proposes
            fill(layer.address, text(child(one, "Identifier")), text(child(one, "Default")));
        });
        if (!layer.name.empty() && !layer.tiles.empty() && out_.layers.size() < kMostLayers) {
            out_.layers.push_back(std::move(layer));
        }
    }

public:
    /// Puts a value in place of a name in braces, in letters of any size.
    static void fill(std::string& address, std::string_view name, std::string_view value) {
        for (auto open = address.find('{'); open != std::string::npos; open = address.find('{', open + 1)) {
            const auto close = address.find('}', open);
            if (close == std::string::npos) {
                return;
            }
            if (sameWord(std::string_view{address}.substr(open + 1, close - open - 1), name)) {
                const auto written = encodedInAddress(value);
                address.replace(open, close - open + 1, written);
                open += written.empty() ? 0 : written.size() - 1;
            }
        }
    }

private:
    Letters letters_;
    std::string_view asked_;
    const HasNorthFirst& hasNorthFirst_;
    MapService out_{};
    std::vector<std::string> formats_{};
};

/// Which tiles of a level lie in a box.
TileRange rangeIn(const TileLevel& level, const LayerTiles& tiles, const BoundingBox& box) {
    const double width = level.unitsPerPixel * level.tileWidth;
    const double height = level.unitsPerPixel * level.tileHeight;
    const auto number = [](double value, std::int64_t count) {
        return static_cast<std::int64_t>(std::clamp(std::floor(value), -1.0, static_cast<double>(count)));
    };
    TileRange out{number((box.min.x - level.corner.x) / width, level.columns), number((box.max.x - level.corner.x) / width, level.columns),
                  number((level.corner.y - box.max.y) / height, level.rows), number((level.corner.y - box.min.y) / height, level.rows)};
    TileRange has{0, level.columns - 1, 0, level.rows - 1};
    if (const auto known = std::ranges::find(tiles.ranges, level.name, &std::pair<std::string, TileRange>::first); known != tiles.ranges.end()) {
        const auto& r = known->second;
        has = {std::max(has.firstColumn, r.firstColumn), std::min(has.lastColumn, r.lastColumn), std::max(has.firstRow, r.firstRow), std::min(has.lastRow, r.lastRow)};
    }
    return {std::max(out.firstColumn, has.firstColumn), std::min(out.lastColumn, has.lastColumn), std::max(out.firstRow, has.firstRow), std::min(out.lastRow, has.lastRow)};
}

std::string tileAddress(const MapService& service, const ServiceLayer& layer, std::string_view style, const TileSet& set, const TileLevel& level, std::int64_t column,
                        std::int64_t row) {
    if (layer.address.empty()) {
        return withParameters(service.address, {{"SERVICE", "WMTS"}, {"REQUEST", "GetTile"}, {"VERSION", service.version}, {"LAYER", layer.name}, {"STYLE", std::string{style}},
                                                {"FORMAT", layer.format}, {"TILEMATRIXSET", set.name}, {"TILEMATRIX", level.name}, {"TILEROW", std::to_string(row)},
                                                {"TILECOL", std::to_string(column)}});
    }
    auto out = layer.address;
    const auto columnText = std::to_string(column);
    const auto rowText = std::to_string(row);
    const auto fromBelow = std::to_string(level.rows - 1 - row);
    for (const auto& [name, value] : std::to_array<std::pair<std::string_view, std::string_view>>(
             {{"TileMatrixSet", set.name}, {"TileMatrix", level.name}, {"TileRow", rowText}, {"TileCol", columnText}, {"Style", style}, {"z", level.name}, {"x", columnText},
              {"y", rowText}, {"-y", fromBelow}, {"s", "a"}})) {
        Reader::fill(out, name, value);
    }
    return out;
}

/// The one that is asked for, or the first one.
std::string styleOr(std::string_view style, const ServiceLayer& layer) {
    return !style.empty() || layer.styles.empty() ? std::string{style} : layer.styles.front().name;
}

} // namespace

std::string encodedInAddress(std::string_view text) {
    constexpr std::string_view kPlain{"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~:,"};
    std::string out;
    for (const char c : text) {
        out += kPlain.contains(c) ? std::string{c} : std::format("%{:02X}", static_cast<unsigned char>(c));
    }
    return out;
}

const ServiceLayer* MapService::find(std::string_view layer) const noexcept {
    const auto found = std::ranges::find(layers, layer, &ServiceLayer::name);
    return found != layers.end() ? &*found : nullptr;
}

std::string bareAddress(std::string_view address) {
    constexpr auto kAsked = std::to_array<std::string_view>({"SERVICE", "REQUEST", "VERSION", "LAYERS", "LAYER", "STYLES", "STYLE", "CRS", "SRS", "BBOX", "WIDTH", "HEIGHT", "FORMAT",
                                                             "TRANSPARENT", "EXCEPTIONS", "TILEMATRIXSET", "TILEMATRIX", "TILEROW", "TILECOL", "TYPENAME", "TYPENAMES", "SRSNAME", "COUNT", "MAXFEATURES", "STARTINDEX",
                                                             "OUTPUTFORMAT", "RESULTTYPE", "ACCEPTVERSIONS"});
    const auto from = address.find_first_not_of(kSpaces);
    address = from == std::string_view::npos ? std::string_view{} : address.substr(from, address.find_last_not_of(kSpaces) - from + 1);
    return without(address, [&](std::string_view name) { return std::ranges::any_of(kAsked, [&](std::string_view one) { return sameWord(one, name); }); });
}

std::string capabilitiesAddress(std::string_view address, Source source) {
    if (address.substr(0, address.find('?')).ends_with(".xml")) { // the answer itself, kept as a file
        return std::string{address};
    }
    return withParameters(address, {{"SERVICE", source == Source::Wmts ? "WMTS" : source == Source::Wfs ? "WFS" : "WMS"}, {"REQUEST", "GetCapabilities"}});
}

std::expected<MapService, std::string> readMapService(std::string_view text, std::string_view asked, const HasNorthFirst& hasNorthFirst) {
    return Reader{text, asked, hasNorthFirst}.read(text);
}

std::string troubleToldBy(std::string_view answer) {
    const auto letters = lettersOfXml(answer);
    constexpr std::size_t kLongest = 300;
    int tags = 0;
    while (const auto tag = takeTag(answer)) {
        if (tag->name == "ServiceException" || tag->name == "ExceptionText") {
            auto told = xmlText(answer.substr(0, answer.find("</")), letters);
            if (told.size() > kLongest) {
                const auto space = told.rfind(' ', kLongest);
                told.resize(space == std::string::npos ? 0 : space);
            }
            return told;
        }
        if (++tags > 8) { // a report has it near its beginning
            break;
        }
    }
    return {};
}

MapService tileService(std::string_view address) {
    constexpr double kEdge = 20037508.342789244;
    constexpr int kTile = 256;
    constexpr int kFinest = 19;
    TileSet set{"web", "EPSG:3857", {}};
    for (int i = 0; i <= kFinest; ++i) {
        const std::int64_t count = std::int64_t{1} << i;
        set.levels.push_back({std::to_string(i), 2.0 * kEdge / kTile / static_cast<double>(count), {-kEdge, kEdge}, kTile, kTile, count, count});
    }
    MapService out{.source = Source::Tiles, .title = std::string{hostOf(address)}, .address = std::string{address}};
    ServiceLayer layer{.name = "tiles", .title = out.title, .opaque = true, .degrees = BoundingBox{{-180, -85}, {180, 85}}};
    if (hostOf(address).ends_with("openstreetmap.org")) {
        layer.title = "OpenStreetMap";
        layer.attribution = "© OpenStreetMap contributors";
    }
    layer.tiles = {{set.name, {}}};
    layer.address = out.address;
    out.layers = {std::move(layer)};
    out.sets = {std::move(set)};
    return out;
}

PicturePlan planOfPicture(const MapService& service, const ServiceLayer& layer, std::string_view style, const std::string& system, bool northFirst, const BoundingBox& box,
                          int width, int height) {
    PicturePlan out{box, width, height, {}};
    if (width < 1 || height < 1 || !box.isValid()) {
        return out;
    }
    constexpr int kLargest = 2048; // many servers are slow or refuse beyond that, also when they do not say so
    const int side = service.mostPixels > 0 ? std::min(kLargest, service.mostPixels) : kLargest;
    constexpr int kMostInRow = 16; // a server that gives only tiny pictures is not asked thousands of times: the map is coarser
    if (const int longer = std::max(width, height); longer > side * kMostInRow) {
        const double shrink = static_cast<double>(side * kMostInRow) / longer;
        width = std::max(1, static_cast<int>(width * shrink));
        height = std::max(1, static_cast<int>(height * shrink));
        out.width = width;
        out.height = height;
    }
    const bool isNew = service.version.starts_with("1.3");
    for (int y = 0; y < height; y += side) {
        for (int x = 0; x < width; x += side) {
            PicturePiece piece{{}, x, y, std::min(side, width - x), std::min(side, height - y)};
            const auto across = [&](int at) { return box.min.x + box.width() * at / width; };
            const auto up = [&](int at) { return box.max.y - box.height() * at / height; };
            const std::array corners{across(x), up(y + piece.height), across(x + piece.width), up(y)};
            const auto written = isNew && northFirst ? std::format("{},{},{},{}", corners[1], corners[0], corners[3], corners[2])
                                                     : std::format("{},{},{},{}", corners[0], corners[1], corners[2], corners[3]);
            piece.address = withParameters(service.address, {{"SERVICE", "WMS"}, {"VERSION", isNew ? "1.3.0" : service.version.empty() ? "1.1.1" : service.version}, {"REQUEST", "GetMap"},
                                                             {"LAYERS", layer.name}, {"STYLES", styleOr(style, layer)}, {isNew ? "CRS" : "SRS", system == "OGC:CRS84" ? "CRS:84" : system},
                                                             {"BBOX", written}, {"WIDTH", std::to_string(piece.width)}, {"HEIGHT", std::to_string(piece.height)}, {"FORMAT", layer.format},
                                                             {"TRANSPARENT", layer.opaque ? "FALSE" : "TRUE"}});
            out.pieces.push_back(std::move(piece));
        }
    }
    return out;
}

PicturePlan planOfTiles(const MapService& service, const ServiceLayer& layer, std::string_view style, const LayerTiles& tiles, const BoundingBox& box, double unitsPerPixel,
                        double mostPixels) {
    const auto set = std::ranges::find(service.sets, tiles.set, &TileSet::name);
    if (set == service.sets.end() || !box.isValid()) {
        return {};
    }
    constexpr double kEnough = 1.3; // a little too coarse looks better than twice too fine, and needs a quarter of tiles
    auto level = std::ranges::find_if(set->levels, [&](const TileLevel& one) { return one.unitsPerPixel <= unitsPerPixel * kEnough; });
    level = level == set->levels.end() ? std::prev(level) : level;
    const auto name = styleOr(style, layer);
    while (true) {
        const auto range = rangeIn(*level, tiles, box);
        const auto columns = range.lastColumn - range.firstColumn + 1;
        const auto rows = range.lastRow - range.firstRow + 1;
        if (columns < 1 || rows < 1) {
            return {};
        }
        constexpr double kMostTiles = 300.0;
        const double count = static_cast<double>(columns) * static_cast<double>(rows);
        if (count > kMostTiles || count * level->tileWidth * level->tileHeight > mostPixels) {
            if (level == set->levels.begin()) {
                return {};
            }
            --level;
            continue;
        }
        const double width = level->unitsPerPixel * level->tileWidth;
        const double height = level->unitsPerPixel * level->tileHeight;
        const auto left = level->corner.x + width * static_cast<double>(range.firstColumn);
        const auto top = level->corner.y - height * static_cast<double>(range.firstRow);
        PicturePlan out{{{left, top - height * static_cast<double>(rows)}, {left + width * static_cast<double>(columns), top}},
                        static_cast<int>(columns) * level->tileWidth, static_cast<int>(rows) * level->tileHeight, {}};
        for (auto row = range.firstRow; row <= range.lastRow; ++row) {
            for (auto column = range.firstColumn; column <= range.lastColumn; ++column) {
                out.pieces.push_back({tileAddress(service, layer, name, *set, *level, column, row), static_cast<int>(column - range.firstColumn) * level->tileWidth,
                                      static_cast<int>(row - range.firstRow) * level->tileHeight, level->tileWidth, level->tileHeight});
            }
        }
        return out;
    }
}

std::string addressOfObjects(const MapService& service, const ServiceLayer& layer, const std::string& system, const HasNorthFirst& hasNorthFirst, const BoundingBox& box,
                             std::size_t skipped, std::size_t count) {
    const auto version = service.version.empty() ? std::string{"2.0.0"} : service.version;
    const bool isFirst = version.starts_with("1.0");
    const bool isNew = version.starts_with("2.");
    const auto byStandard = [&] {
        return system == "OGC:CRS84" ? std::string{"urn:ogc:def:crs:OGC:1.3:CRS84"} : "urn:ogc:def:crs:EPSG::" + system.substr(system.find(':') + 1);
    };
    const auto name = !layer.systems.empty() && layer.systems.front() == system ? layer.ownSystem : isFirst ? system : byStandard();
    const bool northFirst = isByStandard(name) && hasNorthFirst(system);
    const auto& [low, high] = std::pair{box.min, box.max};
    auto written = northFirst ? std::format("{},{},{},{}", low.y, low.x, high.y, high.x) : std::format("{},{},{},{}", low.x, low.y, high.x, high.y);
    Parameters all{{"SERVICE", "WFS"}, {"VERSION", version}, {"REQUEST", "GetFeature"}, {isNew ? "TYPENAMES" : "TYPENAME", layer.name}};
    if (!isFirst) { // that one knows only the system of the data
        written += "," + name;
        all.emplace_back("SRSNAME", name);
    }
    all.emplace_back("BBOX", written);
    all.emplace_back(isNew ? "COUNT" : "MAXFEATURES", std::to_string(count));
    if (skipped > 0) {
        all.emplace_back("STARTINDEX", std::to_string(skipped));
    }
    return withParameters(service.address, all);
}

std::optional<std::size_t> objectsIn(std::string_view answer) {
    auto rest = answer;
    const auto root = takeTag(rest);
    if (!root || !root->name.ends_with("FeatureCollection")) {
        return std::nullopt;
    }
    std::size_t count = 0;
    while (const auto child = takeElement(rest)) { // not all servers count, and some count wrongly
        if (child->name == "member" || child->name == "featureMember") {
            ++count;
        } else if (child->name == "featureMembers") {
            eachChild(child->inside, [&](const XmlElement&) {
                ++count;
                return true;
            });
        }
    }
    return count;
}

std::string joinedAnswers(const std::vector<std::string_view>& answers, std::string_view system) {
    std::string out;
    for (const auto answer : answers) {
        const auto declared = answer.find("?>");
        const bool isDeclared = answer.substr(0, answer.find('<') + 5).ends_with("<?xml") && declared != std::string_view::npos;
        if (out.empty()) { // the first one tells the alphabet of all
            out = std::string{isDeclared ? answer.substr(0, declared + 2) : std::string_view{}};
            out += std::format("<FeatureCollection><boundedBy><Envelope srsName=\"{}\"></Envelope></boundedBy>", system);
        }
        out += "<member>";
        out += isDeclared ? answer.substr(declared + 2) : answer;
        out += "</member>";
    }
    return out.empty() ? out : out + "</FeatureCollection>";
}

} // namespace pongocad::io::geo
