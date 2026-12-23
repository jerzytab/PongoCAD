#include <microcad/core/model/Units.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include <microcad/core/text/Language.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <format>
#include <numbers>

namespace microcad::core::model {

namespace {

constexpr double kDegrees = 180.0 / std::numbers::pi;
constexpr double kGrads = 200.0 / std::numbers::pi;
constexpr double kTurn = 2.0 * std::numbers::pi;
constexpr double kSurveyFoot = 1'200'000.0 / 3937.0;
/// Whole numbers beyond it do not fit where fractions are worked out.
constexpr double kMostExact = 1e15;

constexpr std::array kInsertUnits{
    InsertUnit{"Bez jednostek", 0.0},
    InsertUnit{"Cale", 25.4},
    InsertUnit{"Stopy", 304.8},
    InsertUnit{"Mile", 1'609'344.0},
    InsertUnit{"Milimetry", 1.0},
    InsertUnit{"Centymetry", 10.0},
    InsertUnit{"Metry", 1e3},
    InsertUnit{"Kilometry", 1e6},
    InsertUnit{"Mikrocale", 2.54e-5},
    InsertUnit{"Milsy", 0.0254},
    InsertUnit{"Jardy", 914.4},
    InsertUnit{"Angstremy", 1e-7},
    InsertUnit{"Nanometry", 1e-6},
    InsertUnit{"Mikrony", 1e-3},
    InsertUnit{"Decymetry", 100.0},
    InsertUnit{"Dekametry", 1e4},
    InsertUnit{"Hektometry", 1e5},
    InsertUnit{"Gigametry", 1e12},
    InsertUnit{"Jednostki astronomiczne", 1.495978707e14},
    InsertUnit{"Lata świetlne", 9.4607304725808e18},
    InsertUnit{"Parseki", 3.0856775814913673e19},
    InsertUnit{"Stopy geodezyjne USA", kSurveyFoot},
    InsertUnit{"Cale geodezyjne USA", kSurveyFoot / 12.0},
    InsertUnit{"Jardy geodezyjne USA", kSurveyFoot * 3.0},
    InsertUnit{"Mile geodezyjne USA", kSurveyFoot * 5280.0},
};

double rounded(double value, int decimals) {
    const double scale = std::pow(10.0, decimals);
    const double result = std::abs(value) * scale < kMostExact ? std::round(value * scale) / scale : value;
    return geometry::isZero(result, 1e-12) ? 0.0 : result; // never "-0"
}

std::string decimal(double value, int decimals, Zeros zeros) {
    auto text = std::format("{:.{}f}", rounded(value, decimals), decimals);
    if (zeros == Zeros::Trim && text.contains('.')) {
        text.erase(text.find_last_not_of('0') + 1);
        if (text.ends_with('.')) {
            text.pop_back();
        }
    }
    return text;
}

/// "3 1/2": halvings of one, in the lowest terms.
std::string withFraction(std::int64_t whole, std::int64_t parts, std::int64_t of) {
    if (parts == 0) {
        return std::format("{}", whole);
    }
    while (parts % 2 == 0) {
        parts /= 2;
        of /= 2;
    }
    return whole == 0 ? std::format("{}/{}", parts, of) : std::format("{} {}/{}", whole, parts, of);
}

std::string inFeet(std::int64_t feet, const std::string& inches, bool noInches) {
    if (feet == 0) {
        return inches + '"';
    }
    return noInches ? std::format("{}'", feet) : std::format("{}'-{}\"", feet, inches);
}

/// Whole degrees, minutes, seconds and parts of a second, already rounded.
struct Sexagesimal {
    std::int64_t degrees{};
    std::string text;
    bool exact{}; ///< nothing but degrees
};

Sexagesimal sexagesimal(double degrees, int precision) {
    const int decimals = std::max(0, precision - 4);
    const auto parts = static_cast<std::int64_t>(std::pow(10, decimals));
    const std::int64_t perDegree = precision == 0 ? 1 : precision <= 2 ? 60 : 3600 * parts;
    const auto n = static_cast<std::int64_t>(std::llround(degrees * static_cast<double>(perDegree)));
    Sexagesimal out{n / perDegree, std::format("{}°", n / perDegree), n % perDegree == 0};
    const auto rest = n % perDegree;
    if (precision == 0) {
        return out;
    }
    if (precision <= 2) {
        out.text += std::format("{}'", rest);
        return out;
    }
    const auto seconds = rest % (60 * parts);
    out.text += std::format("{}'{}", rest / (60 * parts), seconds / parts);
    if (decimals > 0) {
        out.text += std::format(".{:0{}}", seconds % parts, decimals);
    }
    out.text += '"';
    return out;
}

/// From North or South towards East or West.
std::string bearing(double degrees, int precision) {
    const bool north = degrees < 180.0 - 1e-9;
    const double fromEastOrWest = north ? degrees : degrees - 180.0;
    const bool first = north ? fromEastOrWest < 90.0 - 1e-9 : fromEastOrWest <= 90.0; // N..E or S..W
    const auto angle = sexagesimal(std::abs(90.0 - fromEastOrWest), precision);
    const char* side = first == north ? "E" : "W";
    if (precision > 0 && angle.exact && angle.degrees == 0) {
        return north ? "N" : "S";
    }
    if (precision > 0 && angle.exact && angle.degrees == 90) {
        return side;
    }
    return std::format("{} {} {}", north ? "N" : "S", angle.text, side);
}

/// `radians` as counted by the user.
std::string formatAngle(const DrawingUnits& units, double radians, bool isDirection, Zeros zeros) {
    const int precision = units.anglePrecision;
    const auto inFull = [&](double perRadian, const char* mark) {
        double value = rounded(radians * perRadian, precision);
        if (isDirection && value >= kTurn * perRadian - 1e-9) {
            value = 0.0;
        }
        return decimal(value, precision, zeros) + mark;
    };
    switch (units.angle) {
        case AngleFormat::DecimalDegrees:
            return inFull(kDegrees, "°");
        case AngleFormat::Grads:
            return inFull(kGrads, "g");
        case AngleFormat::Radians:
            return inFull(1.0, "r");
        case AngleFormat::Surveyors:
            if (isDirection) {
                return bearing(radians * kDegrees, precision);
            }
            break;
        case AngleFormat::DegreesMinutesSeconds:
            break;
    }
    const auto angle = sexagesimal(std::abs(radians) * kDegrees, precision);
    if (isDirection && angle.degrees == 360) {
        return sexagesimal(0.0, precision).text;
    }
    const bool isNegative = radians < 0.0 && !(angle.exact && angle.degrees == 0);
    return (isNegative ? "-" : "") + angle.text;
}

/// Into 0..2π.
double normalized(double radians) {
    const double turned = std::fmod(radians, kTurn);
    const double result = turned < 0.0 ? turned + kTurn : turned;
    return kTurn - result < 1e-12 ? 0.0 : result;
}

std::string_view trimmed(std::string_view text) {
    const auto first = text.find_first_not_of(" \t");
    return first == std::string_view::npos ? std::string_view{}
                                           : text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

/// Without a sign.
std::optional<double> parsePlain(std::string_view text) {
    text = trimmed(text);
    if (text.empty() || !(text.front() == '.' || (text.front() >= '0' && text.front() <= '9'))) {
        return std::nullopt;
    }
    double value = 0.0;
    const auto* end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, value);
    return ec == std::errc{} && ptr == end && std::isfinite(value) ? std::optional{value} : std::nullopt;
}

/// "3", "1/2", "3-1/2", "3 1/2".
std::optional<double> parseMixed(std::string_view text) {
    text = trimmed(text);
    const auto slash = text.find('/');
    if (slash == std::string_view::npos) {
        return parsePlain(text);
    }
    const auto above = trimmed(text.substr(0, slash));
    const auto gap = above.find_last_of("- ");
    const auto whole = gap == std::string_view::npos ? std::optional{0.0} : parsePlain(above.substr(0, gap));
    const auto parts = parsePlain(gap == std::string_view::npos ? above : above.substr(gap + 1));
    const auto of = parsePlain(text.substr(slash + 1));
    if (!whole || !parts || !of || *of <= 0.0) {
        return std::nullopt;
    }
    return *whole + *parts / *of;
}

/// Takes the sign off; -1 or 1.
double takeSign(std::string_view& text) {
    text = trimmed(text);
    const bool negative = text.starts_with('-');
    if (negative || text.starts_with('+')) {
        text.remove_prefix(1);
    }
    return negative ? -1.0 : 1.0;
}

/// "45", "45D30'15\"" in degrees; upper case, no spaces.
std::optional<double> parseDegrees(std::string_view text) {
    const auto mark = text.find('D');
    if (mark == std::string_view::npos) {
        return parsePlain(text);
    }
    auto degrees = parsePlain(text.substr(0, mark));
    text.remove_prefix(mark + 1);
    double size = 60.0;
    for (const char end : {'\'', '"'}) {
        if (text.empty()) {
            break;
        }
        const auto at = std::min(text.find(end), text.size());
        const auto part = parsePlain(text.substr(0, at));
        if (!degrees || !part || *part >= 60.0) {
            return std::nullopt;
        }
        *degrees += *part / size;
        size *= 60.0;
        text.remove_prefix(std::min(at + 1, text.size()));
    }
    return text.empty() ? degrees : std::nullopt;
}

/// "N45DE" as an angle from East.
std::optional<double> parseBearing(std::string_view text, bool loneLetters) {
    if (text.size() == 1 && loneLetters) {
        constexpr std::string_view kSides = "ENWS";
        const auto side = kSides.find(text.front());
        return side == std::string_view::npos ? std::nullopt : std::optional{90.0 * static_cast<double>(side)};
    }
    if (text.size() < 3 || !(text.front() == 'N' || text.front() == 'S') || !(text.back() == 'E' || text.back() == 'W')) {
        return std::nullopt;
    }
    const auto angle = parseDegrees(text.substr(1, text.size() - 2));
    if (!angle || *angle > 90.0) {
        return std::nullopt;
    }
    const bool east = text.back() == 'E';
    return text.front() == 'N' ? 90.0 + (east ? -*angle : *angle) : 270.0 + (east ? *angle : -*angle);
}

} // namespace

bool DrawingUnits::isValid() const noexcept {
    const auto within = [](int value, int least, int most) { return value >= least && value <= most; };
    return within(static_cast<int>(length), 1, 5) && within(lengthPrecision, 0, kMostPrecision)
        && within(static_cast<int>(angle), 0, 4) && within(anglePrecision, 0, kMostPrecision)
        && std::isfinite(zeroDirection) && within(insertUnit, 0, static_cast<int>(kInsertUnits.size()) - 1);
}

std::span<const InsertUnit> insertUnits() noexcept {
    return kInsertUnits;
}

double insertScale(const DrawingUnits& from, const DrawingUnits& to) noexcept {
    const double a = kInsertUnits[static_cast<std::size_t>(from.insertUnit)].millimetres;
    const double b = kInsertUnits[static_cast<std::size_t>(to.insertUnit)].millimetres;
    return a > 0.0 && b > 0.0 ? a / b : 1.0;
}

double turnSign(const DrawingUnits& units) noexcept {
    return units.clockwise ? -1.0 : 1.0;
}

std::string formatLength(const DrawingUnits& units, double value, Zeros zeros) {
    const int precision = units.lengthPrecision;
    if (units.length == LengthFormat::Scientific) {
        return std::format("{:.{}E}", geometry::isZero(value, 1e-300) ? 0.0 : value, precision);
    }
    if (units.length == LengthFormat::Decimal || std::abs(value) * 256.0 > kMostExact) {
        return decimal(value, precision, zeros);
    }
    if (units.length == LengthFormat::Engineering) {
        const double size = rounded(std::abs(value), precision);
        const auto feet = static_cast<std::int64_t>(size / 12.0);
        const double inches = rounded(size - 12.0 * static_cast<double>(feet), precision);
        const auto text = inFeet(feet, decimal(inches, precision, zeros), inches <= 0.0);
        return (value < 0.0 && size > 0.0 ? "-" : "") + text;
    }
    const std::int64_t of = std::int64_t{1} << precision;
    const auto n = static_cast<std::int64_t>(std::llround(std::abs(value) * static_cast<double>(of)));
    const std::string sign = value < 0.0 && n > 0 ? "-" : "";
    const auto whole = n / of;
    if (units.length == LengthFormat::Fractional) {
        return sign + withFraction(whole, n % of, of);
    }
    const auto feet = whole / 12;
    auto inches = withFraction(whole % 12, n % of, of);
    if (feet > 0 && whole % 12 == 0 && n % of != 0) {
        inches = "0 " + inches; // 1'-0 1/2"
    }
    return sign + inFeet(feet, inches, n % (12 * of) == 0);
}

std::string formatArea(const DrawingUnits& units, double value) {
    if (units.length == LengthFormat::Engineering || units.length == LengthFormat::Architectural) {
        const bool english = text::language() == text::Language::English;
        return std::format(
            "{} {} ({} {})", decimal(value, 4, Zeros::Keep), english ? "sq. in" : "cal²",
            decimal(value / 144.0, 4, Zeros::Keep), english ? "sq. ft" : "stóp²"
        );
    }
    return formatLength(units, value);
}

std::string formatDirection(const DrawingUnits& units, double radians, Zeros zeros) {
    return formatAngle(
        units, normalized(turnSign(units) * (radians - units.zeroDirection / kDegrees)), true, zeros
    );
}

std::string formatTurn(const DrawingUnits& units, double radians, Zeros zeros) {
    auto plain = units;
    if (plain.angle == AngleFormat::Surveyors) {
        plain.angle = AngleFormat::DegreesMinutesSeconds; // it points nowhere
    }
    return formatAngle(plain, normalized(turnSign(units) * radians), true, zeros);
}

std::string formatSpan(const DrawingUnits& units, double radians, Zeros zeros) {
    return formatAngle(units, radians, false, zeros);
}

std::optional<double> parseLength(const DrawingUnits& units, std::string_view text) {
    const double sign = takeSign(text);
    const bool inFeet = units.length == LengthFormat::Engineering || units.length == LengthFormat::Architectural;
    double feet = 0.0;
    if (const auto mark = text.find('\''); inFeet && mark != std::string_view::npos) {
        const auto value = parsePlain(text.substr(0, mark));
        if (!value) {
            return std::nullopt;
        }
        feet = *value;
        text = trimmed(text.substr(mark + 1));
        if (text.starts_with('-')) {
            text.remove_prefix(1);
        }
        if (text.empty()) {
            return sign * 12.0 * feet;
        }
    }
    if (inFeet && text.ends_with('"')) {
        text.remove_suffix(1);
    }
    return parseMixed(text).transform([&](double inches) { return sign * (12.0 * feet + inches); });
}

std::optional<double> parseSpan(const DrawingUnits& units, std::string_view text) {
    std::string plain;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text.substr(i).starts_with("°")) {
            plain += 'D';
            i += std::string_view{"°"}.size() - 1;
        } else if (text[i] != ' ' && text[i] != '\t') {
            plain += text[i] >= 'a' && text[i] <= 'z' ? static_cast<char>(text[i] - 'a' + 'A') : text[i];
        }
    }
    std::string_view rest{plain};
    const double sign = takeSign(rest);
    if (rest.empty()) {
        return std::nullopt;
    }
    if (const auto degrees = parseBearing(rest, units.angle == AngleFormat::Surveyors)) {
        return sign * *degrees / kDegrees;
    }
    double perRadian = units.angle == AngleFormat::Grads ? kGrads : units.angle == AngleFormat::Radians ? 1.0 : kDegrees;
    if (rest.ends_with('G') || rest.ends_with('R')) {
        perRadian = rest.ends_with('G') ? kGrads : 1.0;
        rest.remove_suffix(1);
        return parsePlain(rest).transform([&](double value) { return sign * value / perRadian; });
    }
    if (rest.contains('D')) {
        perRadian = kDegrees;
    }
    return parseDegrees(rest).transform([&](double value) { return sign * value / perRadian; });
}

std::optional<double> parseTurn(const DrawingUnits& units, std::string_view text) {
    return parseSpan(units, text).transform([&](double value) { return turnSign(units) * value; });
}

std::optional<double> parseDirection(const DrawingUnits& units, std::string_view text) {
    text = trimmed(text);
    if (text.starts_with("<<<")) {
        return parseSpan(units, text.substr(3));
    }
    if (text.starts_with("<<")) {
        return parseSpan({}, text.substr(2));
    }
    if (text.starts_with('<')) {
        text.remove_prefix(1);
    }
    return parseTurn(units, text).transform([&](double value) { return units.zeroDirection / kDegrees + value; });
}

} // namespace microcad::core::model
