#include <opencad2d/core/geometry/Dashes.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace opencad2d::core::geometry {

double patternLength(std::span<const double> pattern) noexcept {
    double sum = 0.0;
    for (const double element : pattern) {
        sum += std::abs(element);
    }
    return sum;
}

std::vector<DashSpan> dashSpans(
    double length,
    std::span<const double> pattern,
    bool closed,
    double from,
    double to
) {
    from = std::max(from, 0.0);
    to = std::min(to, length);
    std::vector<DashSpan> spans;
    if (!(length > 0.0) || from > to) {
        return spans;
    }
    const double period = patternLength(pattern);
    // The small allowance keeps a path of exactly n periods at n, not n - 1.
    const double repeats = period > 0.0 ? std::floor(length / period + 1e-9) : 0.0;
    if (repeats < 1.0) {
        spans.push_back({from, to});
        return spans;
    }

    const double stretch = closed ? length / (repeats * period) : 1.0;
    const double step = period * stretch;
    const double first = std::max(pattern.front(), 0.0);
    // Length of the dash at either end of an open path.
    const double end = closed ? 0.0 : std::max((length - repeats * period + first) / 2.0, 0.0);
    const double origin = closed ? 0.0 : end - first;

    const auto emit = [&](double a, double b) {
        if (b >= from && a <= to) {
            spans.push_back({std::max(a, from), std::min(b, to)});
        }
    };
    const double firstRepeat = std::clamp(std::floor((from - origin) / step), 0.0, repeats);
    const double lastRepeat = std::clamp(std::floor((to - origin) / step), 0.0, repeats);
    for (double k = firstRepeat; k <= lastRepeat; k += 1.0) {
        double at = origin + k * step;
        if (k >= repeats) {
            // Past the last repetition: only the closing dash of an open path.
            if (!closed) {
                emit(at, first > 0.0 ? length : at);
            }
            break;
        }
        for (std::size_t i = 0; i < pattern.size(); ++i) {
            const double size = std::abs(pattern[i]) * stretch;
            if (pattern[i] >= 0.0) {
                const bool opening = !closed && k < 1.0 && i == 0 && first > 0.0;
                emit(opening ? 0.0 : at, at + size);
            }
            at += size;
        }
    }
    return spans;
}

} // namespace opencad2d::core::geometry
