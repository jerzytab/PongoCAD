#include <pongocad/core/model/BlockTies.hpp>

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/BlockFormulas.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

namespace pongocad::core::model {

namespace {

using Spot = ConstraintSpot;

constexpr double kClose = 1e-7;

bool isNear(double a, double b) noexcept {
    return std::abs(a - b) <= kClose * std::max({1.0, std::abs(a), std::abs(b)});
}

bool areAllCopied(const std::vector<ConstraintPlace>& places, const CopyMap& copyOf) {
    return std::ranges::all_of(places, [&](const auto& place) { return copyOf.contains(place.object); });
}

/// Mirroring an arc makes its start of its end.
std::vector<ConstraintPlace> withArcsTurned(std::vector<ConstraintPlace> places, const EntityLookup& find) {
    for (auto& place : places) {
        const auto* entity = find(place.object);
        if (entity != nullptr && std::holds_alternative<geometry::Arc>(entity->geometry) && (place.spot == Spot::Start || place.spot == Spot::End)) {
            place.spot = place.spot == Spot::Start ? Spot::End : Spot::Start;
        }
    }
    return places;
}

BlockParameter measured(BlockParameter parameter, const EntityLookup& find) {
    BlockBehavior alone;
    alone.parameters.push_back(std::move(parameter));
    measureAll(alone, find);
    return std::move(alone.parameters.front());
}

/// How much longer the way between the two points has become; 0: cannot be told.
double growth(const std::vector<ConstraintPlace>& was, const EntityLookup& source, const std::vector<ConstraintPlace>& now, const EntityLookup& find) {
    const auto length = [](const std::vector<ConstraintPlace>& places, const EntityLookup& where) {
        const auto a = places.empty() ? std::nullopt : pointAt(*where(places.front().object), places.front());
        const auto b = places.empty() ? std::nullopt : pointAt(*where(places.back().object), places.back());
        return a && b ? a->distanceTo(*b) : 0.0;
    };
    const double before = length(was, source);
    return before > geometry::kDefaultEps ? length(now, find) / before : 0.0;
}

class Copier {
public:
    Copier(BlockBehavior& to, const BlockBehavior& from, const EntityLookup& source, const EntityLookup& find, bool sameDrawing)
        : to_{to}, from_{from}, source_{source}, find_{find}, sameDrawing_{sameDrawing}, firstNew_{to.parameters.size()} {}

    void copy(const CopyMap& copyOf) {
        for (const auto& constraint : from_.constraints) {
            if (areAllCopied(constraint.places, copyOf)) {
                copyConstraint(constraint, copyOf);
            }
        }
        copyMeasures(copyOf);
    }

    /// A formula that does not give what the copy measures, e.g. one of a
    /// copy made larger, becomes a number.
    void settleFormulas() {
        const auto counted = withFormulas(to_, {});
        for (std::size_t i = firstNew_; i < to_.parameters.size(); ++i) {
            auto& p = to_.parameters[i];
            if (!counted || !isNear(counted->values[i].x, p.drawnValue().x)) {
                p.formula.clear();
            }
        }
    }

private:
    [[nodiscard]] static std::vector<ConstraintPlace> renamed(std::vector<ConstraintPlace> places, const CopyMap& copyOf) {
        for (auto& place : places) {
            place.object = copyOf.at(place.object);
        }
        return places;
    }

    void copyConstraint(BlockConstraint constraint, const CopyMap& copyOf) {
        const auto same = renamed(constraint.places, copyOf);
        for (auto& places : {same, withArcsTurned(same, find_)}) {
            constraint.places = places;
            BlockBehavior alone;
            alone.constraints = {constraint};
            measureAll(alone, find_); // a fixed point is where the copy is
            if (holds(alone.constraints.front(), find_)) {
                to_.constraints.push_back(alone.constraints.front());
                return;
            }
        }
    }

