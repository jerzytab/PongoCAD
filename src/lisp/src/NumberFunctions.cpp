#include "Machine.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

namespace pongocad::lisp {

namespace {

bool isWhole(const Value& value) { return std::holds_alternative<std::int32_t>(value); }

/// Too large for a whole number, it goes on with a fraction.
Value fromWhole(std::int64_t value) {
    using Limits = std::numeric_limits<std::int32_t>;
    return value >= Limits::min() && value <= Limits::max() ? Value{static_cast<std::int32_t>(value)} : Value{static_cast<double>(value)};
}

Value fromReal(double value) {
    if (!std::isfinite(value)) {
        Machine::fail("floating-point exception");
    }
    return value;
}

template <typename Whole, typename Real>
Value folded(Machine& m, Arguments a, Whole whole, Real real) {
    if (a.empty()) {
        return std::int32_t{0};
    }
    Value out = a[0];
    (void)m.number(out);
    for (const auto& next : a.subspan(1)) {
        const double y = m.number(next);
        out = isWhole(out) && isWhole(next) ? whole(std::int64_t{std::get<std::int32_t>(out)}, std::int64_t{std::get<std::int32_t>(next)})
                                            : fromReal(real(m.number(out), y));
    }
    return out;
}

Value plus(Machine& m, Arguments a) {
    return folded(m, a, [](auto x, auto y) { return fromWhole(x + y); }, [](double x, double y) { return x + y; });
}
Value minus(Machine& m, Arguments a) {
    if (a.size() == 1) {
        return isWhole(a[0]) ? fromWhole(-std::int64_t{std::get<std::int32_t>(a[0])}) : Value{-m.number(a[0])};
    }
    return folded(m, a, [](auto x, auto y) { return fromWhole(x - y); }, [](double x, double y) { return x - y; });
}
Value times(Machine& m, Arguments a) {
    return folded(m, a, [](auto x, auto y) { return fromWhole(x * y); }, [](double x, double y) { return x * y; });
}
Value divided(Machine& m, Arguments a) {
    for (std::size_t i = 1; i < a.size(); ++i) {
        if (m.number(a[i]) == 0.0) {
            Machine::fail("divide by zero");
        }
    }
    return folded(m, a, [](auto x, auto y) { return fromWhole(x / y); }, [](double x, double y) { return x / y; });
}
Value rem(Machine& m, Arguments a) {
    for (std::size_t i = 1; i < a.size(); ++i) {
        if (m.number(a[i]) == 0.0) {
            Machine::fail("divide by zero");
        }
    }
    return folded(m, a, [](auto x, auto y) { return fromWhole(x % y); }, [](double x, double y) { return std::fmod(x, y); });
}
Value most(Machine& m, Arguments a) {
    return folded(m, a, [](auto x, auto y) { return fromWhole(std::max(x, y)); }, [](double x, double y) { return std::max(x, y); });
}
Value least(Machine& m, Arguments a) {
    return folded(m, a, [](auto x, auto y) { return fromWhole(std::min(x, y)); }, [](double x, double y) { return std::min(x, y); });
}
Value oneMore(Machine& m, Arguments a) {
    const std::array<Value, 2> both{a[0], std::int32_t{1}};
    return plus(m, both);
}
Value oneLess(Machine& m, Arguments a) {
    const std::array<Value, 2> both{a[0], std::int32_t{1}};
    return minus(m, both);
}
Value absolute(Machine& m, Arguments a) {
    return isWhole(a[0]) ? fromWhole(std::abs(std::int64_t{std::get<std::int32_t>(a[0])})) : Value{std::abs(m.number(a[0]))};
}
Value gcd(Machine& m, Arguments a) {
    auto x = std::abs(std::int64_t{m.whole(a[0])});
    auto y = std::abs(std::int64_t{m.whole(a[1])});
    while (y != 0) {
        x = std::exchange(y, x % y);
    }
    return fromWhole(x);
}
Value expt(Machine& m, Arguments a) {
    const double out = std::pow(m.number(a[0]), m.number(a[1]));
    constexpr double kMost = std::numeric_limits<std::int32_t>::max();
    return isWhole(a[0]) && isWhole(a[1]) && std::get<std::int32_t>(a[1]) >= 0 && std::abs(out) <= kMost ? Value{static_cast<std::int32_t>(std::lround(out))}
                                                                                                          : fromReal(out);
}
Value exponential(Machine& m, Arguments a) { return fromReal(std::exp(m.number(a[0]))); }
Value logarithm(Machine& m, Arguments a) {
    if (!(m.number(a[0]) > 0.0)) {
        Machine::fail("function undefined for argument");
    }
    return std::log(m.number(a[0]));
}
Value root(Machine& m, Arguments a) {
    if (m.number(a[0]) < 0.0) {
        Machine::fail("function undefined for argument");
    }
    return std::sqrt(m.number(a[0]));
}
Value sine(Machine& m, Arguments a) { return std::sin(m.number(a[0])); }
Value cosine(Machine& m, Arguments a) { return std::cos(m.number(a[0])); }
Value arcTangent(Machine& m, Arguments a) { return a.size() == 1 ? std::atan(m.number(a[0])) : std::atan2(m.number(a[0]), m.number(a[1])); }
Value fix(Machine& m, Arguments a) {
    const double out = std::trunc(m.number(a[0]));
    constexpr double kMost = std::numeric_limits<std::int32_t>::max();
    return std::abs(out) <= kMost ? Value{static_cast<std::int32_t>(out)} : Value{out};
}
Value real(Machine& m, Arguments a) { return m.number(a[0]); }

/// Numbers by size and texts by their characters; every one with the next.
template <typename Good>
Value ordered(Machine& m, Arguments a, Good good) {
    for (std::size_t i = 0; i + 1 < a.size(); ++i) {
        const auto* x = std::get_if<Text>(&a[i]);
        const auto* y = std::get_if<Text>(&a[i + 1]);
        double order = 0.0;
        if (x != nullptr && y != nullptr) {
            order = static_cast<double>((*x)->compare(**y));
        } else {
            order = m.number(a[i]) - m.number(a[i + 1]);
        }
        if (!good(order)) {
            return {};
        }
    }
    return m.truth(true);
}
/// These take anything.
Value same(Machine& m, Arguments a) {
    for (std::size_t i = 0; i + 1 < a.size(); ++i) {
        if (listOf(a[i]) != nullptr ? !(a[i] == a[i + 1]) : !m.areEqual(a[i], a[i + 1], 0.0)) {
            return {};
        }
    }
    return m.truth(true);
}
Value different(Machine& m, Arguments a) {
    for (std::size_t i = 0; i + 1 < a.size(); ++i) {
        if (m.areEqual(a[i], a[i + 1], 0.0)) {
            return {};
        }
    }
    return m.truth(true);
}
Value less(Machine& m, Arguments a) { return ordered(m, a, [](double order) { return order < 0.0; }); }
Value lessOrSame(Machine& m, Arguments a) { return ordered(m, a, [](double order) { return order <= 0.0; }); }
Value greater(Machine& m, Arguments a) { return ordered(m, a, [](double order) { return order > 0.0; }); }
Value greaterOrSame(Machine& m, Arguments a) { return ordered(m, a, [](double order) { return order >= 0.0; }); }

Value isZero(Machine& m, Arguments a) { return m.truth(m.number(a[0]) == 0.0); }
Value isNegative(Machine& m, Arguments a) { return m.truth(m.number(a[0]) < 0.0); }

template <typename Join>
Value bits(Machine& m, Arguments a, std::uint32_t start, Join join) {
    for (const auto& one : a) {
        start = join(start, static_cast<std::uint32_t>(m.whole(one)));
    }
    return static_cast<std::int32_t>(start);
}
Value bitsAnd(Machine& m, Arguments a) {
    return a.empty() ? Value{std::int32_t{0}} : bits(m, a, ~0U, [](auto x, auto y) { return x & y; });
}
Value bitsOr(Machine& m, Arguments a) { return bits(m, a, 0U, [](auto x, auto y) { return x | y; }); }
Value bitsNot(Machine& m, Arguments a) { return static_cast<std::int32_t>(~static_cast<std::uint32_t>(m.whole(a[0]))); }
Value shifted(Machine& m, Arguments a) {
    const auto by = m.whole(a[1]);
    const auto value = static_cast<std::uint32_t>(m.whole(a[0]));
    return by <= -32 || by >= 32 ? Value{std::int32_t{0}} : Value{static_cast<std::int32_t>(by >= 0 ? value << by : value >> -by)};
}
Value boole(Machine& m, Arguments a) {
    const auto kind = static_cast<std::uint32_t>(m.whole(a[0]));
    auto out = static_cast<std::uint32_t>(m.whole(a[1]));
    for (const auto& one : a.subspan(2)) {
        const auto next = static_cast<std::uint32_t>(m.whole(one));
        out = ((kind & 1U) != 0 ? out & next : 0U) | ((kind & 2U) != 0 ? out & ~next : 0U) | ((kind & 4U) != 0 ? ~out & next : 0U)
            | ((kind & 8U) != 0 ? ~out & ~next : 0U);
    }
    return static_cast<std::int32_t>(out);
}

double turnOf(double angle) {
    const double out = std::fmod(angle, 2.0 * std::numbers::pi);
    return out < 0.0 ? out + 2.0 * std::numbers::pi : out;
}
Value polar(Machine& m, Arguments a) {
    const auto from = m.point(a[0]);
    const double angle = m.number(a[1]);
    const double distance = m.number(a[2]);
    return m.fromPoint({from[0] + distance * std::cos(angle), from[1] + distance * std::sin(angle), from[2]});
}
Value distance(Machine& m, Arguments a) {
    const auto p = m.point(a[0]);
    const auto q = m.point(a[1]);
    return std::hypot(q[0] - p[0], q[1] - p[1], q[2] - p[2]);
}
Value angle(Machine& m, Arguments a) {
    const auto p = m.point(a[0]);
    const auto q = m.point(a[1]);
    return turnOf(std::atan2(q[1] - p[1], q[0] - p[0]));
}
/// Where two lines meet; without the last argument, or with one that is not nil, only between their ends.
Value inters(Machine& m, Arguments a) {
    const auto p = m.point(a[0]);
    const auto q = m.point(a[1]);
    const auto r = m.point(a[2]);
    const auto s = m.point(a[3]);
    const double dx = q[0] - p[0];
    const double dy = q[1] - p[1];
    const double ex = s[0] - r[0];
    const double ey = s[1] - r[1];
    const double cross = dx * ey - dy * ex;
    constexpr double kParallel = 1e-12;
    if (std::abs(cross) <= kParallel * std::hypot(dx, dy) * std::hypot(ex, ey)) {
        return {};
    }
    const double along = ((r[0] - p[0]) * ey - (r[1] - p[1]) * ex) / cross;
    const double other = ((r[0] - p[0]) * dy - (r[1] - p[1]) * dx) / cross;
    constexpr double kEnds = 1e-10;
    const auto within = [](double t) { return t >= -kEnds && t <= 1.0 + kEnds; };
    if ((a.size() < 5 || !isNil(a[4])) && !(within(along) && within(other))) {
        return {};
    }
    return m.fromPoint({p[0] + along * dx, p[1] + along * dy, 0.0});
}

constexpr std::array kFunctions{
    Builtin{"+", 0, kAny, plus},      Builtin{"-", 0, kAny, minus},        Builtin{"*", 0, kAny, times},       Builtin{"/", 0, kAny, divided},
    Builtin{"REM", 0, kAny, rem},     Builtin{"MAX", 0, kAny, most},       Builtin{"MIN", 0, kAny, least},     Builtin{"1+", 1, 1, oneMore},
    Builtin{"1-", 1, 1, oneLess},     Builtin{"ABS", 1, 1, absolute},      Builtin{"GCD", 2, 2, gcd},          Builtin{"EXPT", 2, 2, expt},
    Builtin{"EXP", 1, 1, exponential}, Builtin{"LOG", 1, 1, logarithm},    Builtin{"SQRT", 1, 1, root},        Builtin{"SIN", 1, 1, sine},
    Builtin{"COS", 1, 1, cosine},     Builtin{"ATAN", 1, 2, arcTangent},   Builtin{"FIX", 1, 1, fix},          Builtin{"FLOAT", 1, 1, real},
    Builtin{"=", 1, kAny, same},      Builtin{"/=", 1, kAny, different},   Builtin{"<", 1, kAny, less},        Builtin{"<=", 1, kAny, lessOrSame},
    Builtin{">", 1, kAny, greater},   Builtin{">=", 1, kAny, greaterOrSame}, Builtin{"ZEROP", 1, 1, isZero},   Builtin{"MINUSP", 1, 1, isNegative},
    Builtin{"LOGAND", 0, kAny, bitsAnd}, Builtin{"LOGIOR", 0, kAny, bitsOr}, Builtin{"~", 1, 1, bitsNot},      Builtin{"LSH", 2, 2, shifted},
    Builtin{"BOOLE", 2, kAny, boole}, Builtin{"POLAR", 3, 3, polar},       Builtin{"DISTANCE", 2, 2, distance}, Builtin{"ANGLE", 2, 2, angle},
    Builtin{"INTERS", 4, 5, inters},
};

} // namespace

std::span<const Builtin> numberFunctions() { return kFunctions; }

} // namespace pongocad::lisp
