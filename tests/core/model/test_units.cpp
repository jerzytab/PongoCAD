// UNITS: numbers as AutoCAD 2027 writes them (RTOS and ANGTOS).

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Document.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <initializer_list>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <utility>

using namespace pongocad::core::model;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double kDegree = std::numbers::pi / 180.0;

DrawingUnits lengths(LengthFormat format, int precision) {
    return {.length = format, .lengthPrecision = precision};
}
DrawingUnits angles(AngleFormat format, int precision) {
    return {.angle = format, .anglePrecision = precision};
}
DrawingUnits geodetic() {
    return {.angle = AngleFormat::Grads, .anglePrecision = 2, .clockwise = true, .zeroDirection = 90.0, .insertUnit = 6};
}

} // namespace

TEST_CASE("Lengths in every format", "[model][units]") {
    using enum LengthFormat;
    CHECK(formatLength({}, 15.5) == "15.5000");
    CHECK(formatLength({}, -0.00001) == "0.0000");
    CHECK(formatLength(lengths(Decimal, 0), 15.5) == "16");
    CHECK(formatLength({}, 2.0039, Zeros::Trim) == "2.0039");
    CHECK(formatLength({}, 100.0, Zeros::Trim) == "100");
    CHECK(formatLength(lengths(Scientific, 2), 15.5) == "1.55E+01");
    CHECK(formatLength(lengths(Scientific, 0), 15.5) == "2E+01");

    CHECK(formatLength(lengths(Engineering, 2), 15.5) == "1'-3.50\"");
    CHECK(formatLength(lengths(Engineering, 0), 15.5) == "1'-4\"");
    CHECK(formatLength(lengths(Engineering, 2), 0.0) == "0.00\"");
    CHECK(formatLength(lengths(Engineering, 2), 12.0) == "1'");
    CHECK(formatLength(lengths(Engineering, 2), 11.999) == "1'");
    CHECK(formatLength(lengths(Engineering, 2), -0.75) == "-0.75\"");
    CHECK(formatLength(lengths(Engineering, 4), 1234.56789) == "102'-10.5679\"");

    CHECK(formatLength(lengths(Architectural, 4), 15.5) == "1'-3 1/2\"");
    CHECK(formatLength(lengths(Architectural, 4), -0.75) == "-3/4\"");
    CHECK(formatLength(lengths(Architectural, 4), 12.0) == "1'");
    CHECK(formatLength(lengths(Architectural, 4), 0.0) == "0\"");
    CHECK(formatLength(lengths(Architectural, 4), 12.5) == "1'-0 1/2\"");
    CHECK(formatLength(lengths(Architectural, 4), 1234.56789) == "102'-10 9/16\"");
    CHECK(formatLength(lengths(Fractional, 4), 15.5) == "15 1/2");
    CHECK(formatLength(lengths(Fractional, 0), 15.5) == "16");
    CHECK(formatLength(lengths(Fractional, 4), 1234.56789) == "1234 9/16");
}

TEST_CASE("Angles in every format", "[model][units]") {
    using enum AngleFormat;
    CHECK(formatDirection(angles(DecimalDegrees, 2), 1.0) == "57.30°");
    CHECK(formatDirection(angles(Grads, 2), 1.0) == "63.66g");
    CHECK(formatDirection(angles(Radians, 2), 1.0) == "1.00r");
    const std::pair<int, const char*> sexagesimal[] = {
        {0, "57°"}, {1, "57°18'"}, {2, "57°18'"}, {3, "57°17'45\""}, {4, "57°17'45\""}, {5, "57°17'44.8\""}
    };
    for (const auto& [precision, text] : sexagesimal) {
        CHECK(formatDirection(angles(DegreesMinutesSeconds, precision), 1.0) == text);
    }
    CHECK(formatDirection(angles(Surveyors, 1), 1.0) == "N 32°42' E");
    CHECK(formatDirection(angles(Surveyors, 0), 0.0) == "N 90° E");
    CHECK(formatDirection(angles(Surveyors, 0), 90.0 * kDegree) == "N 0° W");
    CHECK(formatDirection(angles(Surveyors, 0), 180.0 * kDegree) == "S 90° W");
    const std::pair<double, const char*> sides[] = {{0, "E"}, {90, "N"}, {180, "W"}, {270, "S"}};
    for (const auto& [degrees, letter] : sides) {
        CHECK(formatDirection(angles(Surveyors, 1), degrees * kDegree) == letter);
    }
    // A full turn is none; a negative direction goes round.
    CHECK(formatDirection(angles(DecimalDegrees, 2), 359.9999 * kDegree) == "0.00°");
    CHECK(formatDirection(angles(DegreesMinutesSeconds, 0), 359.9 * kDegree) == "0°");
    CHECK(formatDirection(DrawingUnits{}, -45.0 * kDegree) == "315.00°");
    CHECK(formatSpan({}, -45.0 * kDegree) == "-45.00°");
}

