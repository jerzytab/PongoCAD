#include <opencad2d/tools/EntityProperties.hpp>
#include <opencad2d/tools/QuickSelect.hpp>

#include <opencad2d/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <type_traits>
#include <utility>

namespace opencad2d::tools {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

template <typename... Fs>
struct Overloaded : Fs... {
    using Fs::operator()...;
};

// --- Polyline measures (with bulges) ----------------------------------------

double polylineLength(const geo::Polyline& poly) {
    double total = 0.0;
    const std::size_t n = poly.vertices.size();
    for (std::size_t i = 0; i < poly.segmentCount(); ++i) {
        const auto& a = poly.vertices[i];
        const auto& b = poly.vertices[(i + 1) % n];
        if (const auto arc = geo::bulgeToArc(a.position, b.position, a.bulge)) {
            total += arc->length();
        } else {
            total += a.position.distanceTo(b.position);
        }
    }
    return total;
}

/// Enclosed area of a closed polyline: shoelace plus the circular segments.
double polylineArea(const geo::Polyline& poly) {
    double twice = 0.0;
    double segments = 0.0;
    const std::size_t n = poly.vertices.size();
    for (std::size_t i = 0; i < n; ++i) {
        const auto& a = poly.vertices[i];
        const auto& b = poly.vertices[(i + 1) % n];
        twice += a.position.cross(b.position);
        if (const auto arc = geo::bulgeToArc(a.position, b.position, a.bulge)) {
            const double theta = std::abs(4.0 * std::atan(a.bulge));
            const double segment = 0.5 * arc->radius * arc->radius * (theta - std::sin(theta));
            segments += a.bulge > 0.0 ? segment : -segment;
        }
    }
    return std::abs(0.5 * twice + segments);
}

// --- Property definitions ---------------------------------------------------

/// A geometry property of one object type: how to read it and how to set it.
template <typename G>
struct GeometryProperty {
    const char* key;
    const char* label;
    PropertyKind kind;
    std::function<double(const G&)> get;
    /// Returns false when the value is not allowed. Empty: read-only.
    std::function<bool(G&, double)> set;
};

bool positive(double v) {
    return v > geo::kDefaultEps;
}

std::vector<GeometryProperty<geo::LineSegment>> lineProperties() {
    using L = geo::LineSegment;
    return {
        {"start.x", "Początek X", PropertyKind::Number, [](const L& l) { return l.start.x; },
         [](L& l, double v) { l.start.x = v; return true; }},
        {"start.y", "Początek Y", PropertyKind::Number, [](const L& l) { return l.start.y; },
         [](L& l, double v) { l.start.y = v; return true; }},
        {"end.x", "Koniec X", PropertyKind::Number, [](const L& l) { return l.end.x; },
         [](L& l, double v) { l.end.x = v; return true; }},
        {"end.y", "Koniec Y", PropertyKind::Number, [](const L& l) { return l.end.y; },
         [](L& l, double v) { l.end.y = v; return true; }},
        {"delta.x", "Delta X", PropertyKind::Number, [](const L& l) { return l.end.x - l.start.x; }, {}},
        {"delta.y", "Delta Y", PropertyKind::Number, [](const L& l) { return l.end.y - l.start.y; }, {}},
        {"length", "Długość", PropertyKind::Number, [](const L& l) { return l.length(); },
         [](L& l, double v) {
             if (!positive(v) || l.length() <= geo::kDefaultEps) {
                 return false;
             }
             l.end = l.start + l.direction() * v;
             return true;
         }},
        {"angle", "Kąt", PropertyKind::Angle,
         [](const L& l) { return (l.end - l.start).angle().normalizedTwoPi().degrees(); }, {}},
    };
}

std::vector<GeometryProperty<geo::Circle>> circleProperties() {
    using C = geo::Circle;
    return {
        {"center.x", "Środek X", PropertyKind::Number, [](const C& c) { return c.center.x; },
         [](C& c, double v) { c.center.x = v; return true; }},
        {"center.y", "Środek Y", PropertyKind::Number, [](const C& c) { return c.center.y; },
         [](C& c, double v) { c.center.y = v; return true; }},
        {"radius", "Promień", PropertyKind::Number, [](const C& c) { return c.radius; },
         [](C& c, double v) { c.radius = v; return positive(v); }},
        {"diameter", "Średnica", PropertyKind::Number, [](const C& c) { return 2.0 * c.radius; },
         [](C& c, double v) { c.radius = v / 2.0; return positive(v); }},
        {"circumference", "Obwód", PropertyKind::Number, [](const C& c) { return c.circumference(); },
         [](C& c, double v) { c.radius = v / geo::kTwoPi; return positive(v); }},
        {"area", "Pole", PropertyKind::Number, [](const C& c) { return c.area(); },
         [](C& c, double v) { c.radius = std::sqrt(std::max(v, 0.0) / geo::kPi); return positive(v); }},
    };
}

std::vector<GeometryProperty<geo::Arc>> arcProperties() {
    using A = geo::Arc;
    return {
        {"center.x", "Środek X", PropertyKind::Number, [](const A& a) { return a.center.x; },
         [](A& a, double v) { a.center.x = v; return true; }},
        {"center.y", "Środek Y", PropertyKind::Number, [](const A& a) { return a.center.y; },
         [](A& a, double v) { a.center.y = v; return true; }},
        {"radius", "Promień", PropertyKind::Number, [](const A& a) { return a.radius; },
         [](A& a, double v) { a.radius = v; return positive(v); }},
        {"startAngle", "Kąt początkowy", PropertyKind::Angle,
         [](const A& a) { return a.startAngle.normalizedTwoPi().degrees(); },
         [](A& a, double v) { a.startAngle = geo::Angle::fromDegrees(v); return true; }},
        {"endAngle", "Kąt końcowy", PropertyKind::Angle,
         [](const A& a) { return a.endAngle.normalizedTwoPi().degrees(); },
         [](A& a, double v) { a.endAngle = geo::Angle::fromDegrees(v); return true; }},
        {"totalAngle", "Kąt całkowity", PropertyKind::Angle, [](const A& a) { return a.sweepAngle().degrees(); }, {}},
        {"arcLength", "Długość łuku", PropertyKind::Number, [](const A& a) { return a.length(); }, {}},
    };
}

std::vector<GeometryProperty<geo::Polyline>> polylineProperties(bool closed) {
    using P = geo::Polyline;
    std::vector<GeometryProperty<P>> out{
        {"vertices", "Wierzchołki", PropertyKind::Number,
         [](const P& p) { return static_cast<double>(p.vertices.size()); }, {}},
        {"length", "Długość", PropertyKind::Number, [](const P& p) { return polylineLength(p); }, {}},
    };
    if (closed) {
        out.push_back({"area", "Pole", PropertyKind::Number, [](const P& p) { return polylineArea(p); }, {}});
    }
    return out;
}

// --- Gathering --------------------------------------------------------------

std::vector<const model::Entity*> entitiesOf(const model::Document& doc, std::span<const model::EntityId> ids) {
    std::vector<const model::Entity*> out;
    for (const auto id : ids) {
        if (const auto* entity = doc.findEntity(id)) {
            out.push_back(entity);
        }
    }
    return out;
}

/// The common value, or nullopt when the objects differ.
template <typename T, typename Get, typename Same>
std::optional<T> common(const std::vector<const model::Entity*>& entities, Get get, Same same) {
    std::optional<T> value;
    for (const auto* entity : entities) {
        const T current = get(*entity);
        if (!value) {
            value = current;
        } else if (!same(*value, current)) {
            return std::nullopt;
        }
    }
    return value;
}

bool sameNumber(double a, double b) {
    return geo::isClose(a, b, 1e-9);
}

template <typename G>
void appendGeometryRows(
    PropertySheet& sheet,
    const std::vector<const model::Entity*>& entities,
    const std::vector<GeometryProperty<G>>& properties
) {
    for (const auto& property : properties) {
        const auto value = common<double>(
            entities, [&](const model::Entity& e) { return property.get(std::get<G>(e.geometry)); }, sameNumber
        );
        PropertyRow row{property.key, "Geometria", property.label, property.kind, std::nullopt, !property.set};
        if (value) {
            row.value = *value;
        }
        sheet.rows.push_back(std::move(row));
    }
}

/// Edits one geometry property of every object of type G; nullopt if not allowed.
template <typename G>
std::optional<std::vector<model::Entity>> editGeometry(
    const std::vector<const model::Entity*>& entities,
    const std::vector<GeometryProperty<G>>& properties,
    std::string_view key,
    double value
) {
    const auto it = std::ranges::find_if(properties, [&](const auto& p) { return key == p.key; });
    if (it == properties.end() || !it->set) {
        return std::nullopt;
    }
    std::vector<model::Entity> after;
    for (const auto* entity : entities) {
        auto updated = *entity;
        if (!it->set(std::get<G>(updated.geometry), value)) {
            return std::nullopt;
        }
        after.push_back(std::move(updated));
    }
    return after;
}

} // namespace

