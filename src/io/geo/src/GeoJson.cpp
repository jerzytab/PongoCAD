#include <pongocad/io/geo/FeatureSet.hpp>

#include "Letters.hpp"
#include "SamePoint.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <map>
#include <utility>

namespace pongocad::io::geo {

namespace {

using core::geometry::Vec2;
namespace model = core::model;

// JSON is not turned into a tree, which would take many times the size of the file: values are parts of its text, looked
// into when they are needed.

std::string_view trimmed(std::string_view text) noexcept {
    const auto from = text.find_first_not_of(" \t\r\n");
    return from == std::string_view::npos ? std::string_view{} : text.substr(from);
}

/// The length of the string that begins there, with its quotes; 0 when it has no end.
std::size_t stringLength(std::string_view text) noexcept {
    for (std::size_t i = 1; i < text.size(); ++i) {
        if (text[i] == '\\') {
            ++i;
        } else if (text[i] == '"') {
            return i + 1;
        }
    }
    return 0;
}

/// Cuts the first value off `rest`; empty when it has no end.
std::string_view takeValue(std::string_view& rest) noexcept {
    rest = trimmed(rest);
    std::size_t depth = 0;
    std::size_t i = 0;
    while (i < rest.size()) {
        const char c = rest[i];
        if (c == '"') {
            const auto length = stringLength(rest.substr(i));
            if (length == 0) {
                break;
            }
            i += length;
        } else if (c == '{' || c == '[') {
            ++depth;
            ++i;
        } else if ((c == '}' || c == ']') && depth > 0) {
            --depth;
            ++i;
        } else if (depth > 0) {
            ++i;
            continue;
        } else {
            const auto end = std::min(rest.find_first_of(",]} \t\r\n", i), rest.size());
            if (end == i) {
                break;
            }
            i = end;
        }
        if (depth == 0) {
            return std::exchange(rest, rest.substr(i)).substr(0, i);
        }
    }
    rest = {};
    return {};
}

std::string stringIn(std::string_view value) {
    std::string out;
    if (value.size() < 2 || value.front() != '"') {
        return out;
    }
    value = value.substr(1, value.size() - 2);
    const auto unit = [&](std::size_t at) -> std::optional<char32_t> {
        unsigned code = 0;
        const auto digits = at + 4 <= value.size() ? value.substr(at, 4) : std::string_view{};
        const auto read = std::from_chars(digits.data(), digits.data() + digits.size(), code, 16);
        return digits.size() == 4 && read.ptr == digits.data() + 4 ? std::optional{static_cast<char32_t>(code)} : std::nullopt;
    };
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] != '\\' || i + 1 == value.size()) {
            out += value[i];
            continue;
        }
        const char c = value[++i];
        if (c != 'u') {
            constexpr std::string_view kNames{"bfnrt"};
            constexpr std::string_view kMeant{"\b\f\n\r\t"};
            const auto at = kNames.find(c);
            out += at != std::string_view::npos ? kMeant[at] : c;
            continue;
        }
        auto letter = unit(i + 1).value_or(U'\ufffd');
        i += std::min<std::size_t>(4, value.size() - i - 1);
        if (letter >= 0xd800 && letter < 0xdc00 && value.substr(i + 1).starts_with("\\u")) {
            const auto low = unit(i + 3).value_or(0);
            if (low >= 0xdc00 && low < 0xe000) {
                letter = 0x10000 + ((letter - 0xd800) << 10U) + (low - 0xdc00);
                i += 6;
            }
        }
        appendUtf8(out, letter >= 0xd800 && letter < 0xe000 ? U'\ufffd' : letter);
    }
    return out;
}

/// Calls visit(value) for the items of an array; stops when it gives false.
template <typename Visit>
void items(std::string_view array, Visit visit) {
    if (array.size() < 2 || array.front() != '[') {
        return;
    }
    auto rest = array.substr(1);
    while (true) {
        const auto value = takeValue(rest);
        if (value.empty() || !visit(value)) {
            return;
        }
        rest = trimmed(rest);
        if (rest.empty() || rest.front() != ',') {
            return;
        }
        rest.remove_prefix(1);
    }
}

using Members = std::map<std::string, std::string_view, std::less<>>;

