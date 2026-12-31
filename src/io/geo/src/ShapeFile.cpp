#include <pongocad/io/geo/FeatureSet.hpp>

#include "Letters.hpp"
#include "SamePoint.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <format>
#include <utility>

namespace pongocad::io::geo {

namespace {

using core::geometry::BoundingBox;
using core::geometry::Vec2;
namespace model = core::model;

/// Numbers at places in a file; zeros past its end.
class Bytes {
public:
    explicit Bytes(std::string_view data) noexcept : data_{data} {}

    [[nodiscard]] std::size_t size() const noexcept { return data_.size(); }
    [[nodiscard]] std::uint32_t little(std::size_t at, std::size_t count = 4) const noexcept {
        std::uint32_t out = 0;
        for (std::size_t i = count; i-- > 0;) {
            out = (out << 8U) | byte(at + i);
        }
        return out;
    }
    [[nodiscard]] std::uint32_t big(std::size_t at) const noexcept {
        return std::byteswap(little(at));
    }
    [[nodiscard]] double real(std::size_t at) const noexcept {
        return std::bit_cast<double>(std::uint64_t{little(at)} | (std::uint64_t{little(at + 4)} << 32U));
    }
    [[nodiscard]] Vec2 point(std::size_t at) const noexcept { return {real(at), real(at + 8)}; }
    [[nodiscard]] Bytes part(std::size_t at, std::size_t size) const { return Bytes{at <= data_.size() ? data_.substr(at, size) : std::string_view{}}; }
    [[nodiscard]] std::string_view text() const noexcept { return data_; }

private:
    [[nodiscard]] std::uint32_t byte(std::size_t at) const noexcept {
        return at < data_.size() ? static_cast<unsigned char>(data_[at]) : 0U;
    }

    std::string_view data_;
};

/// The table beside the shapes: a row for each of them.
class Table {
public:
    Table(std::string_view dbf, std::string_view cpg) : bytes_{dbf}, letters_{lettersOf(cpg, static_cast<unsigned char>(bytes_.little(29, 1)))} {
        rows_ = bytes_.little(4);
        first_ = bytes_.little(8, 2);
        rowSize_ = bytes_.little(10, 2);
        constexpr std::size_t kDescription = 32;
        std::size_t place = 1; // after the mark of deleted rows
        for (std::size_t at = kDescription; at + kDescription <= std::min<std::size_t>(first_, bytes_.size()); at += kDescription) {
            constexpr std::uint32_t kEnd = 0x0d;
            if (bytes_.little(at, 1) == kEnd) {
                break;
            }
            addColumn(at, place);
        }
    }

    [[nodiscard]] const std::vector<model::DataField>& fields() const noexcept { return fields_; }
    [[nodiscard]] bool isDeleted(std::size_t row) const { return row < rows_ && bytes_.little(first_ + row * rowSize_, 1) == '*'; }

    [[nodiscard]] std::vector<std::string> values(std::size_t row) const {
        std::vector<std::string> out(fields_.size());
        if (row >= rows_) {
            return out;
        }
        for (std::size_t i = 0; i < columns_.size(); ++i) {
            out[i] = value(bytes_.part(first_ + row * rowSize_ + columns_[i].place, columns_[i].size).text(), i);
        }
        return out;
    }

private:
    struct Column {
        std::size_t place;
        std::size_t size;
        char type;
    };

    void addColumn(std::size_t at, std::size_t& place) {
        constexpr std::size_t kLongestName = 11;
        auto name = bytes_.part(at, kLongestName).text();
        name = name.substr(0, name.find('\0'));
        const Column column{place, bytes_.little(at + 16, 1), static_cast<char>(bytes_.little(at + 11, 1))};
        place += column.size;
        model::DataField field{toUtf8(name, letters_), kindOf(column), {}};
        const auto taken = [&] { return std::ranges::contains(fields_, field.name, &model::DataField::name); };
        for (std::size_t next = fields_.size() + 1; !model::isValidDataName(field.name) || taken(); ++next) {
            field.name = std::format("field_{}", next);
        }
        fields_.push_back(std::move(field));
        columns_.push_back(column);
    }

    [[nodiscard]] static model::DataKind kindOf(const Column& column) noexcept {
        constexpr std::size_t kExactDigits = 15;
        switch (column.type) {
            case 'N':
            case 'F': // numbers of other registers have so many digits that they are names rather than numbers
                return column.type == 'N' && column.size > kExactDigits + 3 ? model::DataKind::Text : model::DataKind::Number;
            case 'D': return model::DataKind::Date;
            case 'L': return model::DataKind::Flag;
            default: return model::DataKind::Text;
        }
    }

