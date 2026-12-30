#include <pongocad/tools/ObjectFilter.hpp>

#include <pongocad/core/commands/FindText.hpp>
#include <pongocad/tools/QuickSelect.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <type_traits>
#include <utility>

namespace pongocad::tools {

namespace {

namespace model = core::model;

constexpr std::size_t kMostValues = 500;
constexpr double kReadsTheSame = 0.5e-4; // values are shown with four decimals

PropertyRow typeRow(std::string name = {}) {
    PropertyRow row{kObjectTypeKey, "General", "Object type", PropertyKind::Text, std::nullopt, true};
    row.value = std::move(name);
    return row;
}

/// Numbers in the data are kept as text. One that is not filled in stays an empty text.
void readDataNumber(const model::Document& document, PropertyRow& row) {
    const auto* set = isDataRow(row) ? model::findDataSet(document.dataSets(), row.group) : nullptr;
    const auto* field = set != nullptr ? set->find(row.label) : nullptr;
    if (field == nullptr || field->kind != model::DataKind::Number) {
        return;
    }
    row.kind = PropertyKind::Factor;
    if (const auto* text = row.value ? std::get_if<std::string>(&*row.value) : nullptr) {
        double number = 0.0;
        if (std::from_chars(text->data(), text->data() + text->size(), number).ec == std::errc{}) {
            row.value = number;
        }
    }
}

std::vector<PropertyRow> rowsOf(const model::Document& document, const model::Entity& entity) {
    auto rows = describeSelection(document, std::array{entity.id}, false).rows;
    std::ranges::for_each(rows, [&](PropertyRow& row) { readDataNumber(document, row); });
    rows.insert(rows.begin(), typeRow(std::string{entityTypeName(entity.geometry)}));
    return rows;
}

std::optional<FilterValue> valueOf(const model::Document& document, const PropertyRow& row) {
    if (!row.value) {
        return std::nullopt;
    }
    return std::visit(
        [&](const auto& value) -> std::optional<FilterValue> {
            using V = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<V, std::string> || std::is_same_v<V, double>) {
                return value;
            } else if constexpr (std::is_same_v<V, bool>) {
                return std::string{value ? "Yes" : "No"};
            } else if constexpr (std::is_same_v<V, model::ColorRgb>) {
                return value.byLayer   ? std::string{"ByLayer"}
                       : value.byBlock ? std::string{"ByBlock"}
                                       : std::format("{},{},{}", value.r, value.g, value.b);
            } else if constexpr (std::is_same_v<V, model::Lineweight>) {
                return value.isByLayer()                        ? std::string{"ByLayer"}
                       : value == model::Lineweight::standard() ? std::string{"Default"}
                                                                : std::format("{:.2f} mm", value.hundredths / 100.0);
            } else if constexpr (std::is_same_v<V, model::LinetypeId>) {
                const auto* linetype = document.findLinetype(value);
                return value.isByLayer() || linetype == nullptr ? std::string{"ByLayer"} : linetype->name;
            } else {
                static_assert(std::is_same_v<V, model::LayerId>);
                const auto* layer = document.findLayer(value);
                return layer != nullptr ? std::optional<FilterValue>{layer->name} : std::nullopt;
            }
        },
        *row.value
    );
}

bool compare(const std::string& has, FilterComparison comparison, const std::string& wanted) {
    const bool same = has == wanted || core::commands::matchesPattern(has, wanted);
    return comparison == FilterComparison::Equal ? same : comparison == FilterComparison::NotEqual && !same;
}

bool compare(double has, FilterComparison comparison, double wanted) {
    const bool same = std::abs(has - wanted) < kReadsTheSame;
    switch (comparison) {
        case FilterComparison::Equal: return same;
        case FilterComparison::NotEqual: return !same;
        case FilterComparison::Greater: return !same && has > wanted;
        case FilterComparison::GreaterOrEqual: return same || has > wanted;
        case FilterComparison::Less: return !same && has < wanted;
        case FilterComparison::LessOrEqual: return same || has < wanted;
    }
    return false;
}

/// Written as 2026-12-30, so the order of letters is the order of time.
bool compareDates(const std::string& has, FilterComparison comparison, const std::string& wanted) {
    if (comparison == FilterComparison::Equal || comparison == FilterComparison::NotEqual) {
        return compare(has, comparison, wanted);
    }
    if (has.empty() || wanted.empty()) {
        return false;
    }
    switch (comparison) {
        case FilterComparison::Greater: return has > wanted;
        case FilterComparison::GreaterOrEqual: return has >= wanted;
        case FilterComparison::Less: return has < wanted;
        default: return has <= wanted;
    }
}

bool isMet(const model::Document& document, std::span<const PropertyRow> rows, const FilterCondition& condition) {
    const auto row = std::ranges::find(rows, condition.key, &PropertyRow::key);
    const auto has = row != rows.end() ? valueOf(document, *row) : std::nullopt;
    if (!has) {
        return false;
    }
    if (has->index() != condition.value.index()) { // a number, and one that is not filled in
        return isDataRow(*row) && condition.comparison == FilterComparison::NotEqual;
    }
    if (row->kind == PropertyKind::Date) {
        return compareDates(std::get<std::string>(*has), condition.comparison, std::get<std::string>(condition.value));
    }
    return std::visit(
        [&](const auto& value) {
            return compare(value, condition.comparison, std::get<std::decay_t<decltype(value)>>(condition.value));
        },
        *has
    );
}

/// Those that read the same count as one.
FilterValue rounded(const FilterValue& value) {
    const auto* number = std::get_if<double>(&value);
    return number != nullptr ? FilterValue{std::round(*number / (2 * kReadsTheSame))} : value;
}

} // namespace

