#include "DxfDrawingConstraints.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/BlockFormulas.hpp>
#include <pongocad/core/model/BlockTies.hpp>
#include <pongocad/core/model/Calculator.hpp>
#include <pongocad/core/model/ConstraintSolver.hpp>

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace pongocad::io::dxf {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using Measure = model::MeasureKind;

bool isNear(double a, double b) noexcept {
    return std::abs(a - b) <= 1e-3 * std::max({1.0, std::abs(a), std::abs(b)});
}

bool isNumber(const std::string& formula) {
    char* end = nullptr;
    static_cast<void>(std::strtod(formula.c_str(), &end));
    return end == formula.c_str() + formula.size();
}

/// One space of a file after its objects have been made.
class Reader {
public:
    Reader(const RawDrawingTies& raw, const model::Document& document, const std::unordered_map<std::uint64_t, model::EntityId>& ids)
        : raw_{raw}, ids_{ids}, find_{model::lookupIn(document)} {}

    [[nodiscard]] model::BlockBehavior read(const RawConstraints& space) const {
        model::BlockBehavior out;
        for (auto constraint : space.constraints) {
            if (!place(constraint.places) || isOneCorner(constraint, find_)) {
                continue;
            }
            model::BlockBehavior alone;
            alone.constraints = {std::move(constraint)};
            if (model::canHold(alone.constraints[0], find_)) {
                model::measureAll(alone, find_);
                if (model::holds(alone.constraints[0], find_)) {
                    out.constraints.push_back(std::move(alone.constraints[0]));
                }
            }
        }
        out.variables = space.variables;
        for (const auto& raw : space.measures) {
            if (auto p = measured(raw); p && !out.has(p->name)) {
                out.parameters.push_back(std::move(*p));
            }
        }
        settleFormulas(out);
        return out;
    }

private:
    const RawDrawingTies& raw_;
    const std::unordered_map<std::uint64_t, model::EntityId>& ids_;
    model::EntityLookup find_;

    /// Ids instead of handles, and numbers of sides instead of identifiers.
    [[nodiscard]] bool place(std::vector<model::ConstraintPlace>& places) const {
        return std::ranges::all_of(places, [&](model::ConstraintPlace& its) {
            const auto handle = its.object.value;
            const auto id = ids_.find(handle);
            if (id == ids_.end()) {
                return false;
            }
            its.object = id->second;
            if (!std::holds_alternative<geo::Polyline>(find_(its.object)->geometry)) {
                its.part = 0;
                return true;
            }
            const auto side = sideOf(raw_.vertices.contains(handle) ? raw_.vertices.at(handle) : std::vector<std::uint32_t>{}, its.part);
            its.part = side.value_or(0);
            return side.has_value();
        });
    }

    [[nodiscard]] std::optional<model::BlockParameter> measured(const RawMeasure& raw) const {
        auto p = parameterOf(raw);
        if (isNumber(p.formula)) {
            p.formula.clear();
        }
        if (!place(p.measure->places) || !model::canMeasure(*p.measure, find_)) {
            return std::nullopt;
        }
        model::BlockBehavior alone;
        alone.parameters = {std::move(p)};
        model::measureAll(alone, find_);
        auto& its = alone.parameters.front();
        return meetsTold(its, raw.value) ? std::optional{std::move(its)} : std::nullopt;
    }

    /// Formulas that need what has been left out, or give something else than
    /// what is drawn, become numbers.
    static void settleFormulas(model::BlockBehavior& behavior) {
        const auto counted = model::withFormulas(behavior, {});
        for (std::size_t i = 0; i < behavior.parameters.size(); ++i) {
            auto& p = behavior.parameters[i];
            if (!counted || !isNear(counted->values[i].x, p.drawnValue().x)) {
                p.formula.clear();
            }
        }
        if (!counted) {
            std::erase_if(behavior.variables, [](const auto& v) { return !isNumber(v.formula); });
        }
    }
};

/// Writes numbers instead of the formulas that AutoCAD does not understand.
void simplify(model::BlockBehavior& behavior, const std::vector<double>& variables) {
    if (networkNames(behavior)) {
        return;
    }
    const auto isKnown = [&](const std::string& formula) {
        auto alone = behavior;
        std::ranges::for_each(alone.parameters, [](auto& p) { p.formula.clear(); });
        std::ranges::for_each(alone.variables, [](auto& v) { v.formula = "0"; });
        alone.variables.push_back({"\x01", formula});
        return networkNames(alone).has_value();
    };
    for (auto& p : behavior.parameters) {
        if (!isKnown(p.formula)) {
            p.formula.clear();
        }
    }
    for (std::size_t i = 0; i < behavior.variables.size(); ++i) {
        if (auto& v = behavior.variables[i]; !isKnown(v.formula)) {
            v.formula = model::calcText({variables[i], 0.0, false});
        }
    }
}

model::BlockBehavior writable(const model::Document& document, model::SpaceId space) {
    const auto find = model::lookupIn(document);
    const auto& all = document.ties();
    model::CopyMap same;
    for (const auto& entity : model::tiedObjects(document)) {
        if (entity.space == space && canBeTied(entity.geometry)) {
            same.emplace(entity.id, entity.id);
        }
    }
    model::BlockBehavior out;
    model::tieCopies(out, all, find, {&same, 1}, find, false);
    if (const auto counted = model::withFormulas(all, {}); space.isModel() && counted) { // it has those that nothing uses too
        for (std::size_t i = 0; i < all.variables.size(); ++i) {
            const auto& own = all.variables[i];
            if (out.has(own.name)) {
                continue;
            }
            out.variables.push_back(own);
            if (!model::withFormulas(out, {})) { // it counts from what is not there
                out.variables.back().formula = model::calcText({counted->variables[i], 0.0, false});
            }
        }
    }
    if (const auto counted = model::withFormulas(out, {})) {
        simplify(out, counted->variables);
    }
    return out;
}

class DimensionWriter {
public:
    DimensionWriter(const model::BlockDefinition& block, const model::BlockParameter& parameter, const geo::Vec2& middle)
        : block_{block}, p_{parameter}, middle_{middle} {}

    [[nodiscard]] std::string head(std::string_view text, std::string_view style) const {
        const auto shape = this->shape();
        auto out = group(100, "AcDbDimension") + point(10, shape.at) + point(11, shape.text) + group(70, std::to_string(shape.type)) + group(1, text)
            + group(71, "5") + group(42, p_.drawnValue().x) + group(3, style);
        return out + shape.rest;
    }

private:
    struct Shape {
        int type;
        geo::Vec2 at;
        geo::Vec2 text;
        std::string rest;
    };
    const model::BlockDefinition& block_;
    const model::BlockParameter& p_;
    geo::Vec2 middle_; ///< of all that is tied: dimensions go away from it

    [[nodiscard]] const model::Entity& entity(std::size_t place) const { return block_.entities[p_.measure->places[place].object.value - 1]; }
    [[nodiscard]] std::pair<geo::Vec2, geo::Vec2> line(std::size_t place) const {
        auto at = p_.measure->places[place];
        const auto end = [&](model::ConstraintSpot spot) {
            at.spot = spot;
            return *model::pointAt(entity(place), at);
        };
        return {end(model::ConstraintSpot::Start), end(model::ConstraintSpot::End)};
    }

    [[nodiscard]] Shape shape() const {
        constexpr double kAway = 0.15; // of its length
        switch (p_.measure->kind) {
            case Measure::Radius:
            case Measure::Diameter: {
                const bool whole = p_.measure->kind == Measure::Diameter;
                return {whole ? 163 : 164, p_.start, p_.end + (p_.end - p_.start) * (2.0 * kAway),
                        group(100, whole ? "AcDbDiametricDimension" : "AcDbRadialDimension") + point(15, p_.end) + group(40, 0.0)};
            }
            case Measure::Angle: {
                const auto a = line(0);
                const auto b = line(1);
                const auto arm = (p_.end - p_.start) * 0.5;
                const auto on = p_.start + arm.rotated(geo::Angle::fromRadians(-p_.measure->angle / 2.0));
                return {34, a.second, on,
                        group(100, "AcDb2LineAngularDimension") + point(13, b.first) + point(14, b.second) + point(15, a.first) + point(16, on)};
            }
            case Measure::Distance:
            case Measure::Horizontal:
            case Measure::Vertical: break;
        }
        const bool aligned = p_.measure->kind == Measure::Distance;
        const auto last = aligned ? std::nullopt : model::pointAt(entity(1), p_.measure->places[1]);
        const auto to = last.value_or(p_.end);
        const auto way = p_.end - p_.start;
        auto across = geo::Vec2{-way.y, way.x} * kAway;
        if (across.dot(geo::midpoint(p_.start, p_.end) - middle_) < 0.0) {
            across = across * -1.0;
        }
        const auto end = p_.end + across;
        return {aligned ? 33 : 32, end, geo::midpoint(p_.start + across, end),
                group(100, "AcDbAlignedDimension") + point(13, p_.start) + point(14, to)
                    + (p_.measure->kind == Measure::Vertical ? group(50, 90.0) : std::string{})
                    + (aligned ? std::string{} : group(100, "AcDbRotatedDimension"))};
    }
};

} // namespace

