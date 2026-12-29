#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace pongocad::core::geometry {

struct CellRef {
    std::size_t row{0};
    std::size_t column{0};
};

/// What a formula finds in a cell.
struct CellValue {
    enum class Kind { Blank, Text, Number, Error };
    Kind kind{Kind::Blank};
    double number{0.0};
};

/// "A", "B"... "Z", "AA"...
[[nodiscard]] std::string columnName(std::size_t column);

/// Texts beginning with "=" are formulas.
[[nodiscard]] bool isFormula(std::string_view text) noexcept;

/// A whole text that is a number, with a decimal point or comma.
[[nodiscard]] std::optional<double> numberIn(std::string_view text) noexcept;

/// The value of "=...": + - * / ^, brackets, cells (B3), and SUMA, ŚREDNIA,
/// LICZBA, MIN, MAX (or SUM, AVERAGE, COUNT) of cells and ranges (A1:B5).
/// Arguments are separated by ";" or by a comma that is not a decimal one.
[[nodiscard]] std::optional<double> evaluateFormula(
    std::string_view formula, const std::function<CellValue(CellRef)>& cell
);

/// The formula after a row (or column) was put in at `at`, or taken out.
/// References to one that is gone turn into "#ADR!", which has no value.
[[nodiscard]] std::string withMovedReferences(std::string_view formula, bool rows, std::size_t at, bool inserted);

} // namespace pongocad::core::geometry
