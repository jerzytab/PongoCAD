#pragma once

// The calculations of QUICKCALC. Angles are in degrees, as in AutoCAD.

#include <expected>
#include <span>
#include <string>
#include <string_view>

namespace microcad::core::model {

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

} // namespace microcad::core::model
