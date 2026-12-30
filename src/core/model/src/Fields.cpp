#include <pongocad/core/model/Fields.hpp>

#include <pongocad/core/model/Measure.hpp>
#include <pongocad/core/model/ObjectData.hpp>
#include <pongocad/core/text/Language.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <utility>

namespace pongocad::core::model {

namespace geo = geometry;

namespace {

/// A field is one line: its value never breaks the text.
std::string oneLine(std::string value) {
    std::ranges::replace(value, '\n', ' ');
    return value.empty() ? std::string{kEmptyField} : value;
}

std::string fileName(std::string_view path, bool folder, bool extension) {
    const auto slash = path.find_last_of("/\\");
    const auto name = slash == std::string_view::npos ? 0 : slash + 1;
    const auto dot = path.find_last_of('.');
    const auto end = extension || dot == std::string_view::npos || dot <= name ? path.size() : dot;
    return std::string{folder ? path.substr(0, end) : path.substr(name, end - name)};
}

std::string sheetValue(const Document& document, SpaceId space, geo::TextFieldKind kind) {
    const auto& layouts = document.layouts();
    if (kind == geo::TextFieldKind::SheetCount) {
        return std::to_string(layouts.size());
    }
    const auto sheet = std::ranges::find(layouts, space, &Layout::id);
    if (sheet == layouts.end()) {
        return {}; // the model
    }
    return kind == geo::TextFieldKind::SheetName ? sheet->name : std::to_string(sheet - layouts.begin() + 1);
}

/// Where the object is: its centre, position or first point.
std::optional<geo::Vec2> placeOf(const EntityGeometry& geometry) {
    return std::visit(
        [](const auto& g) -> std::optional<geo::Vec2> {
            if constexpr (requires { geo::Vec2{g.center}; }) {
                return g.center;
            } else if constexpr (requires { geo::Vec2{g.position}; }) {
                return g.position;
            } else if constexpr (requires { geo::Vec2{g.start}; }) {
                return g.start;
            } else if constexpr (requires { g.vertices.front().position; }) {
                return g.vertices.empty() ? std::nullopt : std::optional{g.vertices.front().position};
            } else {
                return std::nullopt;
            }
        },
        geometry
    );
}

std::optional<double> numberOf(const EntityGeometry& geometry, geo::TextObjectValue value) {
    using enum geo::TextObjectValue;
    switch (value) {
        case Area:
            return measureArea(geometry).transform([](const AreaMeasure& m) { return m.area; });
        case Length:
            if (const auto length = curveLength(geometry)) {
                return length;
            }
            return measureArea(geometry).transform([](const AreaMeasure& m) { return m.length; });
        case Radius:
        case Diameter: {
            const double times = value == Radius ? 1.0 : 2.0;
            if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
                return circle->radius * times;
            }
            if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
                return arc->radius * times;
            }
            return std::nullopt;
        }
        case X: return placeOf(geometry).transform([](const geo::Vec2& p) { return p.x; });
        case Y: return placeOf(geometry).transform([](const geo::Vec2& p) { return p.y; });
        case Layer:
        case Data: break;
    }
    return std::nullopt;
}

int digitsAt(std::string_view text, std::size_t from, std::size_t count) {
    int out = 0;
    std::from_chars(text.data() + from, text.data() + from + count, out);
    return out;
}

const DataField* dataFieldOf(const Document& document, const geo::TextField& field) {
    const auto* set = findDataSet(document.dataSets(), field.dataSet);
    return set != nullptr ? set->find(field.dataField) : nullptr;
}