model::BlockBehavior tiesOf(
    const RawDrawingTies& raw, const model::Document& document, const std::unordered_map<std::uint64_t, model::EntityId>& ids
) {
    const Reader reader{raw, document, ids};
    const auto find = model::lookupIn(document);
    model::BlockBehavior out;
    for (const auto& space : raw.spaces) {
        auto its = reader.read(space);
        if (out.parameters.empty() && out.constraints.empty() && out.variables.empty()) {
            out = std::move(its);
            continue;
        }
        model::CopyMap same; // names in another space may be the same ones
        const auto see = [&](const std::vector<model::ConstraintPlace>& places) {
            std::ranges::for_each(places, [&](const auto& place) { same.emplace(place.object, place.object); });
        };
        std::ranges::for_each(its.constraints, see, &model::BlockConstraint::places);
        std::ranges::for_each(its.parameters, [&](const auto& p) { see(p.measure->places); });
        model::tieCopies(out, its, find, {&same, 1}, find, false);
    }
    return out;
}

std::vector<TiedSpace> tiedSpaces(const model::Document& document, const std::function<std::string(std::size_t)>& layoutRecord) {
    std::vector<TiedSpace> out;
    const auto add = [&](model::SpaceId space, std::string record) {
        model::BlockTraits traits;
        traits.behavior = writable(document, space);
        const auto& behavior = traits.behavior;
        std::set<model::EntityId> used;
        const auto see = [&](const std::vector<model::ConstraintPlace>& places) {
            std::ranges::for_each(places, [&](const auto& place) { used.insert(place.object); });
        };
        std::ranges::for_each(behavior.constraints, see, &model::BlockConstraint::places);
        std::ranges::for_each(behavior.parameters, [&](const auto& p) { see(p.measure->places); });
        if (used.empty() && behavior.variables.empty()) {
            return;
        }
        std::vector<model::Entity> entities;
        std::ranges::transform(used, std::back_inserter(entities), [&](model::EntityId id) { return *document.findEntity(id); });
        auto contents = model::makeBlock(record, {}, std::move(entities), std::move(traits));
        out.push_back({std::move(record), std::move(contents), {used.begin(), used.end()}});
    };
    if (document.ties().ties() || !document.ties().variables.empty()) {
        add(model::SpaceId::model(), "*Model_Space");
        for (std::size_t i = 0; i < document.layouts().size(); ++i) {
            add(document.layouts()[i].id, layoutRecord(i));
        }
    }
    return out;
}

