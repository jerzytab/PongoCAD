#include <pongocad/core/model/Calculator.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <string>

namespace model = pongocad::core::model;

namespace {

std::string result(std::string_view expression, const model::CalcMemory& memory = {}) {
    const auto value = model::calculate(expression, memory);
    return value ? model::calcText(*value) : "error";
}

} // namespace

TEST_CASE("The calculator counts expressions", "[calculator]") {
    CHECK(result("2+3*4") == "14");
    CHECK(result("(2+3)*4") == "20");
    CHECK(result("10/4-1") == "1.5");
    CHECK(result("2^3^2") == "512");
    CHECK(result("-2^2") == "-4");
    CHECK(result("2^-1") == "0.5");
    CHECK(result("1,5 + .5") == "2");
    CHECK(result("1.5e3") == "1500");
    CHECK(result("0.1+0.2") == "0.3");
    CHECK(result("1/8000000") == "0.000000125");
    CHECK(result("5783412.12+0.003") == "5783412.123");
    CHECK(result("2(3+4)") == "14");
    CHECK(result("2pi") == "6.2831853071796");
    CHECK(result("(2+3") == "5"); // the last bracket may be left out
    CHECK(result("2*ans+mem", {{5.0, 0.0, false}, {1.0, 0.0, false}}) == "11");
}

TEST_CASE("The calculator knows functions, with angles in degrees", "[calculator]") {
    CHECK(result("sin(30)") == "0.5");
    CHECK(result("SIN(180)") == "0");
    CHECK(result("cos(60)*2") == "1");
    CHECK(result("tan(45)") == "1");
    CHECK(result("atan(1)") == "45");
    CHECK(result("sqrt(2)^2") == "2");
    CHECK(result("round(2.345; 2)") == "2.35");
    CHECK(result("round(2.5)") == "3");
    CHECK(result("max(1;7;3)-min(4, 2)") == "5");
    CHECK(result("log(1000)+ln(exp(2))") == "5");
    CHECK(result("exp10(2)") == "100");
    CHECK(result("r2d(pi)") == "180");
    for (const auto name : model::calcFunctions()) {
        const auto missing = model::calculate(name); // is known, though it lacks its brackets
        REQUIRE_FALSE(missing.has_value());
        CHECK(missing.error().contains(name));
        CHECK_FALSE(missing.error().contains("Nieznana"));
    }
}

TEST_CASE("The calculator counts with points", "[calculator]") {
    CHECK(result("[1,5]") == "[1,5]"); // never one and a half
    CHECK(result("[1.5,2]+[1;1]*2") == "[3.5,4]");
    CHECK(result("([0,0]+[10,20])/2") == "[5,10]");
    CHECK(result("mid([0,0],[10,20])") == "[5,10]");
    CHECK(result("dist([1,1],[4,5])") == "5");
    CHECK(result("abs([3,4])") == "5");
    CHECK(result("ang([0,0],[0,-2])") == "270");
    CHECK(result("ang([1,1])") == "45");
    CHECK(result("xof([7,8])*yof([7,8])") == "56");
    CHECK(result("[max(1,5;2),3]") == "[2,3]");
    CHECK(result("[1,2]+3") == "error");
    CHECK(result("[1,2]*[3,4]") == "error");
    CHECK(result("[1,2]^2") == "error");
    CHECK(result("sin([1,2])") == "error");
}

TEST_CASE("The calculator says what is wrong", "[calculator]") {
    for (const auto* wrong : {"", "2+", "2+*3", "2)", "(2]", "1/0", "sqrt(-1)", "ln(0)", "asin(2)", "tan(90)", "foo(1)", "1 2", "1,234.5",
                              "9^9^9", "sin(1;2)", "[1]", "ż"}) {
        CAPTURE(wrong);
        const auto value = model::calculate(wrong);
        REQUIRE_FALSE(value.has_value());
        CHECK_FALSE(value.error().empty());
    }
    CHECK_FALSE(model::calculate(std::string(100'000, '(')).has_value());
    CHECK(model::calculate("2+ż").error().contains("„ż”"));
}

TEST_CASE("The calculator converts units", "[calculator][units]") {
    const auto size = [](model::ConversionKind kind, std::string_view name) {
        for (const auto& unit : model::conversionUnits(kind)) {
            if (unit.name == name) {
                return unit.size;
            }
        }
        return 0.0;
    };
    using enum model::ConversionKind;
    using Catch::Matchers::WithinRel;
    CHECK_THAT(size(Length, "Inches") / size(Length, "Millimeters"), WithinRel(25.4));
    CHECK_THAT(size(Area, "Hectares") / size(Area, "Square Meters"), WithinRel(10'000.0));
    CHECK_THAT(size(Area, "Acres") / size(Area, "Square Meters"), WithinRel(4046.8564224));
    CHECK_THAT(size(Volume, "US Gallons") / size(Volume, "Liters"), WithinRel(3.785411784));
    CHECK_THAT(size(Angle, "Full Turns") / size(Angle, "Grads"), WithinRel(400.0));
}
