#pragma once

// How a drawing shows and reads numbers (UNITS), after AutoCAD. The numbers
// themselves never change: objects keep plain units and angles in radians,
// counterclockwise from the X axis.

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace pongocad::core::model {

/// Values as in $LUNITS.
enum class LengthFormat { Scientific = 1, Decimal, Engineering, Architectural, Fractional };
/// Values as in $AUNITS.
enum class AngleFormat { DecimalDegrees, DegreesMinutesSeconds, Grads, Radians, Surveyors };

struct DrawingUnits {
    static constexpr int kMostPrecision = 8;

    LengthFormat length{LengthFormat::Decimal};
    int lengthPrecision{4}; ///< decimals, or halvings of an inch
    AngleFormat angle{AngleFormat::DecimalDegrees};
    int anglePrecision{2};
    bool clockwise{false};
    double zeroDirection{0.0}; ///< where angle 0 points; degrees, counterclockwise from the X axis
    int insertUnit{4};         ///< index into insertUnits(), as in $INSUNITS

    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] bool operator==(const DrawingUnits&) const noexcept = default;
};

struct InsertUnit {
    std::string_view name;
    double millimetres; ///< 0: no unit
};
[[nodiscard]] std::span<const InsertUnit> insertUnits() noexcept;
/// By what to multiply objects of one drawing to put them into another; 1
/// when either has no unit.
[[nodiscard]] double insertScale(const DrawingUnits& from, const DrawingUnits& to) noexcept;

enum class Zeros { Keep, Trim };

[[nodiscard]] std::string formatLength(const DrawingUnits& units, double value, Zeros zeros = Zeros::Keep);
/// In the square of the units; feet and inches as "144.0000 sq. in (1.0000 sq. ft)".
[[nodiscard]] std::string formatArea(const DrawingUnits& units, double value);
/// Where something points: counted from the zero direction, the chosen way round.
[[nodiscard]] std::string formatDirection(const DrawingUnits& units, double radians, Zeros zeros = Zeros::Keep);
/// By how much something is turned, 0 to a full turn: only the way round matters.
[[nodiscard]] std::string formatTurn(const DrawingUnits& units, double radians, Zeros zeros = Zeros::Keep);
/// A plain angle, such as between two lines; keeps its sign.
[[nodiscard]] std::string formatSpan(const DrawingUnits& units, double radians, Zeros zeros = Zeros::Keep);
/// -1 when positive angles go clockwise.
[[nodiscard]] double turnSign(const DrawingUnits& units) noexcept;

/// "12.5", "1/2", "1-1/2", and "1'-6 1/2\"" in feet and inches.
[[nodiscard]] std::optional<double> parseLength(const DrawingUnits& units, std::string_view text);
/// The opposites of the three formats, in radians. A unit written with the
/// number ("50g", "45d30'", "1r", "N45dE") comes before that of the drawing.
/// "<<45" gives a direction in degrees and "<<<50" in the unit of the drawing,
/// both counterclockwise from the X axis.
[[nodiscard]] std::optional<double> parseDirection(const DrawingUnits& units, std::string_view text);
[[nodiscard]] std::optional<double> parseTurn(const DrawingUnits& units, std::string_view text);
[[nodiscard]] std::optional<double> parseSpan(const DrawingUnits& units, std::string_view text);

} // namespace pongocad::core::model