std::string_view entityTypeName(const model::EntityGeometry& geometry) noexcept {
    return std::visit(
        Overloaded{
            [](const geo::LineSegment&) { return std::string_view{"Linia"}; },
            [](const geo::Circle&) { return std::string_view{"Okrąg"}; },
            [](const geo::Arc&) { return std::string_view{"Łuk"}; },
            [](const geo::Polyline&) { return std::string_view{"Polilinia"}; },
        },
        geometry
    );
}

PropertySheet describeSelection(const model::Document& document, std::span<const model::EntityId> selection) {
    const auto entities = entitiesOf(document, selection);
    PropertySheet sheet;
    if (entities.empty()) {
        sheet.title = "Brak wyboru";
        return sheet;
    }
    const auto typeIndex = entities.front()->geometry.index();
    const bool sameType = std::ranges::all_of(entities, [&](const auto* e) { return e->geometry.index() == typeIndex; });
    const auto count = entities.size();
    if (sameType) {
        const auto name = entityTypeName(entities.front()->geometry);
        sheet.title = count == 1 ? std::string{name} : std::format("{} ({})", name, count);
    } else {
        sheet.title = std::format("Wszystkie ({})", count);
    }

    const auto layer = common<model::LayerId>(
        entities, [](const model::Entity& e) { return e.layerId; }, std::equal_to<>{}
    );
    const auto color = common<model::ColorRgb>(
        entities, [](const model::Entity& e) { return e.color; }, std::equal_to<>{}
    );
    PropertyRow layerRow{"layer", "Ogólne", "Warstwa", PropertyKind::Layer, std::nullopt, false};
    if (layer) {
        layerRow.value = *layer;
    }
    PropertyRow colorRow{"color", "Ogólne", "Kolor", PropertyKind::Color, std::nullopt, false};
    if (color) {
        colorRow.value = *color;
    }
    sheet.rows.push_back(std::move(colorRow));
    sheet.rows.push_back(std::move(layerRow));

    if (!sameType) {
        return sheet;
    }
    std::visit(
        Overloaded{
            [&](const geo::LineSegment&) { appendGeometryRows(sheet, entities, lineProperties()); },
            [&](const geo::Circle&) { appendGeometryRows(sheet, entities, circleProperties()); },
            [&](const geo::Arc&) { appendGeometryRows(sheet, entities, arcProperties()); },
            [&](const geo::Polyline&) {
                const auto closed = common<bool>(
                    entities, [](const model::Entity& e) { return std::get<geo::Polyline>(e.geometry).closed; },
                    std::equal_to<>{}
                );
                PropertyRow closedRow{"closed", "Geometria", "Zamknięta", PropertyKind::Flag, std::nullopt, false};
                if (closed) {
                    closedRow.value = *closed;
                }
                sheet.rows.push_back(std::move(closedRow));
                appendGeometryRows(sheet, entities, polylineProperties(closed.value_or(false)));
            },
        },
        entities.front()->geometry
    );
    return sheet;
}