    [[nodiscard]] std::string value(std::string_view raw, std::size_t column) const {
        raw = raw.substr(0, raw.find('\0'));
        const auto from = raw.find_first_not_of(' ');
        if (from == std::string_view::npos) {
            return {};
        }
        raw = raw.substr(from, raw.find_last_not_of(' ') - from + 1);
        auto text = toUtf8(raw, letters_);
        const auto& field = fields_[column];
        if (field.kind == model::DataKind::Date && text.size() == 8) {
            text = text.substr(0, 4) + '-' + text.substr(4, 2) + '-' + text.substr(6);
        } else if (field.kind == model::DataKind::Flag) {
            text = std::string_view{"TtYy"}.contains(text.front()) ? model::kDataYes : std::string_view{"FfNn"}.contains(text.front()) ? model::kDataNo : "";
        }
        return model::dataValueFrom(field, text).value_or(std::string{});
    }

    Bytes bytes_;
    Letters letters_;
    std::size_t rows_{0};
    std::size_t first_{0};
    std::size_t rowSize_{0};
    std::vector<model::DataField> fields_{};
    std::vector<Column> columns_{};
};

/// Kinds of shapes come in three forms: flat, with heights, and with measures. The points begin in the same way.
constexpr std::uint32_t kPoint = 1;
constexpr std::uint32_t kLine = 3;
constexpr std::uint32_t kArea = 5;
constexpr std::uint32_t kPoints = 8;

/// Empty for what cannot be read.
std::optional<Feature> shapeIn(const Bytes& record, std::uint32_t type) {
    Feature out;
    if (type == kPoint) {
        if (record.size() < 20 || !isOnMap(record.point(4))) {
            return std::nullopt;
        }
        out.parts = {{record.point(4)}};
        return out;
    }
    constexpr std::size_t kPointSize = 16;
    if (type == kPoints) {
        const std::size_t count = record.little(36);
        if (count == 0 || record.size() < 40 || (record.size() - 40) / kPointSize < count) {
            return std::nullopt;
        }
        for (std::size_t i = 0; i < count; ++i) {
            if (const auto p = record.point(40 + i * kPointSize); isOnMap(p)) {
                out.parts.push_back({p});
            }
        }
        return out.parts.empty() ? std::nullopt : std::optional{std::move(out)};
    }
    out.kind = type == kLine ? Feature::Kind::Lines : Feature::Kind::Areas;
    const std::size_t parts = record.little(36);
    const std::size_t count = record.little(40);
    const std::size_t points = 44 + parts * 4;
    if (record.size() < 44 || parts > record.size() / 4 || record.size() < points || (record.size() - points) / kPointSize < count) {
        return std::nullopt;
    }
    for (std::size_t i = 0; i < parts; ++i) {
        const std::size_t from = record.little(44 + i * 4);
        const std::size_t to = i + 1 < parts ? record.little(48 + i * 4) : count;
        if (from > to || to > count) {
            return std::nullopt;
        }
        std::vector<Vec2> part;
        for (std::size_t k = from; k < to; ++k) {
            if (const auto p = record.point(points + k * kPointSize); isOnMap(p) && (part.empty() || !isSame(p, part.back()))) {
                part.push_back(p);
            }
        }
        if (out.kind == Feature::Kind::Areas && part.size() > 1 && isSame(part.front(), part.back())) {
            part.pop_back();
        }
        if (part.size() >= (out.kind == Feature::Kind::Areas ? 3U : 2U)) {
            out.parts.push_back(std::move(part));
        }
    }
    return out.parts.empty() ? std::nullopt : std::optional{std::move(out)};
}

} // namespace

std::expected<FeatureSet, std::string> readShapeFile(const ShapeFile& file, const Area& area) {
    const Bytes shp{file.shp};
    constexpr std::uint32_t kMark = 9994;
    constexpr std::size_t kHeader = 100;
    if (shp.size() < kHeader || shp.big(0) != kMark) {
        return std::unexpected{"This is not a shapefile."};
    }
    const Table table{file.dbf, file.cpg};
    FeatureSet out{.fields = table.fields(), .system = std::string{file.prj}};
    std::size_t vertices = 0;
    std::size_t row = 0;
    for (std::size_t at = kHeader; at + 12 <= shp.size(); ++row) {
        const std::size_t size = std::size_t{shp.big(at + 4)} * 2;
        const auto record = shp.part(at + 8, size);
        at += 8 + std::max<std::size_t>(size, 4);
        const auto type = record.little(0);
        const auto flat = type % 10;
        if (type == 0 || table.isDeleted(row)) {
            continue;
        }
        auto feature = type < 30 && (flat == kPoint || flat == kLine || flat == kArea || flat == kPoints) ? shapeIn(record, flat) : std::nullopt;
        if (!feature) {
            ++out.leftOut;
            continue;
        }
        if (area && !area->intersects(feature->boundingBox())) {
            continue;
        }
        for (const auto& part : feature->parts) {
            vertices += part.size();
        }
        if (vertices > kMostVertices) {
            return std::unexpected{"There is too much in this file. Set the project area first."};
        }
        feature->values = table.values(row);
        out.features.push_back(std::move(*feature));
    }
    return out;
}

} // namespace pongocad::io::geo
