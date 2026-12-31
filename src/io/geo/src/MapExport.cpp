#include <pongocad/io/geo/MapExport.hpp>

#include "SamePoint.hpp"

#include <pongocad/core/geometry/Flatten.hpp>
#include <pongocad/core/model/References.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <optional>
#include <utility>
#include <variant>

namespace pongocad::io::geo {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using geo::Vec2;
using Kind = Feature::Kind;

/// The shape of an object on a map; without parts for those that have none.
class Shape {
public:
    explicit Shape(double chordError) noexcept : error_{chordError} {}

    Feature operator()(const geo::Point& one) const { return point(one.position); }
    Feature operator()(const geo::Text& one) const { return point(one.position); }
    Feature operator()(const model::Insert& one) const { return one.block && !model::isReference(*one.block) ? point(one.position) : Feature{}; }
    Feature operator()(const geo::LineSegment& one) const { return line({one.start, one.end}, false); }
    Feature operator()(const geo::Arc& one) const { return line(geo::flattened(one, error_), false); }
    Feature operator()(const geo::Circle& one) const { return line(geo::flattened(geo::Arc{one.center, one.radius, {}, {}}, error_, true), true); }
    Feature operator()(const geo::Ellipse& one) const { return line(geo::flattened(one, error_), one.isFull()); }
    Feature operator()(const geo::Spline& one) const { return line(geo::flattened(one, error_), one.closed); }
    Feature operator()(const geo::Polyline& one) const { return line(geo::flattened(one, error_), one.closed); }
    Feature operator()(const geo::Region& one) const { return loops(one.loops); }
    Feature operator()(const geo::Hatch& one) const { return one.cover ? Feature{} : loops(one.loops); }
    template <typename Other>
    Feature operator()(const Other&) const { return {}; }

private:
    static Feature point(const Vec2& at) { return {.kind = Kind::Points, .parts = {{at}}}; }

    static void addPart(Feature& to, std::vector<Vec2> points) {
        const auto same = std::ranges::unique(points, isSame);
        points.erase(same.begin(), same.end());
        if (to.kind == Kind::Areas && points.size() > 1 && isSame(points.front(), points.back())) {
            points.pop_back();
        }
        if (points.size() >= (to.kind == Kind::Areas ? 3U : 2U)) {
            to.parts.push_back(std::move(points));
        }
    }

    static Feature line(std::vector<Vec2> points, bool closed) {
        Feature out{.kind = closed ? Kind::Areas : Kind::Lines};
        addPart(out, std::move(points));
        return out;
    }

    Feature loops(const std::vector<geo::Polyline>& loops) const {
        Feature out{.kind = Kind::Areas};
        for (const auto& loop : loops) {
            addPart(out, geo::flattened(loop, error_));
        }
        return out;
    }

    double error_;
};

/// A layer that is being filled in: fields are added when the first object has them.
class Sheet {
public:
    void add(Feature feature) {
        set_.features.push_back(std::move(feature));
    }

    /// Of the feature added last. `source` tells fields of one name apart, such as those of two data sets.
    void tell(const std::string& source, const model::DataField& field, std::string value) {
        if (value.empty()) {
            return;
        }
        const auto [known, isNew] = places_.try_emplace(std::pair{source, field.name}, set_.fields.size());
        if (isNew) {
            const auto taken = [&](const std::string& name) { return std::ranges::contains(set_.fields, name, &model::DataField::name); };
            auto name = field.name;
            if (taken(name) && !source.empty()) {
                name = source + " " + name;
            }
            for (int next = 2; taken(name); ++next) {
                name = std::format("{} {}", field.name, next);
            }
            set_.fields.push_back({name, field.kind, field.options});
        }
        auto& values = set_.features.back().values;
        values.resize(std::max(values.size(), known->second + 1));
        values[known->second] = std::move(value);
    }

    [[nodiscard]] FeatureSet take() {
        for (auto& feature : set_.features) {
            feature.values.resize(set_.fields.size());
        }
        return std::move(set_);
    }

private:
    FeatureSet set_{};
    std::map<std::pair<std::string, std::string>, std::size_t> places_{};
};

std::string rounded(double value) {
    constexpr double kDigits = 1e6;
    return std::format("{}", std::round(value * kDigits) / kDigits + 0.0);
}

/// What the object shows, which a point does not.
void tellLooks(Sheet& to, const model::Entity& entity, const ExportNames& names) {
    const auto text = [&](const std::string& name, const std::string& value) {
        const model::DataField field{name, model::DataKind::Text, {}};
        to.tell({}, field, model::dataValueFrom(field, value).value_or(std::string{}));
    };
    const auto number = [&](const std::string& name, double value) { to.tell({}, {name, model::DataKind::Number, {}}, rounded(value)); };
    if (const auto* words = std::get_if<geo::Text>(&entity.geometry)) {
        text(names.text, words->content);
        number(names.height, words->height);
        number(names.rotation, words->rotation.degrees());
    } else if (const auto* insert = std::get_if<model::Insert>(&entity.geometry)) {
        text(names.block, insert->blockName());
        number(names.rotation, insert->rotation.degrees());
        for (const auto* definition : model::attributesOf(*insert->block)) {
            text(definition->content, model::attributeValue(*insert, *definition));
        }
    }
}

void tellData(Sheet& to, const model::Entity& entity, const std::vector<model::DataSet>& sets) {
    if (!entity.data) {
        return;
    }
    for (const auto& [name, values] : entity.data->sets) {
        const auto* set = model::findDataSet(sets, name);
        for (const auto& [field, value] : values) {
            const auto* known = set != nullptr ? set->find(field) : nullptr;
            to.tell(name, known != nullptr ? *known : model::DataField{field, model::DataKind::Text, {}}, value);
        }
    }
}

} // namespace

MapExport mapExport(const model::Document& document, std::span<const model::Entity* const> objects, const PlacedMap::Place& place, double chordError,
                    const ExportNames& names) {
    MapExport out;
    std::map<std::pair<std::string, Kind>, Sheet> sheets;
    for (const auto* entity : objects) {
        auto feature = std::visit(Shape{chordError}, entity->geometry);
        const bool lost = std::ranges::any_of(feature.parts, [&](std::vector<Vec2>& part) {
            return std::ranges::any_of(part, [&](Vec2& p) {
                const auto there = place(p);
                p = there.value_or(p);
                return !there || !isOnMap(*there);
            });
        });
        if (lost || feature.parts.empty()) {
            ++out.leftOut;
            continue;
        }
        const auto* layer = document.findLayer(entity->layerId);
        auto& sheet = sheets[{layer != nullptr ? layer->name : std::string{"0"}, feature.kind}];
        sheet.add(std::move(feature));
        tellLooks(sheet, *entity, names);
        tellData(sheet, *entity, document.dataSets());
    }
    for (auto& [key, sheet] : sheets) {
        const auto& [layer, kind] = key;
        const auto kinds = std::ranges::count_if(sheets, [&](const auto& one) { return one.first.first == layer; });
        const auto& ending = kind == Kind::Points ? names.points : kind == Kind::Lines ? names.lines : names.areas;
        out.sheets.push_back({kinds > 1 ? layer + " " + ending : layer, sheet.take()});
    }
    return out;
}

} // namespace pongocad::io::geo
