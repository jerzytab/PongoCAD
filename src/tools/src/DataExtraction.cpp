#include <pongocad/tools/DataExtraction.hpp>

#include <pongocad/core/geometry/Text.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/BlockParameters.hpp>
#include <pongocad/core/model/Measure.hpp>
#include <pongocad/core/model/ObjectData.hpp>
#include <pongocad/core/model/References.hpp>
#include <pongocad/tools/EntityProperties.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <compare>
#include <format>
#include <iterator>
#include <map>
#include <numbers>
#include <optional>
#include <string_view>
#include <utility>

namespace pongocad::tools {

namespace geo = core::geometry;
namespace model = core::model;

namespace {

using Role = DataColumn::Role;

struct Sums {
    double count{0.0};
    double length{0.0};
    double area{0.0};
    bool hasLength{false};
    bool hasArea{false};

    void add(const Sums& other) {
        count += other.count;
        length += other.length;
        area += other.area;
        hasLength = hasLength || other.hasLength;
        hasArea = hasArea || other.hasArea;
    }
    [[nodiscard]] std::vector<DataCell> cells(bool quantities) const {
        std::vector<DataCell> out{count};
        if (quantities) {
            out.push_back(hasLength ? DataCell{length} : DataCell{});
            out.push_back(hasArea ? DataCell{area} : DataCell{});
        }
        return out;
    }
};

/// Rows by what they are, so that they come sorted.
using Rows = std::map<std::vector<DataCell>, Sums>;

std::string layerName(const model::Document& document, const model::Entity& entity) {
    const auto* layer = document.findLayer(entity.layerId);
    return layer != nullptr ? layer->name : std::string{};
}

/// Values a block shows: attributes, then lengths and angles.
std::vector<std::pair<std::string, DataCell>> valuesOf(const model::Insert& insert) {
    std::vector<std::pair<std::string, DataCell>> out;
    const auto add = [&](const std::string& name, DataCell value) {
        if (std::ranges::none_of(out, [&](const auto& known) { return known.first == name; })) {
            out.emplace_back(name, std::move(value));
        }
    };
    for (const auto* attribute : model::attributesOf(*insert.block)) {
        add(attribute->content, model::attributeValue(insert, *attribute));
    }
    const auto& parameters = insert.block->traits.behavior.parameters;
    const auto values = model::parameterValues(*insert.block);
    for (std::size_t i = 0; i < parameters.size(); ++i) {
        // Values counted in different ways differ in the last digits.
        const auto rounded = [](double value) { return std::round(value * 1e6) / 1e6; };
        if (parameters[i].kind == model::BlockParameterKind::Length) {
            add(parameters[i].name, rounded(values[i].x));
        } else if (parameters[i].kind == model::BlockParameterKind::Turn) {
            add(parameters[i].name, rounded(values[i].x * 180.0 / std::numbers::pi));
        }
    }
    return out;
}

bool isBlock(const model::Entity& entity) {
    const auto* insert = std::get_if<model::Insert>(&entity.geometry);
    return insert != nullptr && insert->block && !model::isReference(*insert->block);
}

Rows countBlocks(
    const model::Document& document, std::span<const model::Entity* const> entities, const DataOptions& options,
    std::vector<DataColumn>& columns
) {
    columns.push_back({Role::Block});
    if (options.layers) {
        columns.push_back({Role::Layer});
    }
    const auto fixed = columns.size();
    if (options.values) {
        for (const auto* entity : entities) {
            if (!isBlock(*entity)) {
                continue;
            }
            for (auto& [name, value] : valuesOf(std::get<model::Insert>(entity->geometry))) {
                if (DataColumn column{Role::Value, std::move(name)}; !std::ranges::contains(columns, column)) {
                    columns.push_back(std::move(column));
                }
            }
        }
    }
    Rows rows;
    for (const auto* entity : entities) {
        if (!isBlock(*entity)) {
            continue;
        }
        const auto& insert = std::get<model::Insert>(entity->geometry);
        std::vector<DataCell> key(columns.size());
        key[0] = insert.blockName();
        if (options.layers) {
            key[1] = layerName(document, *entity);
        }
        if (options.values) {
            for (auto& [name, value] : valuesOf(insert)) {
                const auto at = std::ranges::find(columns.begin() + static_cast<std::ptrdiff_t>(fixed), columns.end(), name, &DataColumn::name);
                key[static_cast<std::size_t>(at - columns.begin())] = std::move(value);
            }
        }
        rows[std::move(key)].count += 1.0;
    }
    columns.push_back({Role::Count});
    return rows;
}

/// Of one object; the count is 0 when there is nothing to measure.
Sums measuresOf(const model::Entity& entity, double unit) {
    const auto length = model::curveLength(entity.geometry);
    auto area = model::measureArea(entity.geometry);
    if (area && !area->closed) {
        area.reset();
    }
    return {
        length || area ? 1.0 : 0.0, length.value_or(0.0) * unit, area ? area->area * unit * unit : 0.0, length.has_value(),
        area.has_value()
    };
}

Rows measureObjects(
    const model::Document& document, std::span<const model::Entity* const> entities, const DataOptions& options,
    std::vector<DataColumn>& columns
) {
    columns.push_back({Role::Layer});
    if (options.objects) {
        columns.push_back({Role::Object});
    }
    Rows rows;
    for (const auto* entity : entities) {
        if (const auto* hatch = std::get_if<core::geometry::Hatch>(&entity->geometry); hatch != nullptr && hatch->cover) {
            continue;
        }
        const auto measures = measuresOf(*entity, options.unit);
        if (!measures.hasLength && !measures.hasArea) {
            continue;
        }
        std::vector<DataCell> key{layerName(document, *entity)};
        if (options.objects) {
            key.emplace_back(std::string{entityTypeName(entity->geometry)});
        }
        rows[std::move(key)].add(measures);
    }
    columns.push_back({Role::Count});
    columns.push_back({Role::Length});
    columns.push_back({Role::Area});
    return rows;
}

/// Numbers in texts go by their value: plot 2 before plot 10.
std::strong_ordering naturalOrder(std::string_view a, std::string_view b) {
    const auto isDigit = [](char c) { return c >= '0' && c <= '9'; };
    const auto takeNumber = [&](std::string_view& text) {
        const auto end = static_cast<std::size_t>(std::ranges::find_if_not(text, isDigit) - text.begin());
        auto digits = text.substr(0, end);
        digits.remove_prefix(std::min(digits.find_first_not_of('0'), digits.size()));
        text.remove_prefix(end);
        return digits;
    };
    while (!a.empty() && !b.empty()) {
        if (isDigit(a.front()) && isDigit(b.front())) {
            const auto first = takeNumber(a);
            const auto second = takeNumber(b);
            if (const auto order = std::pair{first.size(), first} <=> std::pair{second.size(), second}; order != 0) {
                return order;
            }
        } else if (a.front() != b.front()) {
            return static_cast<unsigned char>(a.front()) <=> static_cast<unsigned char>(b.front());
        } else {
            a.remove_prefix(1);
            b.remove_prefix(1);
        }
    }
    return a.size() <=> b.size();
}

bool isBefore(const std::vector<DataCell>& a, const std::vector<DataCell>& b) {
    for (std::size_t i = 0; i < a.size(); ++i) {
        const auto* first = std::get_if<std::string>(&a[i]);
        const auto* second = std::get_if<std::string>(&b[i]);
        if (first != nullptr && second != nullptr) {
            if (const auto order = naturalOrder(*first, *second); order != 0) {
                return order < 0;
            }
        } else if (a[i] != b[i]) {
            return a[i] < b[i];
        }
    }
    return false;
}

DataCell dataCell(const model::ObjectData& data, const std::string& set, const model::DataField& field) {
    const auto value = data.value(set, field.name);
    if (field.kind == model::DataKind::Flag) {
        return std::string{value == model::kDataYes ? "Yes" : "No"};
    }
    double number = 0.0;
    if (field.kind == model::DataKind::Number && std::from_chars(value.data(), value.data() + value.size(), number).ec == std::errc{}) {
        return number;
    }
    return value.empty() ? DataCell{} : DataCell{std::string{value}};
}

/// The last row: sums of the columns with numbers.
std::vector<DataCell> sumsOf(const DataSheet& sheet) {
    std::vector<DataCell> out(sheet.columns.size());
    for (const auto& row : sheet.rows) {
        for (std::size_t i = 0; i < row.size(); ++i) {
            if (const auto* number = std::get_if<double>(&row[i])) {
                const auto* sum = std::get_if<double>(&out[i]);
                out[i] = *number + (sum != nullptr ? *sum : 0.0);
            }
        }
    }
    return out;
}

DataSheet listData(const model::Document& document, std::span<const model::Entity* const> entities, const DataOptions& options) {
    DataSheet sheet;
    const auto* set = model::findDataSet(document.dataSets(), options.set);
    if (set == nullptr || set->fields.empty()) {
        return sheet;
    }
    for (const auto& field : set->fields) {
        const auto role = field.kind == model::DataKind::Number ? Role::Number
            : field.kind == model::DataKind::Flag               ? Role::Flag
                                                                : Role::Value;
        sheet.columns.push_back({role, field.name});
    }
    if (options.measures) {
        sheet.columns.push_back({Role::Length});
        sheet.columns.push_back({Role::Area});
    }
    for (const auto* entity : entities) {
        if (!entity->data || !entity->data->sets.contains(set->name)) {
            continue;
        }
        auto& row = sheet.rows.emplace_back();
        for (const auto& field : set->fields) {
            row.push_back(dataCell(*entity->data, set->name, field));
        }
        if (options.measures) {
            auto cells = measuresOf(*entity, options.unit).cells(true);
            std::move(cells.begin() + 1, cells.end(), std::back_inserter(row)); // without the count
        }
    }
    std::ranges::stable_sort(sheet.rows, isBefore);
    if (options.total && sheet.rows.size() > 1) {
        auto sums = sumsOf(sheet);
        if (std::ranges::any_of(sums, [](const DataCell& cell) { return std::holds_alternative<double>(cell); })) {
            sheet.rows.push_back(std::move(sums));
            sheet.total = true;
        }
    }
    return sheet;
}

bool isNumber(std::string_view text) {
    const auto digits = text.substr(text.starts_with('-') || text.starts_with('+') ? 1 : 0);
    return !digits.empty() && digits.front() >= '0' && digits.front() <= '9'
        && digits.find_first_not_of("0123456789.,") == std::string_view::npos;
}

std::string csvField(const std::string& text, char divider) {
    std::string out = text;
    if (!out.empty() && std::string_view{"=+-@\t\r"}.contains(out.front()) && !isNumber(out)) {
        out.insert(out.begin(), '\'');
    }
    if (out.find_first_of(std::string{"\"\r\n"} + divider) == std::string::npos) {
        return out;
    }
    std::string quoted{'"'};
    for (const char c : out) {
        quoted += c;
        if (c == '"') {
            quoted += c;
        }
    }
    return quoted + '"';
}

} // namespace

DataSheet extractData(
    const model::Document& document, std::span<const model::Entity* const> entities, const DataOptions& options
) {
    if (options.kind == DataOptions::Kind::Data) {
        return listData(document, entities, options);
    }
    const bool quantities = options.kind == DataOptions::Kind::Quantities;
    DataSheet sheet;
    const auto rows = quantities ? measureObjects(document, entities, options, sheet.columns)
                                 : countBlocks(document, entities, options, sheet.columns);
    Sums total;
    for (const auto& [key, sums] : rows) {
        total.add(sums);
        sheet.rows.push_back(key);
        std::ranges::copy(sums.cells(quantities), std::back_inserter(sheet.rows.back()));
    }
    if (options.total && rows.size() > 1) {
        sheet.total = true;
        sheet.rows.emplace_back(rows.begin()->first.size());
        std::ranges::copy(total.cells(quantities), std::back_inserter(sheet.rows.back()));
    }
    return sheet;
}

geo::Table dataTable(const DataTexts& texts, std::string title, const geo::TableStyle& style, double scale) {
    const double height = style.dataHeight * scale;
    auto table = geo::Table::make(texts.names.size(), texts.rows.size() + 2, 10.0 * height, 2.0 * height);
    table.scale = scale;
    table.style = style;
    table.title = table.header = true;
    table.cell(0, 0) = std::move(title);
    const auto fill = [&](std::size_t row, const std::vector<std::string>& cells, double textHeight) {
        for (std::size_t i = 0; i < cells.size(); ++i) {
            auto& cell = table.cell(row, i);
            cell = cells[i].starts_with('=') ? ' ' + cells[i] : cells[i];
            geo::Text text;
            text.style = style.textStyle;
            text.height = textHeight * scale;
            text.content = cell;
            for (const auto& line : text.lines()) {
                constexpr double kLongest = 40.0; // longer ones are broken
                table.columns[i] = std::max(
                    table.columns[i], std::min(kLongest * height, text.lineWidth(line) * 1.05 + 2.0 * table.margin())
                );
            }
        }
    };
    std::ranges::fill(table.columns, 4.0 * height);
    fill(1, texts.names, style.headerHeight);
    for (std::size_t row = 0; row < texts.rows.size(); ++row) {
        fill(row + 2, texts.rows[row], style.dataHeight);
    }
    return table;
}

std::string dataCsv(const DataTexts& texts, char decimalSeparator) {
    const char divider = decimalSeparator == ',' ? ';' : ',';
    std::string out = "\xEF\xBB\xBF";
    const auto write = [&](const std::vector<std::string>& cells) {
        for (std::size_t i = 0; i < cells.size(); ++i) {
            if (i > 0) {
                out += divider;
            }
            out += csvField(cells[i], divider);
        }
        out += "\r\n";
    };
    write(texts.names);
    std::ranges::for_each(texts.rows, write);
    return out;
}

std::string dataNumber(double value, int decimals, char decimalSeparator) {
    auto out = std::format("{:.{}f}", value, decimals);
    if (const auto point = out.find('.'); point != std::string::npos) {
        out.erase(std::max(out.find_last_not_of('0') + 1, point));
        if (out.ends_with('.')) {
            out.pop_back();
        } else {
            out[point] = decimalSeparator;
        }
    }
    return out == "-0" ? "0" : out;
}

} // namespace pongocad::tools