    [[nodiscard]] std::optional<BlockParameter> copied(const BlockParameter& own, const CopyMap& copyOf) const {
        auto copy = own;
        copy.actions.clear();
        copy.joined = false;
        const auto same = renamed(own.measure->places, copyOf);
        const bool isLevel = own.measure->kind == MeasureKind::Horizontal || own.measure->kind == MeasureKind::Vertical;
        std::optional<BlockParameter> other; // of a copy in another size
        for (auto& places : {same, withArcsTurned(same, find_)}) {
            copy.measure->places = places;
            if (!canMeasure(*copy.measure, find_)) {
                continue;
            }
            auto now = measured(copy, find_);
            const double value = now.drawnValue().x;
            if (isNear(value, own.drawnValue().x)) {
                return now;
            }
            // The copy of a level dimension that has been turned measures something else.
            const bool suits = !isLevel || isNear(value, own.drawnValue().x * growth(own.measure->places, source_, places, find_));
            if (!other && suits && value > geometry::kDefaultEps && own.kind != BlockParameterKind::Turn) {
                other = std::move(now);
            }
        }
        return other;
    }

    void copyMeasures(const CopyMap& copyOf) {
        std::map<std::string, BlockParameter> copies; // by the names of the originals
        for (const auto& p : from_.parameters) {
            if (p.measure && areAllCopied(p.measure->places, copyOf)) {
                if (auto copy = copied(p, copyOf)) {
                    copies.emplace(p.name, std::move(*copy));
                }
            }
        }
        if (copies.empty()) {
            return;
        }
        const auto isWanted = [&](const BlockParameter& p) { return copies.contains(p.name); };
        auto named = from_;
        if (!sameDrawing_) { // what stays behind cannot be counted from
            removeParameters(named, [&](const auto& p) { return !isWanted(p); });
        }
        std::vector<std::string> names; // of the originals, by their places
        for (const auto& p : named.parameters) {
            names.push_back(isWanted(p) ? p.name : std::string{});
        }
        for (const auto& name : names) {
            if (!name.empty()) {
                rename(named, name);
            }
        }
        if (!sameDrawing_) {
            bringVariables(named);
        }
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (!names[i].empty()) {
                auto& copy = to_.parameters.emplace_back(std::move(copies.at(names[i])));
                copy.name = named.parameters[i].name;
                copy.formula = named.parameters[i].formula;
            }
        }
    }

    /// Gives what is called `name` one that is free where it goes.
    void rename(BlockBehavior& named, const std::string& name) {
        const auto isTaken = [&](const std::string& wanted) { return to_.has(wanted) || (wanted != name && named.has(wanted)); };
        if (!isTaken(name)) {
            return;
        }
        auto base = name;
        if (const auto line = name.find_last_of('_');
            line != std::string::npos && line > 0 && line + 1 < name.size() && name.find_first_not_of("0123456789", line + 1) == std::string::npos) {
            base = name.substr(0, line);
        }
        auto& number = numbers_.try_emplace(base, 2).first->second;
        std::string free;
        do {
            free = base + "_" + std::to_string(number++);
        } while (isTaken(free));
        const auto follow = [&](std::string& formula) {
            if (!formula.empty()) {
                formula = renamedInFormula(formula, named, name, free);
            }
        };
        std::ranges::for_each(named.parameters, follow, &BlockParameter::formula);
        std::ranges::for_each(named.variables, follow, &BlockVariable::formula);
        for (auto& p : named.parameters) {
            if (p.name == name) {
                p.name = free;
            }
        }
        for (auto& v : named.variables) {
            if (v.name == name) {
                v.name = free;
            }
        }
    }