std::unique_ptr<core::commands::Command> makePropertyChange(
    const model::Document& document,
    std::span<const model::EntityId> selection,
    std::string_view key,
    const PropertyValue& value
) {
    const auto entities = entitiesOf(document, selection);
    if (entities.empty()) {
        return nullptr;
    }
    std::optional<std::vector<model::Entity>> after;

    if (key == "layer") {
        const auto* layer = std::get_if<model::LayerId>(&value);
        if (layer == nullptr || document.findLayer(*layer) == nullptr) {
            return nullptr;
        }
        after.emplace();
        for (const auto* e : entities) {
            auto updated = *e;
            updated.layerId = *layer;
            after->push_back(std::move(updated));
        }
    } else if (key == "color") {
        const auto* color = std::get_if<model::ColorRgb>(&value);
        if (color == nullptr) {
            return nullptr;
        }
        after.emplace();
        for (const auto* e : entities) {
            auto updated = *e;
            updated.color = *color;
            after->push_back(std::move(updated));
        }
    } else {
        const auto typeIndex = entities.front()->geometry.index();
        if (!std::ranges::all_of(entities, [&](const auto* e) { return e->geometry.index() == typeIndex; })) {
            return nullptr;
        }
        if (key == "closed") {
            const auto* flag = std::get_if<bool>(&value);
            if (flag == nullptr || !std::holds_alternative<geo::Polyline>(entities.front()->geometry)) {
                return nullptr;
            }
            after.emplace();
            for (const auto* e : entities) {
                auto updated = *e;
                auto& poly = std::get<geo::Polyline>(updated.geometry);
                if (*flag && poly.vertices.size() < 3) {
                    return nullptr;
                }
                poly.closed = *flag;
                after->push_back(std::move(updated));
            }
        } else {
            const auto* number = std::get_if<double>(&value);
            if (number == nullptr || !std::isfinite(*number)) {
                return nullptr;
            }
            after = std::visit(
                Overloaded{
                    [&](const geo::LineSegment&) { return editGeometry(entities, lineProperties(), key, *number); },
                    [&](const geo::Circle&) { return editGeometry(entities, circleProperties(), key, *number); },
                    [&](const geo::Arc&) { return editGeometry(entities, arcProperties(), key, *number); },
                    [&](const geo::Polyline&) -> std::optional<std::vector<model::Entity>> { return std::nullopt; },
                },
                entities.front()->geometry
            );
        }
    }
    if (!after) {
        return nullptr;
    }

    // Keep only objects that actually change; nothing changing means no command.
    std::vector<model::Entity> before;
    std::vector<model::Entity> changed;
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const auto& old = *entities[i];
        const auto& updated = (*after)[i];
        const bool same = old.layerId == updated.layerId && old.color == updated.color
            && old.geometry.index() == updated.geometry.index()
            && std::visit(
                [&](const auto& g) {
                    using G = std::decay_t<decltype(g)>;
                    const auto& h = std::get<G>(updated.geometry);
                    if constexpr (std::is_same_v<G, geo::LineSegment>) {
                        return geo::areClose(g.start, h.start, 1e-12) && geo::areClose(g.end, h.end, 1e-12);
                    } else if constexpr (std::is_same_v<G, geo::Circle>) {
                        return geo::areClose(g.center, h.center, 1e-12) && geo::isClose(g.radius, h.radius, 1e-12);
                    } else if constexpr (std::is_same_v<G, geo::Arc>) {
                        return geo::areClose(g.center, h.center, 1e-12) && geo::isClose(g.radius, h.radius, 1e-12)
                            && geo::isClose(g.startAngle.radians(), h.startAngle.radians(), 1e-12)
                            && geo::isClose(g.endAngle.radians(), h.endAngle.radians(), 1e-12);
                    } else {
                        return g.closed == h.closed;
                    }
                },
                old.geometry
            );
        if (!same) {
            before.push_back(old);
            changed.push_back(updated);
        }
    }
    if (changed.empty()) {
        return nullptr;
    }
    return std::make_unique<core::commands::ModifyEntitiesCommand>(
        std::move(before), std::move(changed), "WŁAŚCIWOŚCI"
    );
}

