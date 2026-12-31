// Between numbers and texts.

#include "Machine.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <numbers>
#include <numeric>
#include <utility>

namespace pongocad::lisp {

namespace {

constexpr double kDegree = std::numbers::pi / 180.0;
constexpr double kMostExact = 1e15; ///< as a whole number of parts

std::string withoutZeros(std::string text) {
    if (text.find('.') != std::string::npos) {
        text.erase(text.find_last_not_of('0') + 1);
        if (text.ends_with('.')) {
            text.pop_back();
        }
    }
    return text == "-0" ? "0" : text;
}

std::string decimal(double value, int places, bool zeros) {
    auto out = std::format("{:.{}f}", value, places);
    if (std::ranges::all_of(out, [](char c) { return c == '-' || c == '0' || c == '.'; }) && out.starts_with('-')) {
        out.erase(0, 1);
    }
    return zeros ? out : withoutZeros(std::move(out));
}

/// 3 1/2, with parts of a power of two.
std::string withFraction(double value, int places) {
    const auto parts = std::int64_t{1} << places;
    auto count = static_cast<std::int64_t>(std::llround(std::abs(value) * static_cast<double>(parts)));
    const auto whole = count / parts;
    count %= parts;
    const auto common = std::gcd(count, parts);
    std::string out = value < 0.0 && (whole != 0 || count != 0) ? "-" : "";
    if (count == 0) {
        return out + std::to_string(whole);
    }
    if (whole != 0) {
        out += std::to_string(whole) + ' ';
    }
    return out + std::format("{}/{}", count / common, parts / common);
}

std::string feet(double value, int places, bool fractions, bool zeros) {
    constexpr double kFoot = 12.0;
    const double step = fractions ? std::ldexp(1.0, -places) : std::pow(10.0, -places);
    const double size = std::round(std::abs(value) / step) * step;
    const double whole = std::floor(size / kFoot + step * 1e-3);
    const double rest = std::max(size - whole * kFoot, 0.0);
    std::string out = value < 0.0 && size > 0.0 ? "-" : "";
    if (whole > 0.0) {
        out += std::format("{:.0f}'-", whole);
    }
    return out + (fractions ? withFraction(rest, places) : decimal(rest, places, zeros)) + '"';
}

constexpr int kMostPlaces = 15;
int placesOf(double value) { return static_cast<int>(std::clamp(value, 0.0, static_cast<double>(kMostPlaces))); }

Value rtos(Machine& m, Arguments a) {
    const double value = m.number(a[0]);
    const auto mode = a.size() > 1 ? m.whole(a[1]) : static_cast<std::int32_t>(m.variable("LUNITS", 2.0));
    const int places = placesOf(a.size() > 2 ? m.number(a[2]) : m.variable("LUPREC", 4.0));
    const bool zeros = (static_cast<int>(m.variable("DIMZIN", 8.0)) & 8) == 0;
    if (mode >= 3 && std::abs(value) * std::ldexp(1.0, places) > kMostExact) {
        return m.text(decimal(value, places, zeros));
    }
    switch (mode) {
        case 1: return m.text(std::format("{:.{}E}", value, places));
        case 2: return m.text(decimal(value, places, zeros));
        case 3: return m.text(feet(value, places, false, zeros));
        case 4: return m.text(feet(value, std::min(places, 8), true, zeros));
        case 5: return m.text(withFraction(value, std::min(places, 8)));
        default: m.badType("fixnump:", a.size() > 1 ? a[1] : Value{mode});
    }
}

/// With as many of degrees, minutes and seconds as the places ask for.
std::string inMinutes(double degrees, int places) {
    const int beyond = std::max(places - 4, 0);
    const double step = places <= 0 ? 1.0 : places <= 2 ? 1.0 / 60.0 : std::pow(10.0, -beyond) / 3600.0;
    const double size = std::round(degrees / step) * step + step * 1e-6;
    const double whole = std::floor(size);
    auto out = std::format("{:.0f}d", whole);
    if (places > 0) {
        const double minutes = (size - whole) * 60.0;
        out += std::format("{:.0f}'", std::floor(minutes));
        if (places > 2) {
            out += std::format("{:.{}f}\"", (minutes - std::floor(minutes)) * 60.0, beyond);
        }
    }
    return out;
}

double turnOf(double angle) {
    const double out = std::fmod(angle, 2.0 * std::numbers::pi);
    return out < 0.0 ? out + 2.0 * std::numbers::pi : out;
}

std::string bearing(double angle, int places) {
    const double degrees = angle / kDegree;
    constexpr double kNear = 1e-9;
    for (const auto& [at, name] : {std::pair{0.0, "E"}, std::pair{90.0, "N"}, std::pair{180.0, "W"}, std::pair{270.0, "S"}, std::pair{360.0, "E"}}) {
        if (std::abs(degrees - at) < kNear) {
            return name;
        }
    }
    const bool north = degrees < 180.0;
    const bool east = degrees < 90.0 || degrees > 270.0;
    const double from = std::abs(degrees - (north ? 90.0 : 270.0));
    return std::format("{} {} {}", north ? 'N' : 'S', inMinutes(from, places), east ? 'E' : 'W');
}

Value angtos(Machine& m, Arguments a) {
    const double angle = turnOf(m.number(a[0]));
    const auto mode = a.size() > 1 ? m.whole(a[1]) : static_cast<std::int32_t>(m.variable("AUNITS", 0.0));
    const int places = std::min(placesOf(a.size() > 2 ? m.number(a[2]) : m.variable("AUPREC", 0.0)), 8);
    switch (mode) {
        case 0: return m.text(decimal(angle / kDegree, places, false));
        case 1: return m.text(inMinutes(angle / kDegree, places));
        case 2: return m.text(decimal(angle / std::numbers::pi * 200.0, places, false) + 'g');
        case 3: return m.text(decimal(angle, places, false) + 'r');
        case 4: return m.text(bearing(angle, places));
        default: m.badType("fixnump:", a.size() > 1 ? a[1] : Value{mode});
    }
}

/// The number that the text begins with.
double leading(std::string_view& text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '+')) {
        text.remove_prefix(1);
    }
    double out = 0.0;
    const auto digits = text.starts_with('-') ? text.substr(1) : text;
    if (digits.empty() || !((digits[0] >= '0' && digits[0] <= '9') || digits[0] == '.')) {
        return 0.0;
    }
    const auto read = std::from_chars(text.data(), text.data() + text.size(), out);
    if (read.ec != std::errc{}) {
        return 0.0;
    }
    text.remove_prefix(static_cast<std::size_t>(read.ptr - text.data()));
    return out;
}