/// Calls visit(name, value) for the members of an object.
template <typename Visit>
void eachMember(std::string_view object, Visit visit) {
    if (object.size() < 2 || object.front() != '{') {
        return;
    }
    auto rest = object.substr(1);
    while (true) {
        const auto name = takeValue(rest);
        rest = trimmed(rest);
        if (name.empty() || name.front() != '"' || rest.empty() || rest.front() != ':') {
            return;
        }
        rest.remove_prefix(1);
        const auto value = takeValue(rest);
        if (value.empty()) {
            return;
        }
        visit(stringIn(name), value);
        rest = trimmed(rest);
        if (rest.empty() || rest.front() != ',') {
            return;
        }
        rest.remove_prefix(1);
    }
}

Members membersOf(std::string_view object) {
    Members out;
    eachMember(object, [&](std::string name, std::string_view value) { out.insert_or_assign(std::move(name), value); });
    return out;
}

std::string_view member(const Members& members, std::string_view name) {
    const auto it = members.find(name);
    return it != members.end() ? it->second : std::string_view{};
}

std::optional<double> numberIn(std::string_view value) {
    double out = 0.0;
    const auto read = std::from_chars(value.data(), value.data() + value.size(), out);
    return read.ec == std::errc{} && read.ptr == value.data() + value.size() && std::isfinite(out) ? std::optional{out} : std::nullopt;
}

std::optional<Vec2> pointIn(std::string_view array) {
    std::vector<double> numbers;
    items(array, [&](std::string_view value) {
        const auto number = numberIn(value);
        if (number) {
            numbers.push_back(*number);
        }
        return number && numbers.size() < 2;
    });
    return numbers.size() == 2 && isOnMap({numbers[0], numbers[1]}) ? std::optional{Vec2{numbers[0], numbers[1]}} : std::nullopt;
}

std::vector<Vec2> pointsIn(std::string_view array) {
    std::vector<Vec2> out;
    items(array, [&](std::string_view value) {
        if (const auto p = pointIn(value); p && (out.empty() || !isSame(*p, out.back()))) {
            out.push_back(*p);
        }
        return true;
    });
    return out;
}

class Reader {
public:
    explicit Reader(const Area& area) : area_{area} {}

    std::expected<FeatureSet, std::string> read(std::string_view text) {
        constexpr std::string_view kMark{"\xef\xbb\xbf"};
        if (text.starts_with(kMark)) {
            text.remove_prefix(kMark.size());
        }
        const auto root = membersOf(takeValue(text));
        const auto type = stringIn(member(root, "type"));
        out_.system = systemIn(member(root, "crs"));
        if (type == "FeatureCollection") {
            items(member(root, "features"), [&](std::string_view value) {
                feature(membersOf(value));
                return vertices_ <= kMostVertices;
            });
        } else if (type == "Feature") {
            feature(root);
        } else if (!type.empty() && (root.contains("coordinates") || root.contains("geometries"))) {
            add(root, {});
        } else {
            return std::unexpected{"This is not a GeoJSON file."};
        }
        if (vertices_ > kMostVertices) {
            return std::unexpected{"There is too much in this file. Set the project area first."};
        }
        finishFields();
        return std::move(out_);
    }

private:
    /// What the values of a field have in common.
    struct Seen {
        bool number{true};
        bool flag{true};
        bool date{true};
        bool any{false};
    };

    static std::string systemIn(std::string_view crs) {
        const auto name = stringIn(member(membersOf(member(membersOf(crs), "properties")), "name"));
        const auto at = name.rfind("EPSG:");
        if (at == std::string::npos) {
            return "OGC:CRS84"; // longitude and latitude, as the standard says
        }
        const auto number = name.substr(name.rfind(':') + 1);
        // Files with "EPSG:4326" have the longitude first as well.
        return number == "4326" ? "OGC:CRS84" : "EPSG:" + number;
    }

    void feature(const Members& members) {
        const auto geometry = membersOf(member(members, "geometry"));
        if (geometry.empty()) { // allowed, and there is nothing to show
            return;
        }
        add(geometry, member(members, "properties"));
    }

    void add(const Members& geometry, std::string_view properties) {
        const auto before = out_.features.size();
        addShapes(geometry, 0);
        if (out_.features.size() > before) {
            const auto values = valuesOf(properties);
            for (std::size_t i = before; i < out_.features.size(); ++i) {
                out_.features[i].values = values;
            }
        }
    }

