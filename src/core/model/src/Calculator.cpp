#include <pongocad/core/model/Calculator.hpp>

#include <pongocad/core/model/Units.hpp>
#include <pongocad/core/text/Language.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <format>
#include <numbers>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

namespace pongocad::core::model {

namespace {

using text::shown;

constexpr double kDegree = std::numbers::pi / 180.0;

bool isDigit(char c) noexcept { return c >= '0' && c <= '9'; }
bool isLetter(char c) noexcept { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

/// Letters of all languages; no other sign outside ASCII is of use in a formula.
bool startsWord(char c) noexcept { return isLetter(c) || c == '_' || static_cast<unsigned char>(c) >= 0x80U; }
bool isInWord(char c) noexcept { return startsWord(c) || isDigit(c); }

CalcValue number(double value) { return {value, 0.0, false}; }

/// So that sin(180) is 0 and sin(30) is 0.5.
double withoutNoise(double value) {
    constexpr double kDigits = 1e14;
    return std::abs(value) < 1.0 / kDigits ? 0.0 : std::abs(value) < 10.0 ? std::round(value * kDigits) / kDigits : value;
}

enum class Function {
    Sin, Cos, Tan, Asin, Acos, Atan, Sqrt, Sqr, Abs, Round, Trunc, Ln, Log, Exp, Exp10, D2r, R2d,
    Min, Max, Sum, Dist, Ang, Mid, Xof, Yof,
};

/// In the order of the enumeration.
constexpr std::array<std::string_view, 25> kFunctions{
    "sin", "cos", "tan", "asin", "acos", "atan", "sqrt", "sqr", "abs", "round", "trunc", "ln", "log", "exp", "exp10", "d2r", "r2d",
    "min", "max", "sum", "dist", "ang", "mid", "xof", "yof",
};

std::string lower(std::string_view text) {
    std::string out{text};
    std::ranges::transform(out, out.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return out;
}

/// The longest name written there.
std::optional<std::size_t> nameAt(std::string_view text, std::size_t at, std::span<const CalcName> names) noexcept {
    std::optional<std::size_t> best;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const std::string_view name = names[i].name;
        const auto end = at + name.size();
        if (canBeInFormula(name) && text.substr(at).starts_with(name) && (end == text.size() || !isInWord(text[end]) || !isInWord(name.back()))
            && (!best || name.size() > names[*best].name.size())) {
            best = i;
        }
    }
    return best;
}

/// Thrown and caught in this file: a parser this deep reads best without a check after every step.
struct Failure {
    std::string message;
};
[[noreturn]] void fail(std::string message) { throw Failure{std::move(message)}; }

class Parser {
public:
    /// `names`: null for a calculation, which has the memory instead.
    Parser(std::string_view text, const CalcMemory& memory, const std::span<const CalcName>* names = nullptr)
        : text_{text}, memory_{memory}, names_{names} {}

    CalcValue whole() {
        if (peek() == '\0') {
            fail(std::string{shown("Type an expression.")});
        }
        const auto value = sum();
        if (peek() != '\0') {
            fail(shown("Unexpected “%1”", rest()));
        }
        return checked(value);
    }

private:
    static CalcValue checked(CalcValue value) {
        if (!std::isfinite(value.x) || !std::isfinite(value.y)) {
            fail(std::string{shown("The result is too large or does not exist.")});
        }
        return value;
    }
    static void needNumbers(const CalcValue& a, const CalcValue& b) {
        if (a.isPoint || b.isPoint) {
            fail(std::string{shown("This cannot be done with points.")});
        }
    }

    [[nodiscard]] bool isWord(char c) const noexcept { return names_ != nullptr ? startsWord(c) : isLetter(c); }

    char peek() {
        while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\t')) {
            ++at_;
        }
        return at_ < text_.size() ? text_[at_] : '\0';
    }
    bool take(char c) {
        if (peek() != c) {
            return false;
        }
        ++at_;
        return true;
    }
    /// The next sign, whole even when it is not ASCII.
    std::string& rest() {
        std::size_t end = at_ + 1;
        while (end < text_.size() && (static_cast<unsigned char>(text_[end]) & 0xC0U) == 0x80U) {
            ++end;
        }
        return shown_ = std::string{text_.substr(at_, end - at_)};
    }
    void close(char bracket) {
        if (!take(bracket) && peek() != '\0') {
            fail(shown("Unexpected “%1”", rest()));
        }
    }

    CalcValue sum() {
        auto value = product();
        while (peek() == '+' || peek() == '-') {
            const double sign = text_[at_++] == '+' ? 1.0 : -1.0;
            const auto by = product();
            if (value.isPoint != by.isPoint) {
                fail(std::string{shown("A point and a number cannot be added.")});
            }
            value = {value.x + sign * by.x, value.y + sign * by.y, value.isPoint};
        }
        return value;
    }

    CalcValue product() {
        auto value = signedPower();
        while (true) {
            const char c = peek();
            if (c == '/') {
                ++at_;
                const auto by = signedPower();
                if (by.isPoint) {
                    needNumbers(by, by);
                }
                if (by.x == 0.0) {
                    fail(std::string{shown("Division by zero")});
                }
                value = {value.x / by.x, value.y / by.x, value.isPoint};
            } else if (c == '*' || c == '(' || c == '[' || isWord(c)) { // 2(3+4), 2pi
                if (c == '*') {
                    ++at_;
                }
                const auto by = signedPower();
                if (value.isPoint && by.isPoint) {
                    needNumbers(value, by);
                }
                const auto& point = value.isPoint ? value : by;
                const double scale = value.isPoint ? by.x : value.x;
                value = {point.x * scale, point.y * scale, point.isPoint};
            } else {
                return value;
            }
        }
    }

    CalcValue signedPower() {
        constexpr int kDeepest = 100; // the stack must not run out
        if (++depth_ > kDeepest) {
            fail(std::string{shown("Too many brackets")});
        }
        CalcValue value;
        if (take('-')) {
            const auto of = signedPower();
            value = {-of.x, -of.y, of.isPoint};
        } else if (take('+')) {
            value = signedPower();
        } else {
            value = operand();
            if (take('^')) {
                const auto by = signedPower();
                needNumbers(value, by);
                value = checked(number(std::pow(value.x, by.x)));
            }
        }
        --depth_;
        return value;
    }

    CalcValue operand() {
        const char c = peek();
        if (take('(')) {
            const auto value = sum();
            close(')');
            return value;
        }
        if (take('[')) {
            const bool before = std::exchange(inPoint_, true);
            const auto x = sum();
            if (!take(',') && !take(';')) {
                fail(std::string{shown("A point has two coordinates: [x, y]")});
            }
            const auto y = sum();
            needNumbers(x, y);
            close(']');
            inPoint_ = before;
            return {x.x, y.x, true};
        }
        if (isDigit(c) || c == '.') {
            return literal();
        }
        if (isWord(c)) {
            return word();
        }
        if (c == '\0') {
            fail(std::string{shown("The expression is not finished.")});
        }
        fail(shown("Unexpected “%1”", rest()));
    }

    CalcValue literal() {
        std::string digits;
        const auto takeDigits = [&] {
            while (at_ < text_.size() && isDigit(text_[at_])) {
                digits += text_[at_++];
            }
        };
        const auto digitAt = [&](std::size_t i) { return i < text_.size() && isDigit(text_[i]); };
        takeDigits();
        if (at_ < text_.size() && (text_[at_] == '.' || (text_[at_] == ',' && !inPoint_ && digitAt(at_ + 1)))) {
            digits += '.';
            ++at_;
            takeDigits();
        }
        if (at_ < text_.size() && (text_[at_] == 'e' || text_[at_] == 'E')) {
            const std::size_t sign = at_ + 1 < text_.size() && (text_[at_ + 1] == '-' || text_[at_ + 1] == '+') ? 1 : 0;
            if (digitAt(at_ + 1 + sign)) {
                digits += 'e';
                if (sign == 1 && text_[at_ + 1] == '-') {
                    digits += '-';
                }
                at_ += 1 + sign;
                takeDigits();
            }
        }
        double value = 0.0;
        const auto read = std::from_chars(digits.data(), digits.data() + digits.size(), value);
        if (read.ec != std::errc{} || read.ptr != digits.data() + digits.size()) {
            fail(shown("“%1” is not a number", digits));
        }
        return number(value);
    }

    CalcValue word() {
        if (names_ != nullptr) {
            if (const auto known = nameAt(text_, at_, *names_)) {
                at_ += (*names_)[*known].name.size();
                return checked(number((*names_)[*known].value));
            }
        }
        const auto from = at_;
        while (at_ < text_.size() && (isWord(text_[at_]) || (at_ > from && isDigit(text_[at_])))) {
            ++at_;
        }
        const auto written = text_.substr(from, at_ - from);
        const auto name = lower(written);
        if (name == "pi") {
            return number(std::numbers::pi);
        }
        if (name == "ans" && names_ == nullptr) {
            return memory_.last;
        }
        if (name == "mem" && names_ == nullptr) {
            return memory_.stored;
        }
        const auto known = std::ranges::find(kFunctions, name);
        if (known == kFunctions.end()) {
            fail(shown("Unknown name “%1”", names_ != nullptr ? std::string{written} : name));
        }
        if (!take('(')) {
            fail(shown("“%1” needs brackets after it", name));
        }
        const bool before = std::exchange(inPoint_, false);
        std::vector<CalcValue> arguments{sum()};
        while (take(';') || take(',')) {
            arguments.push_back(sum());
        }
        close(')');
        inPoint_ = before;
        return checked(apply(static_cast<Function>(known - kFunctions.begin()), name, arguments));
    }

    static CalcValue apply(Function function, const std::string& name, const std::vector<CalcValue>& arguments) {
        using enum Function;
        const auto wrong = [&] { fail(shown("“%1” cannot be counted from this", name)); };
        const auto count = [&](std::size_t least, std::size_t most) {
            if (arguments.size() < least || arguments.size() > most) {
                wrong();
            }
        };
        const auto all = [&](bool points) {
            if (std::ranges::any_of(arguments, [&](const auto& a) { return a.isPoint != points; })) {
                wrong();
            }
        };
        const auto& a = arguments.front();
        switch (function) {
            case Dist: {
                count(2, 2);
                all(true);
                return number(std::hypot(arguments[1].x - a.x, arguments[1].y - a.y));
            }
            case Ang: { // of a vector, or from one point to the other
                count(1, 2);
                all(true);
                const auto to = arguments.size() == 2 ? CalcValue{arguments[1].x - a.x, arguments[1].y - a.y, true} : a;
                const double degrees = withoutNoise(std::atan2(to.y, to.x)) / kDegree;
                return number(degrees < 0.0 ? degrees + 360.0 : degrees);
            }
            case Mid:
                count(2, 2);
                all(true);
                return {(a.x + arguments[1].x) / 2.0, (a.y + arguments[1].y) / 2.0, true};
            case Xof:
            case Yof:
                count(1, 1);
                all(true);
                return number(function == Xof ? a.x : a.y);
            case Abs:
                count(1, 1);
                return number(a.isPoint ? std::hypot(a.x, a.y) : std::abs(a.x));
            default:
                break;
        }
        all(false);
        if (function == Min || function == Max || function == Sum) {
            double value = a.x;
            for (const auto& other : arguments | std::views::drop(1)) {
                value = function == Min ? std::min(value, other.x) : function == Max ? std::max(value, other.x) : value + other.x;
            }
            return number(value);
        }
        count(1, function == Round ? 2 : 1);
        const double v = a.x;
        const auto inRange = [&](bool usable) {
            if (!usable) {
                wrong();
            }
        };
        switch (function) {
            case Sin: return number(withoutNoise(std::sin(v * kDegree)));
            case Cos: return number(withoutNoise(std::cos(v * kDegree)));
            case Tan:
                inRange(withoutNoise(std::cos(v * kDegree)) != 0.0);
                return number(withoutNoise(std::tan(v * kDegree)));
            case Asin:
            case Acos:
                inRange(std::abs(v) <= 1.0);
                return number((function == Asin ? std::asin(v) : std::acos(v)) / kDegree);
            case Atan: return number(std::atan(v) / kDegree);
            case Sqrt:
                inRange(v >= 0.0);
                return number(std::sqrt(v));
            case Sqr: return number(v * v);
            case Round: {
                constexpr double kMostPlaces = 12.0;
                const double places = arguments.size() == 2 ? arguments[1].x : 0.0;
                inRange(places >= 0.0 && places <= kMostPlaces && places == std::floor(places));
                const double by = std::pow(10.0, places);
                return number(std::round(v * by) / by);
            }
            case Trunc: return number(std::trunc(v));
            case Ln:
            case Log:
                inRange(v > 0.0);
                return number(function == Ln ? std::log(v) : std::log10(v));
            case Exp: return number(std::exp(v));
            case Exp10: return number(std::pow(10.0, v));
            case D2r: return number(v * kDegree);
            case R2d: return number(v / kDegree);
            default: break;
        }
        wrong();
        return {};
    }

    std::string_view text_;
    const CalcMemory& memory_;
    const std::span<const CalcName>* names_;
    std::string shown_{};
    std::size_t at_{0};
    int depth_{0};
    bool inPoint_{false}; ///< there a comma never is a decimal sign
};

std::string numberText(double value) {
    constexpr int kDigits = 14;
    if (value == 0.0) {
        return "0";
    }
    const int whole = static_cast<int>(std::floor(std::log10(std::abs(value)))) + 1;
    constexpr int kLongest = 15;
    if (whole > kLongest || whole < -kDigits / 2) {
        return std::format("{:.{}g}", value, kDigits);
    }
    // Not "1e-05": the command line reads only plain numbers.
    std::string out = std::format("{:.{}f}", value, std::clamp(kDigits - whole, 0, 2 * kDigits));
    if (out.contains('.')) {
        out.erase(out.find_last_not_of('0') + 1);
        if (out.ends_with('.')) {
            out.pop_back();
        }
    }
    return out == "-0" ? "0" : out;
}

} // namespace

std::expected<CalcValue, std::string> calculate(std::string_view expression, const CalcMemory& memory) {
    try {
        return Parser{expression, memory}.whole();
    } catch (Failure& failure) {
        return std::unexpected{std::move(failure.message)};
    }
}

std::expected<double, std::string> calculateFormula(std::string_view formula, std::span<const CalcName> names) {
    try {
        const CalcMemory none;
        const auto value = Parser{formula, none, &names}.whole();
        if (value.isPoint) {
            fail(std::string{shown("This cannot be done with points.")});
        }
        return value.x;
    } catch (Failure& failure) {
        return std::unexpected{std::move(failure.message)};
    }
}

std::vector<NameUse> namesUsed(std::string_view formula, std::span<const CalcName> names) {
    std::vector<NameUse> out;
    for (std::size_t at = 0; at < formula.size();) {
        if (isDigit(formula[at]) || formula[at] == '.') { // the "e" of 2e3 is no name
            while (at < formula.size() && (isDigit(formula[at]) || formula[at] == '.')) {
                ++at;
            }
            const auto sign = at + 1 < formula.size() && (formula[at + 1] == '-' || formula[at + 1] == '+') ? at + 2 : at + 1;
            if (sign < formula.size() && (formula[at] == 'e' || formula[at] == 'E') && isDigit(formula[sign])) {
                at = sign;
                while (at < formula.size() && isDigit(formula[at])) {
                    ++at;
                }
            }
        } else if (!startsWord(formula[at])) {
            ++at;
        } else if (const auto known = nameAt(formula, at, names)) {
            out.push_back({at, *known});
            at += names[*known].name.size();
        } else {
            while (at < formula.size() && isInWord(formula[at])) {
                ++at;
            }
        }
    }
    return out;
}

bool canBeInFormula(std::string_view name) noexcept {
    if (name.empty() || !startsWord(name.front())) {
        return false;
    }
    const auto same = [&](std::string_view word) {
        return std::ranges::equal(name, word, {}, [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    };
    return !same("pi") && std::ranges::none_of(kFunctions, same);
}

std::string calcText(const CalcValue& value) {
    return value.isPoint ? std::format("[{},{}]", numberText(value.x), numberText(value.y)) : numberText(value.x);
}

std::span<const std::string_view> calcFunctions() noexcept {
    return kFunctions;
}

std::span<const ConversionUnit> conversionUnits(ConversionKind kind) {
    constexpr double kInch = 25.4;
    constexpr double kFoot = 12.0 * kInch;
    constexpr double kMetre = 1000.0;
    static constexpr std::array kAreas{
        ConversionUnit{"Square Millimeters", 1.0},
        ConversionUnit{"Square Centimeters", 100.0},
        ConversionUnit{"Square Meters", kMetre * kMetre},
        ConversionUnit{"Ares", 100.0 * kMetre * kMetre},
        ConversionUnit{"Hectares", 10'000.0 * kMetre * kMetre},
        ConversionUnit{"Square Kilometers", 1e6 * kMetre * kMetre},
        ConversionUnit{"Square Inches", kInch * kInch},
        ConversionUnit{"Square Feet", kFoot * kFoot},
        ConversionUnit{"Acres", 43'560.0 * kFoot * kFoot},
    };
    static constexpr std::array kVolumes{
        ConversionUnit{"Cubic Millimeters", 1.0},
        ConversionUnit{"Cubic Centimeters", 1000.0},
        ConversionUnit{"Liters", 1e6},
        ConversionUnit{"Cubic Meters", 1e9},
        ConversionUnit{"Cubic Inches", kInch * kInch * kInch},
        ConversionUnit{"Cubic Feet", kFoot * kFoot * kFoot},
        ConversionUnit{"US Gallons", 231.0 * kInch * kInch * kInch},
    };
    static constexpr std::array kAngles{
        ConversionUnit{"Degrees", 1.0},
        ConversionUnit{"Radians", 180.0 / std::numbers::pi},
        ConversionUnit{"Grads", 0.9},
        ConversionUnit{"Full Turns", 360.0},
    };
    static const auto lengths = [] {
        std::vector<ConversionUnit> out;
        for (const auto& unit : insertUnits()) {
            if (unit.millimetres > 0.0) {
                out.push_back({unit.name, unit.millimetres});
            }
        }
        return out;
    }();
    switch (kind) {
        case ConversionKind::Area: return kAreas;
        case ConversionKind::Volume: return kVolumes;
        case ConversionKind::Angle: return kAngles;
        case ConversionKind::Length: break;
    }
    return lengths;
}

} // namespace pongocad::core::model
