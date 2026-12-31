#include <pongocad/io/geo/MapExport.hpp>

#include "Rings.hpp"

#include <charconv>
#include <format>

namespace pongocad::io::geo {

namespace {

using core::geometry::Vec2;
namespace model = core::model;

std::string stringOf(std::string_view text) {
    std::string out{"\""};
    for (const char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < ' ') {
            out += std::format("\\u{:04x}", static_cast<unsigned char>(c));
        } else {
            out += c;
        }
    }
    return out + '"';
}

std::string valueOf(model::DataKind kind, const std::string& value) {
    if (value.empty()) {
        return "null";
    }
    if (kind == model::DataKind::Flag) {
        return value == model::kDataYes ? "true" : "false";
    }
    if (kind == model::DataKind::Number) {
        double number = 0.0;
        std::from_chars(value.data(), value.data() + value.size(), number);
        return std::format("{}", number);
    }
    return stringOf(value);
}

/// Nine digits are a tenth of a millimetre.
std::string pointOf(const Vec2& p) {
    return std::format("[{:.9f},{:.9f}]", p.x, p.y);
}

template <typename Items, typename Write>
std::string listOf(const Items& items, Write write) {
    std::string out{"["};
    for (const auto& one : items) {
        out += out.size() > 1 ? "," : "";
        out += write(one);
    }
    return out + "]";
}

std::string lineOf(const std::vector<Vec2>& points) {
    return listOf(points, pointOf);
}

std::string ringOf(Ring ring) {
    ring.push_back(ring.front());
    return lineOf(ring);
}

std::string shapeOf(const Feature& feature) {
    std::string type;
    std::string places;
    const bool many = feature.parts.size() > 1;
    if (feature.kind == Feature::Kind::Areas) {
        const auto polygons = polygonsOf(feature);
        const auto rings = [](const std::vector<Ring>& polygon) { return listOf(polygon, ringOf); };
        type = polygons.size() > 1 ? "MultiPolygon" : "Polygon";
        places = polygons.size() > 1 ? listOf(polygons, rings) : rings(polygons.front());
    } else if (feature.kind == Feature::Kind::Lines) {
        type = many ? "MultiLineString" : "LineString";
        places = many ? listOf(feature.parts, lineOf) : lineOf(feature.parts.front());
    } else {
        type = many ? "MultiPoint" : "Point";
        places = many ? listOf(feature.parts, [](const auto& part) { return pointOf(part.front()); }) : pointOf(feature.parts.front().front());
    }
    return std::format(R"({{"type":"{}","coordinates":{}}})", type, places);
}

} // namespace

std::string geoJsonOf(const std::vector<MapSheet>& sheets, const std::string& layerField) {
    std::string out{"{\"type\":\"FeatureCollection\",\"features\":["};
    bool first = true;
    for (const auto& sheet : sheets) {
        for (const auto& feature : sheet.set.features) {
            out += first ? "\n" : ",\n";
            first = false;
            out += R"({"type":"Feature","properties":{)" + stringOf(layerField) + ":" + stringOf(sheet.name);
            for (std::size_t i = 0; i < sheet.set.fields.size(); ++i) {
                const auto& field = sheet.set.fields[i];
                if (field.name != layerField) {
                    out += "," + stringOf(field.name) + ":" + valueOf(field.kind, feature.values[i]);
                }
            }
            out += "},\"geometry\":" + shapeOf(feature) + "}";
        }
    }
    return out + "\n]}\n";
}

} // namespace pongocad::io::geo