TEST_CASE("Clockwise grads from the North", "[model][units]") {
    const auto units = geodetic();
    CHECK(formatDirection(units, 0.0) == "100.00g");
    CHECK(formatDirection(units, 1.0) == "36.34g");
    CHECK(formatDirection(units, 90.0 * kDegree) == "0.00g");
    CHECK(formatTurn(units, -45.0 * kDegree) == "50.00g"); // no zero direction here
    CHECK(formatSpan(units, 45.0 * kDegree) == "50.00g");  // nor a way round
    CHECK_THAT(parseDirection(units, "50").value(), WithinAbs(45.0 * kDegree, 1e-12));
    CHECK_THAT(parseTurn(units, "50").value(), WithinAbs(-45.0 * kDegree, 1e-12));
    CHECK_THAT(parseDirection(units, "45d").value(), WithinAbs(45.0 * kDegree, 1e-12));
    CHECK_THAT(parseDirection(units, "<<30").value(), WithinAbs(30.0 * kDegree, 1e-12));
    CHECK_THAT(parseDirection(units, "<<<50").value(), WithinAbs(45.0 * kDegree, 1e-12));
}

TEST_CASE("What is shown can be typed back", "[model][units]") {
    for (int format = 1; format <= 5; ++format) {
        const auto units = lengths(static_cast<LengthFormat>(format), 8);
        for (const double value : {0.0, 15.5, -0.75, 12.0, 12.5, 102.25, -1234.5}) {
            INFO(formatLength(units, value));
            CHECK_THAT(parseLength(units, formatLength(units, value)).value(), WithinAbs(value, 1e-6));
        }
    }
    for (int format = 0; format <= 4; ++format) {
        for (const bool clockwise : {false, true}) {
            for (const double zero : {0.0, 90.0, 33.0}) {
                const DrawingUnits units{
                    .angle = static_cast<AngleFormat>(format), .anglePrecision = 8, .clockwise = clockwise,
                    .zeroDirection = zero
                };
                for (int degrees = 0; degrees < 360; degrees += 15) {
                    const double angle = degrees * kDegree;
                    INFO(formatDirection(units, angle) << " for " << degrees);
                    const auto off = [&](std::optional<double> read) {
                        return std::remainder(read.value() - angle, 2.0 * std::numbers::pi);
                    };
                    CHECK_THAT(off(parseDirection(units, formatDirection(units, angle))), WithinAbs(0.0, 1e-7));
                    CHECK_THAT(off(parseTurn(units, formatTurn(units, angle))), WithinAbs(0.0, 1e-7));
                }
            }
        }
    }
}

TEST_CASE("Typed lengths and angles", "[model][units]") {
    const DrawingUnits plain;
    const auto feet = lengths(LengthFormat::Architectural, 4);
    CHECK(parseLength(plain, "1/2") == 0.5);
    CHECK(parseLength(plain, "-1-1/2") == -1.5);
    CHECK(parseLength(plain, "1e3") == 1000.0);
    CHECK(parseLength(plain, "+.5") == 0.5);
    CHECK(parseLength(feet, "1'6\"") == 18.0);
    CHECK(parseLength(feet, "1'-6 1/2\"") == 18.5);
    CHECK(parseLength(feet, "6\"") == 6.0);
    CHECK(parseLength(feet, "2'") == 24.0);
    for (const char* wrong : {"", "-", "abc", "1/0", "1/", "/2", "--1", "1'", "6\"", "1,2", "nan", "inf", "1x"}) {
        INFO(wrong);
        CHECK_FALSE(parseLength(plain, wrong).has_value());
    }
    const std::pair<const char*, double> degrees[] = {
        {"45", 45.0}, {"50g", 45.0}, {"45d30'", 45.5}, {"45°30'36\"", 45.51}, {"-90", -90.0},
        {"N10d30'W", 100.5}, {"s45e", 315.0}, {"N 45 E", 45.0}
    };
    for (const auto& [text, value] : degrees) {
        INFO(text);
        CHECK_THAT(parseDirection(plain, text).value(), WithinAbs(value * kDegree, 1e-12));
    }
    CHECK_THAT(parseDirection(plain, "1r").value(), WithinAbs(1.0, 1e-15));
    CHECK_FALSE(parseDirection(plain, "N").has_value()); // may be an option of the command
    CHECK_THAT(parseDirection(angles(AngleFormat::Surveyors, 0), "N").value(), WithinAbs(90.0 * kDegree, 1e-12));
    for (const char* wrong : {"", "g", "45x", "45d70'", "N100E", "NE", "45d30'10\"5", "-"}) {
        INFO(wrong);
        CHECK_FALSE(parseDirection(plain, wrong).has_value());
    }
}

TEST_CASE("Units of a drawing change with undo", "[model][units]") {
    Document doc;
    pongocad::core::commands::UndoStack undo;
    const auto revision = doc.revision();
    undo.executeAndPush(std::make_unique<pongocad::core::commands::SetUnitsCommand>(geodetic()), doc);
    CHECK(doc.units() == geodetic());
    CHECK(doc.revision() != revision);
    undo.undo(doc);
    CHECK(doc.units() == DrawingUnits{});
    auto wrong = geodetic();
    wrong.insertUnit = 99;
    doc.setUnits(wrong);
    CHECK(doc.units() == DrawingUnits{});

    CHECK(insertScale(geodetic(), {}) == 1000.0);
    CHECK(insertScale({.insertUnit = 0}, geodetic()) == 1.0);
}
