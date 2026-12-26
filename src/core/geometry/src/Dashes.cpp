#include <pongocad/core/geometry/Dashes.hpp>

#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>

namespace pongocad::core::geometry {

double patternLength(std::span<const double> pattern) noexcept {
    double sum = 0.0;
    for (const double element : pattern) {
        sum += std::abs(element);
    }
    return sum;
}

namespace {

/// Where the repetitions of a pattern lie on a path.
struct Repeats {
    double count{0.0}; ///< whole ones; below 1 the path is solid
    double stretch{1.0};
    double step{0.0};
    double origin{0.0}; ///< of the first one; an open path begins inside its dash

    Repeats(double length, double period, double firstElement, bool closed) {
        // The small allowance keeps a path of exactly n periods at n, not n - 1.
        count = period > 0.0 ? std::floor(length / period + 1e-9) : 0.0;
        if (count < 1.0) {
            return;
        }
        stretch = closed ? length / (count * period) : 1.0;
        step = period * stretch;
        if (!closed) {
            const double first = std::max(firstElement, 0.0);
            // Length of the dash at either end of an open path.
            const double end = std::max((length - count * period + first) / 2.0, 0.0);
            origin = end - first;
        }
    }
};

struct Gap {
    double from{0.0};
    double to{0.0};
    bool marked{false}; ///< a mark lies in it
};

/// Element `index` of the pattern; a dash is never marked.
Gap gapOf(const LinePattern& pattern, std::size_t index) {
    Gap out;
    out.from = patternLength(std::span{pattern.dashes}.first(index));
    out.to = out.from + std::abs(pattern.dashes[index]);
    out.marked = pattern.dashes[index] < 0.0 && std::ranges::any_of(pattern.marks, [&](const LineMark& mark) {
        return mark.at > out.from && mark.at < out.to;
    });
    return out;
}

/// The gap a mark lies in; the mark itself when it lies on a dash.
Gap gapAround(const LinePattern& pattern, const LineMark& mark) {
    for (std::size_t i = 0; i < pattern.dashes.size(); ++i) {
        const auto gap = gapOf(pattern, i);
        if (gap.marked && mark.at > gap.from && mark.at < gap.to) {
            return gap;
        }
    }
    return {mark.at, mark.at, false};
}

/// How far a symbol drawn to one side of its place reaches back and ahead along
/// the line, if it stands in a gap in place of the line, as a zigzag of
/// AutoCAD does. Nothing for others, e.g. a post, which may stand at the end.
std::pair<double, double> sideOf(const LinePattern& pattern, const LineMark& mark) {
    double back = 0.0;
    double ahead = 0.0;
    for (const auto& stroke : mark.strokes) {
        for (const auto& p : stroke) {
            back = std::max(back, -p.x);
            ahead = std::max(ahead, p.x);
        }
    }
    const double least = 1e-6 * (back + ahead); // rounding of a turned shape
    if (back > least && ahead > least) {
        return {};
    }
    const double period = patternLength(pattern.dashes);
    double middle = mark.at + (ahead - back) / 2.0;
    middle -= std::floor(middle / period) * period;
    for (std::size_t i = 0; i < pattern.dashes.size(); ++i) {
        const auto gap = gapOf(pattern, i);
        if (pattern.dashes[i] < 0.0 && middle >= gap.from && middle <= gap.to) {
            return {back, ahead};
        }
    }
    return {};
}

/// How far from its place on the line a mark reaches.
double reachOf(const LineMark& mark) {
    double reach = 0.0;
    for (const auto& stroke : mark.strokes) {
        for (const auto& p : stroke) {
            reach = std::max(reach, p.length());
        }
    }
    // Wider than any letters.
    return std::abs(mark.offset) + reach + mark.height * (1.0 + static_cast<double>(mark.text.size()));
}

} // namespace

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
    const auto [repeats, stretch, step, origin] =
        Repeats{length, patternLength(pattern), pattern.empty() ? 0.0 : pattern.front(), closed};
    if (repeats < 1.0) {
        spans.push_back({from, to});
        return spans;
    }
    const double first = std::max(pattern.front(), 0.0);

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

std::vector<DashSpan> dashSpans(double length, const LinePattern& pattern, double scale, bool closed, double from, double to) {
    std::vector<double> scaled = pattern.dashes;
    for (double& element : scaled) {
        element *= scale;
    }
    const double period = patternLength(scaled);
    if (pattern.marks.empty() || closed || !(period > 0.0)) {
        return dashSpans(length, scaled, closed, from, to);
    }
    from = std::max(from, 0.0);
    to = std::min(to, length);
    std::vector<DashSpan> spans;
    const Repeats repeats{length, period, scaled.front(), false};
    const double slack = 1e-9 * length;
    for (double k = std::floor((from - repeats.origin) / period); repeats.origin + k * period <= to; k += 1.0) {
        double at = repeats.origin + k * period;
        for (std::size_t i = 0; i < scaled.size(); ++i) {
            const double end = at + std::abs(scaled[i]);
            const bool fits = at >= -slack && end <= length + slack && (repeats.count >= 1.0 || !gapOf(pattern, i).marked);
            if ((scaled[i] >= 0.0 || !fits) && end >= from && at <= to) {
                spans.push_back({std::max(at, from), std::min(end, to)});
            }
            at = end;
        }
    }
    return spans;
}

bool isClosedPath(std::span<const Vec2> path) noexcept {
    return path.size() > 2 && areClose(path.front(), path.back(), 1e-9 * pathLength(path));
}

double pathLength(std::span<const Vec2> path) noexcept {
    double length = 0.0;
    for (std::size_t i = 1; i < path.size(); ++i) {
        length += (path[i] - path[i - 1]).length();
    }
    return length;
}

std::optional<std::pair<double, double>> clippedSegment(const Vec2& a, const Vec2& b, const BoundingBox& box) noexcept {
    // Liang-Barsky.
    double t0 = 0.0;
    double t1 = 1.0;
    const auto clip = [&](double origin, double delta, double low, double high) {
        if (delta == 0.0) {
            return origin >= low && origin <= high;
        }
        const double u = (low - origin) / delta;
        const double v = (high - origin) / delta;
        t0 = std::max(t0, std::min(u, v));
        t1 = std::min(t1, std::max(u, v));
        return t0 <= t1;
    };
    if (!clip(a.x, b.x - a.x, box.min.x, box.max.x) || !clip(a.y, b.y - a.y, box.min.y, box.max.y)) {
        return std::nullopt;
    }
    return std::pair{t0, t1};
}

std::vector<PlacedMark> marksAlong(
    std::span<const Vec2> path, const LinePattern& pattern, double scale, const std::optional<BoundingBox>& window
) {
    std::vector<PlacedMark> out;
    const double length = pathLength(path);
    const double period = patternLength(pattern.dashes) * scale;
    if (pattern.marks.empty() || !(period > 0.0) || !(length > 0.0)) {
        return out;
    }
    const Repeats repeats{length, period, pattern.dashes.front() * scale, isClosedPath(path)};
    if (repeats.count < 1.0 && !pattern.fromEnds) {
        return out;
    }

    struct At {
        double distance;
        const LineMark* mark;
        bool back;
    };
    double start = 0.0; // distance from the beginning of the path to the chord
    for (std::size_t i = 1; i < path.size(); ++i) {
        const auto& a = path[i - 1];
        const auto& b = path[i];
        const double chord = (b - a).length();
        if (!(chord > 0.0)) {
            continue;
        }
        const auto direction = (b - a) / chord;
        const bool last = isClose(start + chord, length, 1e-12 * length);
        std::vector<At> here;
        for (const auto& mark : pattern.marks) {
            double from = start;
            double to = start + chord;
            if (window) {
                const auto shown = clippedSegment(a, b, window->inflated(reachOf(mark) * scale));
                if (!shown) {
                    continue;
                }
                from = start + shown->first * chord;
                to = start + shown->second * chord;
            }
            const double slack = 1e-9 * length;
            const auto belongs = [&](double at) {
                return at >= from - slack && at <= to + slack && (at < start + chord - slack || last) && at >= start - slack;
            };
            const auto put = [&](double first, double step, double low, double high, bool back) {
                const double begin = std::ceil((std::max(low, from) - first) / step - 1e-9);
                const double end = std::floor((std::min(high, to) - first) / step + 1e-9);
                for (double k = begin; k <= end; k += 1.0) {
                    if (const double at = first + k * step; belongs(at)) {
                        here.push_back({at, &mark, back});
                    }
                }
            };
            if (pattern.fromEnds) {
                const double first = std::fmod(mark.at * scale, period);
                put(first, period, first - slack, length / 2.0 - slack, false);
                // The same distances from the other end.
                const double steps = std::floor((length / 2.0 - slack - first) / period);
                if (steps >= 0.0) {
                    put(length - first - steps * period, period, length / 2.0 + slack, length, true);
                }
            } else {
                // The end of a closed path is its beginning again.
                double low = 0.0;
                double high = length * (1.0 - 1e-6);
                if (!isClosedPath(path)) {
                    const auto gap = gapAround(pattern, mark);
                    low = (mark.at - gap.from) * scale - slack;
                    high = length - (gap.to - mark.at) * scale + slack;
                    // It does not stick out past the ends.
                    const auto [back, ahead] = sideOf(pattern, mark);
                    low = std::max(low, back * scale - slack);
                    high = std::min(high, length - ahead * scale + slack);
                }
                put(repeats.origin + mark.at * scale * repeats.stretch, repeats.step, low, high, false);
            }
        }
        std::ranges::stable_sort(here, {}, &At::distance);
        for (const auto& [distance, mark, back] : here) {
            const auto along = back ? direction * -1.0 : direction;
            const Vec2 left{-along.y, along.x};
            out.push_back({
                mark, a + direction * (distance - start) + left * (mark->offset * scale),
                Angle::fromRadians(std::atan2(along.y, along.x)), scale,
            });
        }
        start += chord;
    }
    return out;
}

std::vector<std::vector<Vec2>> PlacedMark::strokes() const {
    auto out = mark->strokes;
    for (auto& stroke : out) {
        for (auto& p : stroke) {
            p = origin + (p * scale).rotated(direction);
        }
    }
    return out;
}

std::optional<Text> PlacedMark::text() const {
    if (mark->text.empty()) {
        return std::nullopt;
    }
    Text out;
    out.position = origin;
    out.height = mark->height * scale;
    out.content = mark->text;
    out.alignH = TextAlignH::Center;
    out.alignV = TextAlignV::Middle;
    // From the left or, going straight up, from the right side.
    const double turn = direction.normalizedTwoPi().radians();
    const bool upsideDown = turn > std::numbers::pi / 2.0 + 1e-6 && turn <= 1.5 * std::numbers::pi + 1e-6;
    out.rotation = upsideDown ? Angle::fromRadians(turn - std::numbers::pi).normalizedTwoPi() : direction.normalizedTwoPi();
    return out;
}

} // namespace pongocad::core::geometry