    /// The variables that the formulas use, unless the same ones are there.
    void bringVariables(BlockBehavior& named) {
        const auto uses = [&](const std::string& formula, const std::string& name) {
            return !formula.empty() && renamedInFormula(formula, named, name, "?") != formula;
        };
        std::vector<std::string> wanted;
        for (const auto& p : named.parameters) {
            for (const auto& v : named.variables) {
                if (uses(p.formula, v.name) && !std::ranges::contains(wanted, v.name)) {
                    wanted.push_back(v.name);
                }
            }
        }
        for (std::size_t i = 0; i < wanted.size(); ++i) {
            const auto its = std::ranges::find(named.variables, wanted[i], &BlockVariable::name)->formula;
            for (const auto& v : named.variables) {
                if (uses(its, v.name) && !std::ranges::contains(wanted, v.name)) {
                    wanted.push_back(v.name);
                }
            }
        }
        std::erase_if(named.variables, [&](const auto& v) { return !std::ranges::contains(wanted, v.name); });
        std::erase_if(wanted, [&](const auto& name) { return std::ranges::contains(to_.variables, *std::ranges::find(named.variables, name, &BlockVariable::name)); });
        std::vector<bool> isNew;
        for (const auto& v : named.variables) {
            isNew.push_back(std::ranges::contains(wanted, v.name));
        }
        for (const auto& name : wanted) {
            rename(named, name);
        }
        for (std::size_t i = 0; i < isNew.size(); ++i) {
            if (isNew[i]) {
                to_.variables.push_back(named.variables[i]);
            }
        }
    }

    BlockBehavior& to_;
    const BlockBehavior& from_;
    const EntityLookup& source_;
    const EntityLookup& find_;
    bool sameDrawing_;
    std::size_t firstNew_;
    std::map<std::string, std::size_t> numbers_{};
};

} // namespace

void tieCopies(
    BlockBehavior& to, const BlockBehavior& from, const EntityLookup& source, std::span<const CopyMap> copies, const EntityLookup& find,
    bool sameDrawing
) {
    if (!from.ties()) {
        return;
    }
    const auto its = from; // may be the same thing
    Copier copier{to, its, source, find, sameDrawing};
    for (const auto& copyOf : copies) {
        copier.copy(copyOf);
    }
    copier.settleFormulas();
}

std::size_t keepReshaped(BlockBehavior& behavior, const std::vector<Reshaped>& reshaped, const EntityLookup& find) {
    const auto isTouched = [&](const std::vector<ConstraintPlace>& places) {
        return std::ranges::any_of(places, [&](const auto& place) { return std::ranges::contains(reshaped, place.object, &Reshaped::object); });
    };
    /// The places, or those on pieces cut off, with which `isKept` is met.
    const auto suited = [&](const std::vector<ConstraintPlace>& places, const auto& isKept) {
        std::vector<std::vector<ConstraintPlace>> all{{}};
        for (const auto& place : places) {
            std::vector<ConstraintPlace> choices{place};
            if (const auto it = std::ranges::find(reshaped, place.object, &Reshaped::object); it != reshaped.end()) {
                for (const auto id : it->pieces) {
                    choices.push_back({id, place.part, place.spot});
                }
            }
            std::vector<std::vector<ConstraintPlace>> longer;
            for (const auto& begun : all) {
                for (const auto& choice : choices) {
                    longer.push_back(begun);
                    longer.back().push_back(choice);
                }
            }
            all = std::move(longer);
        }
        const auto it = std::ranges::find_if(all, isKept);
        return it != all.end() ? std::optional{*it} : std::nullopt;
    };

    auto count = std::erase_if(behavior.constraints, [&](BlockConstraint& constraint) {
        if (!isTouched(constraint.places)) {
            return false;
        }
        const auto places = suited(constraint.places, [&](const auto& tried) {
            return holds({constraint.kind, tried, constraint.at}, find);
        });
        constraint.places = places.value_or(constraint.places);
        return !places;
    });
    std::vector<std::string> lost;
    for (auto& p : behavior.parameters) {
        if (!p.measure || !isTouched(p.measure->places)) {
            continue;
        }
        const auto places = suited(p.measure->places, [&](const auto& tried) {
            auto now = p;
            now.measure->places = tried;
            return canMeasure(*now.measure, find) && isNear(measured(now, find).drawnValue().x, p.drawnValue().x);
        });
        if (places) {
            p.measure->places = *places;
        } else {
            lost.push_back(p.name);
        }
    }
    count += removeParameters(behavior, [&](const auto& p) { return std::ranges::contains(lost, p.name); });
    return count;
}

} // namespace pongocad::core::model
