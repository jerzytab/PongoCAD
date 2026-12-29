#pragma once

// Formulas between the dimensions of a block. They see lengths and angles, the
// latter in degrees, and variables.

#include <pongocad/core/model/BlockParameters.hpp>

#include <expected>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::core::model {

struct FormulaResults {
    std::vector<BlockValue> values; ///< of the parameters, by their places
    std::vector<double> variables;  ///< the same of the variables
};
struct FormulaFailure {
    std::string name;    ///< of the parameter or the variable
    std::string message; ///< for the user
};
/// Counts what has a formula from the other `values`; missing ones are as
/// drawn. Fails when one is wrong, depends on itself or gives no usable size.
[[nodiscard]] std::expected<FormulaResults, FormulaFailure> withFormulas(const BlockBehavior& behavior, std::vector<BlockValue> values);

/// The failure in one line: whose formula and what is wrong.
[[nodiscard]] std::string failureText(const FormulaFailure& failure);

/// `formula` after the parameter or the variable `from` of `behavior` has got the name `to`.
[[nodiscard]] std::string renamedInFormula(const std::string& formula, const BlockBehavior& behavior, std::string_view from, std::string_view to);

/// Removes the parameters that `unwanted` says. Formulas keep their last values as numbers.
std::size_t removeParameters(BlockBehavior& behavior, const std::function<bool(const BlockParameter&)>& unwanted);
/// The same with one variable.
void removeVariable(BlockBehavior& behavior, std::string_view name);

} // namespace pongocad::core::model