/// Numbers with a point; empty when it is not filled in.
std::string dataLetters(const Document& document, const Entity& entity, const geo::TextField& field) {
    const auto* described = dataFieldOf(document, field);
    if (described == nullptr || !entity.data || !entity.data->sets.contains(field.dataSet)) {
        return std::string{kLostField};
    }
    std::string value{entity.data->value(field.dataSet, field.dataField)};
    if (described->kind == DataKind::Flag) {
        return std::string{text::shown(value == kDataYes ? "Yes" : "No")};
    }
    if (described->kind == DataKind::Date && !field.format.empty() && value.size() == 10) { // 2026-12-30
        return formatTime({digitsAt(value, 0, 4), digitsAt(value, 5, 2), digitsAt(value, 8, 2), 0, 0}, field.format);
    }
    if (described->kind == DataKind::Number && field.decimals) {
        double number = 0.0;
        if (std::from_chars(value.data(), value.data() + value.size(), number).ec == std::errc{}) {
            return std::format("{:.{}f}", number, std::clamp(*field.decimals, 0, DrawingUnits::kMostPrecision));
        }
    }
    return value;
}

std::string objectValue(const Document& document, const geo::TextField& field) {
    const auto* entity = document.findEntity(EntityId{field.object});
    if (entity == nullptr) {
        return std::string{kLostField};
    }
    if (field.value == geo::TextObjectValue::Layer) {
        const auto* layer = document.findLayer(entity->layerId);
        return layer != nullptr ? layer->name : std::string{kLostField};
    }
    if (field.value == geo::TextObjectValue::Data) {
        return dataLetters(document, *entity, field);
    }
    const auto number = numberOf(entity->geometry, field.value);
    if (!number) {
        return std::string{kLostField};
    }
    auto units = document.units();
    if (field.decimals) {
        units.lengthPrecision = std::clamp(*field.decimals, 0, DrawingUnits::kMostPrecision);
    }
    const double shown = *number * field.factor;
    return field.value == geo::TextObjectValue::Area ? formatArea(units, shown) : formatLength(units, shown);
}

/// Calls change(field) for every field of a text; false makes letters of it.
template <typename Change>
void changeFields(EntityGeometry& geometry, const Change& change) {
    if (!hasFields(geometry)) {
        return;
    }
    if (auto* table = std::get_if<geo::Table>(&geometry)) {
        std::erase_if(table->fields, [&](geo::CellField& cell) { return !change(cell.field); });
        return;
    }
    auto& text = std::get<geo::Text>(geometry);
    auto runs = text.runs;
    for (auto& run : runs) {
        if (run.format.field && !change(*run.format.field)) {
            run.format.field.reset();
        }
    }
    text.setRuns(std::move(runs));
}

} // namespace

std::string formatTime(const FieldTime& time, std::string_view format) {
    struct Part {
        std::string_view name;
        int value;
        int digits;
    };
    const std::array parts{ // the longer of two alike first
        Part{"yyyy", time.year, 4}, Part{"yy", time.year % 100, 2}, Part{"MM", time.month, 2}, Part{"M", time.month, 1},
        Part{"dd", time.day, 2},    Part{"d", time.day, 1},         Part{"HH", time.hour, 2},  Part{"H", time.hour, 1},
        Part{"mm", time.minute, 2},
    };
    std::string out;
    while (!format.empty()) {
        const auto part = std::ranges::find_if(parts, [&](const Part& p) { return format.starts_with(p.name); });
        if (part != parts.end()) {
            out += std::format("{:0{}}", part->value, part->digits);
            format.remove_prefix(part->name.size());
        } else {
            out += format.front();
            format.remove_prefix(1);
        }
    }
    return out;
}

std::optional<std::string> fieldValue(
    const Document& document, SpaceId space, const geo::TextField& field, const FieldFacts* facts
) {
    using enum geo::TextFieldKind;
    switch (field.kind) {
        case Date:
        case SaveDate:
            if (facts == nullptr || (field.kind == SaveDate && !facts->saving)) {
                return std::nullopt;
            }
            return oneLine(formatTime(facts->now, field.format));
        case FileName:
        case FilePath:
            if (facts == nullptr) {
                return std::nullopt;
            }
            return oneLine(fileName(facts->file, field.kind == FilePath, field.extension));
        case Title: return oneLine(document.project().title);
        case Author: return oneLine(document.project().author);
        case Notes: return oneLine(document.project().notes);
        case SheetName:
        case SheetNumber:
        case SheetCount: return oneLine(sheetValue(document, space, field.kind));
        case Object: return oneLine(objectValue(document, field));
    }
    return std::nullopt;
}

