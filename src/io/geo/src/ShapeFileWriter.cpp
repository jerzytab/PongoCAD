#include <pongocad/io/geo/MapExport.hpp>

#include "FieldNames.hpp"
#include "Rings.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <format>
#include <iterator>

namespace pongocad::io::geo {

namespace {

using core::geometry::BoundingBox;
using core::geometry::Vec2;
namespace model = core::model;

class Bytes {
public:
    void little(std::uint32_t value, unsigned count = 4) {
        for (unsigned i = 0; i < count; ++i) {
            out_ += static_cast<char>((value >> (8 * i)) & 0xffU);
        }
    }
    void big(std::size_t value) { little(std::byteswap(static_cast<std::uint32_t>(value))); }
    void real(double value) {
        const auto bits = std::bit_cast<std::uint64_t>(value);
        little(static_cast<std::uint32_t>(bits & 0xffffffffU));
        little(static_cast<std::uint32_t>(bits >> 32U));
    }
    void box(const BoundingBox& box) {
        for (const double side : {box.min.x, box.min.y, box.max.x, box.max.y}) {
            real(side);
        }
    }
    void text(std::string_view text) { out_ += text; }
    void fill(std::size_t to, char with) { out_.resize(std::max(to, out_.size()), with); }
    [[nodiscard]] std::size_t size() const noexcept { return out_.size(); }
    [[nodiscard]] const std::string& all() const noexcept { return out_; }

private:
    std::string out_{};
};

enum Type : std::uint32_t { kPoint = 1, kLine = 3, kArea = 5, kPoints = 8 };

std::string recordOf(const Feature& feature, Type type) {
    Bytes out;
    out.little(type);
    if (type == kPoint) {
        out.real(feature.parts.front().front().x);
        out.real(feature.parts.front().front().y);
        return out.all();
    }
    std::vector<std::vector<Vec2>> parts;
    if (type == kArea) { // outlines run clockwise here, and holes the other way
        for (auto& polygon : polygonsOf(feature)) {
            for (auto& ring : polygon) {
                std::ranges::reverse(ring);
                ring.push_back(ring.front());
                parts.push_back(std::move(ring));
            }
        }
    } else {
        parts = feature.parts;
    }
    std::size_t points = 0;
    std::ranges::for_each(parts, [&](const auto& part) { points += part.size(); });
    out.box(feature.boundingBox());
    if (type != kPoints) {
        out.little(static_cast<std::uint32_t>(parts.size()));
    }
    out.little(static_cast<std::uint32_t>(points));
    if (type != kPoints) {
        std::uint32_t first = 0;
        for (const auto& part : parts) {
            out.little(first);
            first += static_cast<std::uint32_t>(part.size());
        }
    }
    for (const auto& part : parts) {
        for (const auto& p : part) {
            out.real(p.x);
            out.real(p.y);
        }
    }
    return out.all();
}

std::string headOf(Type type, std::size_t size, const BoundingBox& box) {
    constexpr std::size_t kMark = 9994;
    constexpr std::uint32_t kVersion = 1000;
    Bytes out;
    out.big(kMark);
    out.fill(24, '\0');
    out.big(size / 2);
    out.little(kVersion);
    out.little(type);
    out.box(box);
    out.fill(100, '\0');
    return out.all();
}

/// A column of the table: everything in it has the same width.
struct Column {
    char type{'C'};
    std::size_t width{1};
    int decimals{0};
};

/// As a number is written in a table: never with an exponent.
std::string numberText(const std::string& value, int decimals) {
    double number = 0.0;
    std::from_chars(value.data(), value.data() + value.size(), number);
    return std::format("{:.{}f}", number, decimals);
}

Column columnOf(const FeatureSet& set, std::size_t field) {
    constexpr std::size_t kWidestText = 254;
    constexpr std::size_t kWidestNumber = 18;
    const auto kind = set.fields[field].kind;
    Column out;
    if (kind == model::DataKind::Date) {
        return {'D', 8, 0};
    }
    if (kind == model::DataKind::Flag) {
        return {'L', 1, 0};
    }
    if (kind == model::DataKind::Number) {
        out.type = 'N';
        constexpr std::size_t kMostDecimals = 9;
        for (const auto& feature : set.features) {
            const auto& value = feature.values[field];
            const auto point = value.find('.');
            const bool exponent = value.contains('e') || value.contains('E');
            out.decimals = std::max(out.decimals, static_cast<int>(exponent ? kMostDecimals : point == std::string::npos ? 0 : std::min(value.size() - point - 1, kMostDecimals)));
        }
    }
    const auto widest = [&](int decimals) {
        std::size_t width = 1;
        for (const auto& feature : set.features) {
            const auto& value = feature.values[field];
            width = std::max(width, value.empty() || kind != model::DataKind::Number ? value.size() : numberText(value, decimals).size());
        }
        return width;
    };
    out.width = widest(out.decimals);
    if (out.type == 'C') {
        out.width = std::min(out.width, kWidestText);
        return out;
    }
    while (out.width > kWidestNumber && out.decimals > 0) {
        out.width = widest(--out.decimals);
    }
    return out.width > kWidestNumber ? Column{'C', std::min(out.width, kWidestText), out.decimals} : out;
}

std::string cellOf(const Column& column, model::DataKind kind, const std::string& value) {
    std::string out;
    if (value.empty()) {
        out = column.type == 'L' ? "?" : "";
    } else if (kind == model::DataKind::Number) {
        out = numberText(value, column.decimals);
        out.insert(0, column.width - std::min(column.width, out.size()), ' ');
    } else if (kind == model::DataKind::Date) {
        std::ranges::copy_if(value, std::back_inserter(out), [](char c) { return c != '-'; });
    } else if (kind == model::DataKind::Flag) {
        out = value == model::kDataYes ? "T" : "F";
    } else {
        out = cutText(value, column.width);
    }
    out.resize(column.width, ' ');
    return out;
}

std::string tableOf(const FeatureSet& given) {
    // A table has to have a column, and everything has a value in it.
    FeatureSet set = given;
    if (set.fields.empty()) {
        set.fields.push_back({"id", model::DataKind::Number, {}});
        for (std::size_t i = 0; i < set.features.size(); ++i) {
            set.features[i].values = {std::to_string(i + 1)};
        }
    }
    constexpr std::size_t kLongestName = 10;
    std::vector<Column> columns;
    std::vector<std::string> names;
    std::size_t width = 1;
    for (std::size_t i = 0; i < set.fields.size(); ++i) {
        columns.push_back(columnOf(set, i));
        width += columns.back().width;
        names.push_back(freeName(set.fields[i].name, kLongestName, [&](const std::string& one) {
            return std::ranges::any_of(names, [&](const auto& other) { return isSameName(one, other); });
        }));
    }
    const std::chrono::year_month_day today{std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now())};
    constexpr std::size_t kDescription = 32;
    Bytes out;
    out.little(3, 1);
    out.little(static_cast<std::uint32_t>(static_cast<int>(today.year()) - 1900), 1);
    out.little(static_cast<unsigned>(today.month()), 1);
    out.little(static_cast<unsigned>(today.day()), 1);
    out.little(static_cast<std::uint32_t>(set.features.size()));
    out.little(static_cast<std::uint32_t>(kDescription * (columns.size() + 1) + 1), 2);
    out.little(static_cast<std::uint32_t>(width), 2);
    out.fill(kDescription, '\0');
    for (std::size_t i = 0; i < columns.size(); ++i) {
        const auto start = out.size();
        out.text(names[i]);
        out.fill(start + 11, '\0');
        out.text({&columns[i].type, 1});
        out.little(0);
        out.little(static_cast<std::uint32_t>(columns[i].width), 1);
        out.little(static_cast<std::uint32_t>(columns[i].decimals), 1);
        out.fill(start + kDescription, '\0');
    }
    out.little(0x0d, 1);
    for (const auto& feature : set.features) {
        out.text(" ");
        for (std::size_t i = 0; i < columns.size(); ++i) {
            out.text(cellOf(columns[i], set.fields[i].kind, feature.values[i]));
        }
    }
    out.little(0x1a, 1);
    return out.all();
}

} // namespace