    void addShapes(const Members& geometry, int depth) {
        const auto type = stringIn(member(geometry, "type"));
        constexpr int kDeepest = 8;
        if (type == "GeometryCollection" && depth < kDeepest) {
            items(member(geometry, "geometries"), [&](std::string_view value) {
                addShapes(membersOf(value), depth + 1);
                return vertices_ <= kMostVertices;
            });
            return;
        }
        Feature out;
        const auto coordinates = member(geometry, "coordinates");
        const auto part = [&](std::string_view value) {
            auto points = pointsIn(value);
            if (out.kind == Feature::Kind::Areas && points.size() > 1 && isSame(points.front(), points.back())) {
                points.pop_back();
            }
            if (points.size() >= (out.kind == Feature::Kind::Areas ? 3U : 2U)) {
                out.parts.push_back(std::move(points));
            }
            return true;
        };
        const auto point = [&](std::string_view value) {
            if (const auto p = pointIn(value)) {
                out.parts.push_back({*p});
            }
            return true;
        };
        if (type == "Point") {
            point(coordinates);
        } else if (type == "MultiPoint") {
            items(coordinates, point);
        } else if (type == "LineString") {
            out.kind = Feature::Kind::Lines;
            part(coordinates);
        } else if (type == "MultiLineString") {
            out.kind = Feature::Kind::Lines;
            items(coordinates, part);
        } else if (type == "Polygon") {
            out.kind = Feature::Kind::Areas;
            items(coordinates, part);
        } else if (type == "MultiPolygon") {
            out.kind = Feature::Kind::Areas;
            items(coordinates, [&](std::string_view polygon) {
                items(polygon, part);
                return true;
            });
        }
        if (out.parts.empty()) {
            ++out_.leftOut;
            return;
        }
        if (area_ && !area_->intersects(out.boundingBox())) {
            return;
        }
        for (const auto& points : out.parts) {
            vertices_ += points.size();
        }
        out_.features.push_back(std::move(out));
    }

    std::vector<std::string> valuesOf(std::string_view properties) {
        std::vector<std::string> out(seen_.size());
        eachMember(properties, [&](const std::string& name, std::string_view value) {
            const auto [known, isNew] = places_.try_emplace(name, seen_.size());
            if (isNew) {
                seen_.emplace_back();
                out_.fields.push_back({name, model::DataKind::Text, {}});
            }
            out.resize(seen_.size());
            out[known->second] = valueOf(value, seen_[known->second]);
        });
        return out;
    }

    static std::string valueOf(std::string_view value, Seen& seen) {
        if (value == "null") {
            return {};
        }
        const bool flag = value == "true" || value == "false";
        const bool text = value.front() == '"';
        constexpr std::size_t kExactDigits = 15;
        seen.flag = seen.flag && flag;
        seen.number = seen.number && !text && value.size() <= kExactDigits + 9 && numberIn(value).has_value();
        auto out = text ? stringIn(value) : flag ? std::string{value == "true" ? model::kDataYes : model::kDataNo} : std::string{value};
        constexpr std::size_t kLongest = 4000;
        if (!text && out.size() > kLongest) {
            out.clear(); // a structure of another program
        }
        if (out.empty()) {
            return out;
        }
        seen.any = true;
        if (seen.date) {
            const model::DataField date{{}, model::DataKind::Date, {}};
            seen.date = text && out.size() == 10 && model::dataValueFrom(date, out).has_value();
        }
        return out;
    }

    /// The kinds are known only now, and names of any program may not do here.
    void finishFields() {
        std::vector<std::string> taken;
        for (std::size_t i = 0; i < seen_.size(); ++i) {
            const auto& seen = seen_[i];
            auto& field = out_.fields[i];
            field.kind = !seen.any ? model::DataKind::Text : seen.flag ? model::DataKind::Flag : seen.number ? model::DataKind::Number
                       : seen.date ? model::DataKind::Date : model::DataKind::Text;
            for (std::size_t next = i + 1; !model::isValidDataName(field.name) || std::ranges::contains(taken, field.name); ++next) {
                field.name = "field_" + std::to_string(next);
            }
            taken.push_back(field.name);
        }
        for (auto& feature : out_.features) {
            feature.values.resize(out_.fields.size());
            for (std::size_t i = 0; i < out_.fields.size(); ++i) {
                feature.values[i] = model::dataValueFrom(out_.fields[i], feature.values[i]).value_or(std::string{});
            }
        }
    }

    const Area& area_;
    FeatureSet out_{};
    std::map<std::string, std::size_t, std::less<>> places_{};
    std::vector<Seen> seen_{};
    std::size_t vertices_{0};
};

} // namespace

std::expected<FeatureSet, std::string> readGeoJson(std::string_view text, const Area& area) {
    return Reader{area}.read(text);
}

} // namespace pongocad::io::geo
