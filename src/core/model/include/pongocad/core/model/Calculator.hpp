#pragma once

// The calculations of QUICKCALC. Angles are in degrees, as in AutoCAD.

#include <cstddef>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::core::model {

/// A number, or a point "[x, y]" that can be added, subtracted and scaled.
struct CalcValue {
    double x{0.0}; ///< the number itself
    double y{0.0};
    bool isPoint{false};

    [[nodiscard]] bool operator==(const CalcValue&) const noexcept = default;
};

/// What may be used by name.
struct CalcMemory {
    CalcValue last{};   ///< "ans"
    CalcValue stored{}; ///< "mem"
};

/// + - * / ^, brackets (those at the end may be left out), pi, ans, mem and the
/// functions of calcFunctions(). The decimal sign is a point or a comma;
/// arguments are separated by ";" or by a comma that is not a decimal one, and
/// in "[x, y]" every comma separates. The error is a text for the user.
[[nodiscard]] std::expected<CalcValue, std::string> calculate(std::string_view expression, const CalcMemory& memory = {});

/// A value that a formula may use by its name.
struct CalcName {
    std::string name; ///< see canBeInFormula()
    double value{0.0};
};
/// A number counted from others, as "Width / 10" or "2W + 5"; without "ans"
/// and "mem". Names may have spaces; case matters.
[[nodiscard]] std::expected<double, std::string> calculateFormula(std::string_view formula, std::span<const CalcName> names);

/// Where a formula uses a name.
struct NameUse {
    std::size_t at{0}; ///< in the text of the formula
    std::size_t name{0}; ///< which of the names
};
[[nodiscard]] std::vector<NameUse> namesUsed(std::string_view formula, std::span<const CalcName> names);
/// Whether formulas can find it: it starts with a letter and is no function or constant.
[[nodiscard]] bool canBeInFormula(std::string_view name) noexcept;

/// With a decimal point and as many digits as are exact; a point as "[1,2]".
[[nodiscard]] std::string calcText(const CalcValue& value);

/// sin, sqrt, dist...
[[nodiscard]] std::span<const std::string_view> calcFunctions() noexcept;

struct ConversionUnit {
    std::string_view name;
    double size; ///< in the first unit of its kind
};
enum class ConversionKind { Length, Area, Volume, Angle };
[[nodiscard]] std::span<const ConversionUnit> conversionUnits(ConversionKind kind);

} // namespace pongocad::core::model