std::expected<std::vector<MapFile>, std::string> shapeFileOf(const MapSheet& sheet, const SystemText& system) {
    const auto& features = sheet.set.features;
    const auto kind = features.empty() ? Feature::Kind::Points : features.front().kind;
    const bool many = std::ranges::any_of(features, [](const Feature& one) { return one.parts.size() > 1; });
    const auto type = kind == Feature::Kind::Lines ? kLine : kind == Feature::Kind::Areas ? kArea : many ? kPoints : kPoint;
    BoundingBox box;
    Bytes records;
    Bytes index;
    constexpr std::size_t kHeader = 100;
    constexpr std::size_t kMostBytes = 2'000'000'000;
    for (std::size_t i = 0; i < features.size(); ++i) {
        box.expandToInclude(features[i].boundingBox());
        const auto record = recordOf(features[i], type);
        index.big((kHeader + records.size()) / 2);
        index.big(record.size() / 2);
        records.big(i + 1);
        records.big(record.size() / 2);
        records.text(record);
        if (records.size() > kMostBytes) {
            return std::unexpected{"There is too much for a shapefile. Choose GeoPackage."};
        }
    }
    return std::vector<MapFile>{
        {"shp", headOf(type, kHeader + records.size(), box) + records.all()},
        {"shx", headOf(type, kHeader + index.size(), box) + index.all()},
        {"dbf", tableOf(sheet.set)},
        {"prj", system.esri},
        {"cpg", "UTF-8"},
    };
}

} // namespace pongocad::io::geo