std::vector<FilterProperty> filterProperties(const model::Document& document) {
    std::vector<FilterProperty> out{{.row = typeRow()}};
    std::map<std::string, std::size_t, std::less<>> places{{kObjectTypeKey, 0}};
    std::vector<std::map<FilterValue, FilterValue>> values(1);
    for (const auto& entity : document.entities()) {
        if (!canBeSelected(document, entity)) {
            continue;
        }
        for (auto& row : rowsOf(document, entity)) {
            const auto value = valueOf(document, row);
            const auto [place, isNew] = places.try_emplace(row.key, out.size());
            if (isNew) {
                out.push_back({.row = std::move(row)});
                values.emplace_back();
            }
            if (auto& known = values[place->second]; value && known.size() < kMostValues) {
                known.try_emplace(rounded(*value), *value);
            }
        }
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i].row.value.reset();
        for (const auto& [key, value] : values[i]) {
            out[i].values.push_back(value);
        }
    }
    return out;
}

bool matches(const model::Document& document, const model::Entity& entity, const ObjectFilter& filter) {
    if (filter.conditions.empty()) {
        return false;
    }
    const auto rows = rowsOf(document, entity);
    const auto met = [&](const FilterCondition& condition) { return isMet(document, rows, condition); };
    return filter.anyIsEnough ? std::ranges::any_of(filter.conditions, met) : std::ranges::all_of(filter.conditions, met);
}

std::vector<model::EntityId> filterObjects(const model::Document& document, const ObjectFilter& filter) {
    std::vector<model::EntityId> out;
    for (const auto& entity : document.entities()) {
        if (canBeSelected(document, entity) && matches(document, entity, filter)) {
            out.push_back(entity.id);
        }
    }
    return out;
}

std::vector<FilterCondition> conditionsLike(const model::Document& document, std::span<const model::EntityId> objects) {
    std::set<std::string> types;
    for (const auto id : objects) {
        if (const auto* entity = document.findEntity(id)) {
            types.emplace(entityTypeName(entity->geometry));
        }
    }
    std::vector<PropertyRow> rows;
    if (types.size() == 1) {
        rows.push_back(typeRow(*types.begin()));
    }
    for (auto sheet = describeSelection(document, objects); auto& row : sheet.rows) {
        if (row.key == "layer" || row.key == "color") {
            rows.push_back(std::move(row));
        }
    }
    std::vector<FilterCondition> out;
    for (const auto& row : rows) {
        if (auto value = valueOf(document, row)) {
            out.push_back({.key = row.key, .label = row.label, .value = *std::move(value)});
        }
    }
    return out;
}

} // namespace pongocad::tools
