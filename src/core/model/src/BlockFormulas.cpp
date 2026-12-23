#include <microcad/core/model/BlockFormulas.hpp>

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Calculator.hpp>
#include <microcad/core/text/Language.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <numbers>
#include <ranges>
#include <utility>

namespace microcad::core::model {

namespace {

constexpr double kDegree = std::numbers::pi / 180.0;

double unitOf(const BlockParameter& p) noexcept {
    return p.kind == BlockParameterKind::Turn ? kDegree : 1.0;
}

bool isNumber(const BlockParameter& p) noexcept {
    return p.kind == BlockParameterKind::Length || p.kind == BlockParameterKind::Turn;
}

/// The parameters by their places, then the variables. What formulas cannot
/// use has no name.
std::vector<CalcName> namesOf(const BlockBehavior& behavior) {
    std::vector<CalcName> out;
    for (const auto& p : behavior.parameters) {
        out.push_back({isNumber(p) ? p.name : std::string{}, p.drawnValue().x / unitOf(p)});
    }
    for (const auto& v : behavior.variables) {
        out.push_back({v.name, 0.0});
    }
    return out;
}

/// `formula` with every use of the name number `which` written as `now`.
std::string replaced(const std::string& formula, const std::vector<CalcName>& names, std::size_t which, std::string_view now) {
    std::string out = formula;
    for (const auto& use : namesUsed(formula, names) | std::views::reverse) {
        if (use.name == which) {
            out.replace(use.at, names[which].name.size(), now);
        }
    }
    return out;
}

/// A formula that needs the value goes on with the number.
void forget(BlockBehavior& behavior, const std::vector<CalcName>& names, std::size_t which, double value) {
    const auto number = std::format("({})", calcText({value, 0.0, false}));
    for (auto& p : behavior.parameters) {
        p.formula = replaced(p.formula, names, which, number);
    }
    for (auto& v : behavior.variables) {
        v.formula = replaced(v.formula, names, which, number);
    }
}

} // namespace

std::expected<FormulaResults, FormulaFailure> withFormulas(const BlockBehavior& behavior, std::vector<BlockValue> values) {
    const auto count = behavior.parameters.size();
    for (std::size_t i = values.size(); i < count; ++i) {
        values.push_back(behavior.parameters[i].drawnValue());
    }
    values.resize(count);
    FormulaResults out{std::move(values), std::vector<double>(behavior.variables.size())};
    if (!behavior.hasFormulas() && behavior.variables.empty()) {
        return out;
    }

    auto names = namesOf(behavior);
    const auto formulaOf = [&](std::size_t i) -> const std::string& {
        return i < count ? behavior.parameters[i].formula : behavior.variables[i - count].formula;
    };
    struct Waiting {
        std::size_t what;
        std::vector<NameUse> needs;
    };
    std::vector<Waiting> waiting;
    std::vector<bool> isKnown(names.size(), true);
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (i < count && behavior.parameters[i].formula.empty()) {
            names[i].value = out.values[i].x / unitOf(behavior.parameters[i]);
        } else {
            waiting.push_back({i, namesUsed(formulaOf(i), names)});
            isKnown[i] = false;
        }
    }
    while (!waiting.empty()) {
        const auto ready = std::ranges::find_if(waiting, [&](const Waiting& w) {
            return std::ranges::all_of(w.needs, [&](const NameUse& use) { return isKnown[use.name]; });
        });
        const auto failed = [&](std::size_t i, std::string message) {
            return std::unexpected{FormulaFailure{i < count ? behavior.parameters[i].name : behavior.variables[i - count].name, std::move(message)}};
        };
        if (ready == waiting.end()) {
            return failed(waiting.front().what, std::string{text::shown("It depends on itself.")});
        }
        const auto i = ready->what;
        const auto value = calculateFormula(formulaOf(i), names);
        if (!value) {
            return failed(i, value.error());
        }
        names[i].value = *value;
        if (i >= count) {
            out.variables[i - count] = *value;
        } else {
            const auto& p = behavior.parameters[i];
            const bool isTurn = p.kind == BlockParameterKind::Turn;
            if (*value * unitOf(p) <= geometry::kDefaultEps || (isTurn && *value >= 180.0)) {
                return failed(i, std::string{isTurn ? text::shown("The angle has to be between 0 and 180 degrees.")
                                                    : text::shown("The value has to be greater than zero.")});
            }
            out.values[i] = {*value * unitOf(p), 0.0};
        }
        isKnown[i] = true;
        waiting.erase(ready);
    }
    return out;
}

std::string failureText(const FormulaFailure& failure) {
    return text::shown("Formula of “%1”:", failure.name) + " " + failure.message;
}

std::string renamedInFormula(const std::string& formula, const BlockBehavior& behavior, std::string_view from, std::string_view to) {
    const auto names = namesOf(behavior);
    const auto it = std::ranges::find(names, from, &CalcName::name);
    return it != names.end() ? replaced(formula, names, static_cast<std::size_t>(it - names.begin()), to) : formula;
}

std::size_t removeParameters(BlockBehavior& behavior, const std::function<bool(const BlockParameter&)>& unwanted) {
    std::size_t count = 0;
    for (std::size_t i = behavior.parameters.size(); i-- > 0;) {
        if (unwanted(behavior.parameters[i])) {
            const auto names = namesOf(behavior);
            forget(behavior, names, i, names[i].value);
            behavior.parameters.erase(behavior.parameters.begin() + static_cast<std::ptrdiff_t>(i));
            ++count;
        }
    }
    if (count > 0) {
        behavior.tidy();
    }
    return count;
}

void removeVariable(BlockBehavior& behavior, std::string_view name) {
    const auto it = std::ranges::find(behavior.variables, name, &BlockVariable::name);
    if (it == behavior.variables.end()) {
        return;
    }
    const auto at = it - behavior.variables.begin();
    const auto known = withFormulas(behavior, {});
    const auto names = namesOf(behavior);
    forget(behavior, names, behavior.parameters.size() + static_cast<std::size_t>(at), known ? known->variables[static_cast<std::size_t>(at)] : 0.0);
    behavior.variables.erase(behavior.variables.begin() + at);
}

} // namespace microcad::core::model