Value atof(Machine& m, Arguments a) {
    std::string_view text = m.string(a[0]);
    return leading(text);
}
Value atoi(Machine& m, Arguments a) {
    std::string_view text = m.string(a[0]);
    const double out = std::trunc(leading(text));
    return static_cast<std::int32_t>(std::clamp(out, -2147483648.0, 2147483647.0));
}
Value itoa(Machine& m, Arguments a) { return m.text(std::to_string(m.whole(a[0]))); }

/// A number, perhaps followed by a fraction, and nothing else.
Value distof(Machine& m, Arguments a) {
    std::string_view text = m.string(a[0]);
    const auto before = text.size();
    double out = leading(text);
    if (text.size() == before) {
        return {};
    }
    const auto fraction = [&](double top) -> bool {
        text.remove_prefix(1);
        const double bottom = leading(text);
        if (bottom == 0.0) {
            return false;
        }
        out = top / bottom;
        return true;
    };
    if (text.starts_with('/')) {
        if (!fraction(out)) {
            return {};
        }
    } else if (text.starts_with(' ')) {
        const double whole = out;
        const double top = leading(text);
        if (!text.starts_with('/') || !fraction(top)) {
            return {};
        }
        out = whole < 0.0 ? whole - out : whole + out;
    }
    return text.empty() ? Value{out} : Value{};
}

Value angtof(Machine& m, Arguments a) {
    std::string_view text = m.string(a[0]);
    const auto mode = a.size() > 1 ? m.whole(a[1]) : static_cast<std::int32_t>(m.variable("AUNITS", 0.0));
    const auto before = text.size();
    double out = leading(text);
    if (text.size() == before) {
        return {};
    }
    const auto takes = [&](std::string_view mark) {
        const bool is = text.starts_with(mark);
        text.remove_prefix(is ? mark.size() : 0);
        return is;
    };
    if (takes("g")) {
        out *= std::numbers::pi / 200.0;
    } else if (takes("r")) {
        // as it is
    } else if (takes("d") || takes("\xC2\xB0")) {
        const double sign = out < 0.0 ? -1.0 : 1.0;
        for (double part = 60.0; !text.empty() && part <= 3600.0; part *= 60.0) {
            out += sign * leading(text) / part;
            (void)takes(part < 3600.0 ? "'" : "\"");
        }
        out *= kDegree;
    } else {
        out *= mode == 2 ? std::numbers::pi / 200.0 : mode == 3 ? 1.0 : kDegree;
    }
    return text.empty() ? Value{out} : Value{};
}

Value read(Machine& m, Arguments a) {
    const Maker maker{
        [&m](std::string_view name) { return m.symbol(name); },
        [&m](Value car, Value cdr) { return m.cons(std::move(car), std::move(cdr)); },
    };
    Reader reader{m.string(a[0]), maker};
    return reader.next().value_or(Value{});
}
Value written(Machine& m, Arguments a) { return m.text(m.printed(a[0], true)); }
Value shown(Machine& m, Arguments a) { return m.text(m.printed(a[0], false)); }
Value symbolName(Machine& m, Arguments a) { return m.text(m.symbolIn(a[0])->name); }

constexpr std::array kFunctions{
    Builtin{"RTOS", 1, 3, rtos},
    Builtin{"ANGTOS", 1, 3, angtos},
    Builtin{"ATOF", 1, 1, atof},
    Builtin{"ATOI", 1, 1, atoi},
    Builtin{"ITOA", 1, 1, itoa},
    Builtin{"DISTOF", 1, 2, distof},
    Builtin{"ANGTOF", 1, 2, angtof},
    Builtin{"READ", 1, 1, read},
    Builtin{"VL-PRIN1-TO-STRING", 1, 1, written},
    Builtin{"VL-PRINC-TO-STRING", 1, 1, shown},
    Builtin{"VL-SYMBOL-NAME", 1, 1, symbolName},
};

} // namespace

std::span<const Builtin> conversions() { return kFunctions; }

} // namespace pongocad::lisp