std::optional<std::string> cellFieldValue(
    const Document& document, SpaceId space, const geo::Table& table, const geo::TextField& field, const FieldFacts* facts
) {
    auto letters = fieldValue(document, space, field, facts);
    const auto isNumber = [&] {
        if (field.value == geo::TextObjectValue::Data) {
            const auto* described = dataFieldOf(document, field);
            return described != nullptr && described->kind == DataKind::Number;
        }
        return field.value != geo::TextObjectValue::Layer;
    };
    if (letters && field.kind == geo::TextFieldKind::Object && isNumber()) {
        const auto isDigit = [](char c) { return c >= '0' && c <= '9'; };
        for (std::size_t i = 0; i + 1 < letters->size(); ++i) {
            if ((*letters)[i] == '.' && isDigit((*letters)[i + 1])) { // not the one of "sq. in"
                (*letters)[i] = table.style.decimalSeparator;
            }
        }
    }
    return letters;
}

bool hasFieldValue(const EntityGeometry& geometry, geo::TextObjectValue value) {
    return value == geo::TextObjectValue::Layer || numberOf(geometry, value).has_value();
}

std::vector<Entity> textsWithNewFields(const Document& document, const FieldFacts* facts) {
    std::vector<Entity> out;
    for (const auto& entity : document.entities()) {
        if (!hasFields(entity.geometry)) {
            continue;
        }
        auto updated = entity;
        auto* table = std::get_if<geo::Table>(&updated.geometry);
        const auto lettersOf = [&](const geo::TextField& field) {
            return table != nullptr ? cellFieldValue(document, entity.space, *table, field, facts)
                                    : fieldValue(document, entity.space, field, facts);
        };
        const bool changed = table != nullptr ? table->writeFields(lettersOf) : std::get<geo::Text>(updated.geometry).writeFields(lettersOf);
        if (changed) {
            out.push_back(std::move(updated));
        }
    }
    return out;
}

bool hasFields(const EntityGeometry& geometry) noexcept {
    if (const auto* table = std::get_if<geo::Table>(&geometry)) {
        return !table->fields.empty();
    }
    const auto* text = std::get_if<geo::Text>(&geometry);
    return text != nullptr && std::ranges::any_of(text->runs, [](const geo::TextRun& run) { return run.format.field.has_value(); });
}

bool hasDataFields(const EntityGeometry& geometry) {
    const auto isOfData = [](const geo::TextField& field) {
        return field.kind == geo::TextFieldKind::Object && field.value == geo::TextObjectValue::Data;
    };
    if (const auto* table = std::get_if<geo::Table>(&geometry)) {
        return std::ranges::any_of(table->fields, isOfData, &geo::CellField::field);
    }
    const auto* text = std::get_if<geo::Text>(&geometry);
    return text != nullptr && std::ranges::any_of(text->runs, [&](const geo::TextRun& run) {
        return run.format.field && isOfData(*run.format.field);
    });
}

void changeEachField(EntityGeometry& geometry, const std::function<void(geo::TextField&)>& change) {
    changeFields(geometry, [&](geo::TextField& field) {
        change(field);
        return true;
    });
}

void dropFields(EntityGeometry& geometry) {
    changeFields(geometry, [](const geo::TextField&) { return false; });
}

void redirectFields(EntityGeometry& geometry, const std::function<std::optional<EntityId>(EntityId)>& other) {
    changeFields(geometry, [&](geo::TextField& field) {
        if (field.kind != geo::TextFieldKind::Object) {
            return true;
        }
        const auto id = other(EntityId{field.object});
        field.object = id ? id->value : 0;
        return id.has_value();
    });
}

} // namespace pongocad::core::model