// --- SZYBWYB ----------------------------------------------------------------

std::vector<model::EntityId> quickSelect(
    const model::Document& document,
    const QuickSelectQuery& query,
    std::span<const model::EntityId> currentSelection
) {
    const auto typeMatches = [&](const model::EntityGeometry& g) {
        switch (query.type) {
            case QuickSelectType::Any:
                return true;
            case QuickSelectType::Line:
                return std::holds_alternative<geo::LineSegment>(g);
            case QuickSelectType::Circle:
                return std::holds_alternative<geo::Circle>(g);
            case QuickSelectType::Arc:
                return std::holds_alternative<geo::Arc>(g);
            case QuickSelectType::Polyline:
                return std::holds_alternative<geo::Polyline>(g);
        }
        return false;
    };
    std::vector<model::EntityId> out;
    for (const auto& entity : document.entities()) {
        if (query.withinSelection && std::ranges::find(currentSelection, entity.id) == currentSelection.end()) {
            continue;
        }
        if (const auto* layer = document.findLayer(entity.layerId)) {
            if (!layer->visible || layer->frozen || layer->locked) {
                continue;
            }
        }
        if (!typeMatches(entity.geometry)) {
            continue;
        }
        if (query.layer && ((entity.layerId == *query.layer) == query.layerNot)) {
            continue;
        }
        if (query.color && ((entity.color == *query.color) == query.colorNot)) {
            continue;
        }
        out.push_back(entity.id);
    }
    return out;
}

} // namespace opencad2d::tools