std::string tieMark(model::EntityId id) {
    return group(999, std::format("{}C{}", kMark, id.value));
}

std::optional<model::EntityId> markedTie(const Group& group) {
    const auto id = group.code == "999" ? markedIndex(group.value, 'C') : std::nullopt;
    return id ? std::optional{model::EntityId{*id}} : std::nullopt;
}

std::string dimensionsOf(
    const TiedSpace& space, const std::vector<std::string>& handles, const std::vector<std::string>& dependencies, std::string_view owner,
    std::string_view style, bool onSheet
) {
    const auto& block = *space.contents;
    const auto& behavior = block.traits.behavior;
    const auto names = networkNames(behavior);
    geo::BoundingBox box;
    for (const auto& entity : block.entities) {
        box.expandToInclude(entity.boundingBox());
    }
    std::string out;
    for (std::size_t i = 0; i < behavior.parameters.size(); ++i) {
        const auto& p = behavior.parameters[i];
        out += group(0, "DIMENSION") + group(5, handles[i]) + group(102, "{ACAD_REACTORS") + group(330, dependencies[i]) + group(102, "}")
            + group(330, owner) + group(100, "AcDbEntity") + (onSheet ? group(67, "1") : std::string{}) + group(8, kConstraintLayer) + group(60, "1")
            + DimensionWriter{block, p, box.center()}.head(shownDimension(*names, behavior, i), style);
    }
    return out;
}

} // namespace pongocad::io::dxf
