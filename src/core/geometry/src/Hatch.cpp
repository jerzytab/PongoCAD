#include <microcad/core/geometry/Hatch.hpp>

#include <microcad/core/geometry/Intersections.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <utility>

namespace microcad::core::geometry {

namespace {

// --- Crossings with horizontal lines ----------------------------------------

/// A stretch of a loop that only rises or only falls, so a horizontal line
/// meets it at most once. Neighbours share their end values exactly.
struct Rise {
    Vec2 from;
    Vec2 to;
    bool isArc{false};
    Vec2 center{};
    double radius{0.0};
    double side{1.0}; ///< +1: the right half of the circle, -1: the left

    /// Counts the lower end but not the upper one: a line through a vertex
    /// crosses there once, or twice at a peak.
    [[nodiscard]] bool crosses(double y) const noexcept { return (from.y > y) != (to.y > y); }
    [[nodiscard]] double xAt(double y) const noexcept {
        if (isArc) {
            const double h = y - center.y;
            return center.x + side * std::sqrt(std::max(0.0, radius * radius - h * h));
        }
        return from.x + (to.x - from.x) * ((y - from.y) / (to.y - from.y));
    }
};

void addArcRises(std::vector<Rise>& out, const Vec2& a, const Vec2& b, double bulge) {
    const auto arc = bulgeToArc(a, b, bulge);
    if (!arc) {
        out.push_back(Rise{a, b});
        return;
    }
    const double start = (a - arc->center).angle().radians();
    const double sweep = 4.0 * std::atan(bulge);
    // Split at the top and bottom of the circle, in the order of travel.
    std::vector<double> turns;
    const double low = std::min(start, start + sweep);
    const double high = std::max(start, start + sweep);
    for (double k = std::floor(low / kPi) - 1.0; k * kPi <= high; k += 1.0) {
        const double turn = (k + 0.5) * kPi;
        if (turn > low && turn < high) {
            turns.push_back(turn);
        }
    }
    if (sweep < 0.0) {
        std::ranges::reverse(turns);
    }
    Vec2 from = a;
    double fromAngle = start;
    const auto add = [&](const Vec2& to, double toAngle) {
        const double middle = std::cos((fromAngle + toAngle) / 2.0);
        out.push_back(Rise{from, to, true, arc->center, arc->radius, middle >= 0.0 ? 1.0 : -1.0});
        from = to;
        fromAngle = toAngle;
    };
    for (const double turn : turns) {
        add(arc->center + Vec2{0.0, std::copysign(arc->radius, std::sin(turn))}, turn);
    }
    add(b, start + sweep);
}

/// The loops turned by -angle, cut into rises.
std::vector<Rise> risesOf(std::span<const Polyline> loops, Angle angle) {
    std::vector<Rise> out;
    const Angle back = Angle::fromRadians(-angle.radians());
    for (const auto& loop : loops) {
        std::vector<Vec2> points;
        points.reserve(loop.vertices.size());
        for (const auto& v : loop.vertices) {
            points.push_back(v.position.rotated(back));
        }
        for (std::size_t i = 0; i < points.size(); ++i) {
            addArcRises(out, points[i], points[(i + 1) % points.size()], loop.vertices[i].bulge);
        }
    }
    return out;
}

/// Calls visit(segment index, a, b, bulge) for every side of a closed loop.
template <typename Visit>
void forEachSide(const Polyline& loop, Visit visit) {
    for (std::size_t i = 0; i < loop.vertices.size(); ++i) {
        const auto& v = loop.vertices[i];
        visit(v.position, loop.vertices[(i + 1) % loop.vertices.size()].position, v.bulge);
    }
}

Vec2 closestOnLoops(std::span<const Polyline> loops, const Vec2& point) {
    Vec2 best = point;
    double bestDistance = std::numeric_limits<double>::infinity();
    for (const auto& loop : loops) {
        forEachSide(loop, [&](const Vec2& a, const Vec2& b, double bulge) {
            const auto arc = bulgeToArc(a, b, bulge);
            const Vec2 p = arc ? arc->closestPoint(point) : LineSegment{a, b}.closestPoint(point);
            if (const double d = p.distanceTo(point); d < bestDistance) {
                bestDistance = d;
                best = p;
            }
        });
    }
    return best;
}

/// Direction of travel of a side at its start (or end).
Vec2 sideDirection(const Vec2& a, const Vec2& b, double bulge, bool atEnd) {
    const double half = 2.0 * std::atan(bulge); // half of the sweep
    return (b - a).normalized().rotated(Angle::fromRadians(atEnd ? half : -half));
}

/// False where arcs run smoothly into one another, as along an ellipse:
/// there is nothing there to grab.
bool isCorner(const Polyline& loop, std::size_t i) {
    constexpr double kSmooth = 0.035; // about two degrees
    const std::size_t n = loop.vertices.size();
    const auto& before = loop.vertices[(i + n - 1) % n];
    const auto& here = loop.vertices[i];
    const auto& after = loop.vertices[(i + 1) % n];
    const Vec2 in = sideDirection(before.position, here.position, before.bulge, true);
    const Vec2 out = sideDirection(here.position, after.position, here.bulge, false);
    return std::abs(in.cross(out)) > kSmooth || in.dot(out) < 0.0;
}

double dashPeriod(const HatchLine& line) noexcept {
    double period = 0.0;
    for (const double dash : line.dashes) {
        period += std::abs(dash);
    }
    return period;
}

HatchLine family(double degrees, Vec2 base, Vec2 offset, std::vector<double> dashes = {}) {
    return HatchLine{Angle::fromDegrees(degrees), base, offset, std::move(dashes)};
}

std::vector<HatchPattern> makePatterns() {
    return {
        {"ANSI31", "Steel and general: lines at 45°", {family(45, {}, {0, 3.175})}},
        {"ANSI32", "Structural steel", {family(45, {}, {0, 9.525}), family(45, {4.490128, 0}, {0, 9.525})}},
        {"ANSI33", "Bronze, brass, copper",
         {family(45, {}, {0, 6.35}), family(45, {4.490128, 0}, {0, 6.35}, {3.175, -1.5875})}},
        {"ANSI34", "Plastic, rubber",
         {family(45, {}, {0, 19.05}), family(45, {4.490128, 0}, {0, 19.05}), family(45, {8.980256, 0}, {0, 19.05}),
          family(45, {13.470384, 0}, {0, 19.05})}},
        {"ANSI35", "Fire brick",
         {family(45, {}, {0, 6.35}), family(45, {4.490128, 0}, {0, 6.35}, {7.9375, -1.5875, 0, -1.5875})}},
        {"ANSI36", "Marble, slate, glass", {family(45, {}, {5.55625, 3.175}, {7.9375, -1.5875, 0, -1.5875})}},
        {"ANSI37", "Lead, insulation: grid at 45°", {family(45, {}, {0, 3.175}), family(135, {}, {0, 3.175})}},
        {"ANSI38", "Aluminum", {family(45, {}, {0, 3.175}), family(135, {}, {6.35, 3.175}, {7.9375, -4.7625})}},
        {"LINE", "Horizontal lines", {family(0, {}, {0, 3.175})}},
        {"NET", "Straight grid", {family(0, {}, {0, 3.175}), family(90, {}, {0, 3.175})}},
        {"NET3", "Triangular net",
         {family(0, {}, {0, 3.175}), family(60, {}, {0, 3.175}), family(120, {}, {0, 3.175})}},
        {"DOTS", "Dots", {family(0, {}, {0.79375, 1.5875}, {0, -1.5875})}},
        {"BRICK", "Brick wall",
         {family(0, {}, {0, 6.35}), family(90, {}, {0, 12.7}, {6.35, -6.35}),
          family(90, {6.35, 0}, {0, 12.7}, {-6.35, 6.35})}},
        {"HONEY", "Honeycomb",
         {family(0, {}, {4.7625, 2.749631}, {3.175, -6.35}), family(120, {}, {4.7625, 2.749631}, {3.175, -6.35}),
          family(60, {}, {4.7625, 2.749631}, {-6.35, 3.175})}},
        {"EARTH", "Earth",
         {family(0, {}, {6.35, 6.35}, {6.35, -6.35}), family(0, {0, 2.38125}, {6.35, 6.35}, {6.35, -6.35}),
          family(0, {0, 4.7625}, {6.35, 6.35}, {6.35, -6.35}),
          family(90, {0.79375, 5.55625}, {6.35, 6.35}, {6.35, -6.35}),
          family(90, {3.175, 5.55625}, {6.35, 6.35}, {6.35, -6.35}),
          family(90, {5.55625, 5.55625}, {6.35, 6.35}, {6.35, -6.35})}},
        {"SOLID", "Solid fill", {}},
    };
}

const std::vector<HatchPattern>& standardPatterns() {
    static const std::vector<HatchPattern> patterns = makePatterns();
    return patterns;
}

struct Patterns {
    std::vector<HatchPattern> own{};
    std::vector<HatchPattern> all{standardPatterns()};
};

Patterns& patterns() {
    static Patterns kept;
    return kept;
}

const HatchPattern* findIn(const std::vector<HatchPattern>& patterns, std::string_view name) noexcept {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    const auto found = std::ranges::find_if(patterns, [&](const HatchPattern& p) {
        return std::ranges::equal(p.name, name, {}, lower, lower);
    });
    return found == patterns.end() ? nullptr : &*found;
}

} // namespace

const std::vector<HatchPattern>& hatchPatterns() {
    return patterns().all;
}

void setOwnHatchPatterns(std::vector<HatchPattern> own) {
    auto all = standardPatterns();
    for (const auto& pattern : own) {
        if (const auto* same = findIn(all, pattern.name)) {
            all[static_cast<std::size_t>(same - all.data())] = pattern;
        } else {
            all.push_back(pattern);
        }
    }
    patterns() = {std::move(own), std::move(all)};
}

const std::vector<HatchPattern>& ownHatchPatterns() noexcept {
    return patterns().own;
}

bool isStandardHatchPattern(std::string_view name) noexcept {
    return findIn(standardPatterns(), name) != nullptr;
}

const HatchPattern* findHatchPattern(std::string_view name) noexcept {
    return findIn(hatchPatterns(), name);
}

bool isInsideLoops(std::span<const Polyline> loops, const Vec2& point) {
    bool inside = false;
    for (const auto& rise : risesOf(loops, Angle{})) {
        if (rise.crosses(point.y) && rise.xAt(point.y) > point.x) {
            inside = !inside;
        }
    }
    return inside;
}

double signedArea(const Polyline& loop) noexcept {
    double area = 0.0;
    const Vec2 from = loop.vertices.empty() ? Vec2{} : loop.vertices.front().position; // keeps the digits far from 0,0
    forEachSide(loop, [&](const Vec2& a, const Vec2& b, double bulge) {
        area += (a - from).cross(b - from) / 2.0;
        if (const auto arc = bulgeToArc(a, b, bulge)) {
            const double sweep = 4.0 * std::atan(bulge);
            area += arc->radius * arc->radius * (sweep - std::sin(sweep)) / 2.0;
        }
    });
    return area;
}

bool Hatch::contains(const Vec2& point) const {
    return isInsideLoops(loops, point);
}

std::vector<bool> Hatch::holes() const {
    std::vector<BoundingBox> boxes;
    boxes.reserve(loops.size());
    for (const auto& loop : loops) {
        boxes.push_back(loop.boundingBox());
    }
    std::vector<bool> result(loops.size(), false);
    for (std::size_t i = 0; i < loops.size(); ++i) {
        for (std::size_t j = 0; j < loops.size(); ++j) {
            if (j != i && boxes[j].containsBox(boxes[i])
                && isInsideLoops(std::span{&loops[j], 1}, loops[i].vertices.front().position)) {
                result[i] = !result[i];
            }
        }
    }
    return result;
}

double Hatch::area() const {
    const auto hole = holes();
    double total = 0.0;
    for (std::size_t i = 0; i < loops.size(); ++i) {
        total += (hole[i] ? -1.0 : 1.0) * std::abs(signedArea(loops[i]));
    }
    return total;
}

std::optional<GradientFill> Hatch::gradientFill() const {
    if (!gradient) {
        return std::nullopt;
    }
    // The area in a frame turned with the gradient.
    const Angle back = Angle::fromRadians(-rotation.radians());
    BoundingBox box;
    for (auto loop : loops) {
        for (auto& v : loop.vertices) {
            v.position = v.position.rotated(back);
        }
        box.expandToInclude(loop.boundingBox());
    }
    if (!box.isValid()) {
        return std::nullopt;
    }
    const Vec2 middle = box.center();
    const Vec2 size = box.max - box.min;
    // Off centre: a quarter of the way to the upper left.
    const double shift = gradient->centered ? 0.0 : 0.25;
    const auto& [shape, first, second, centered] = *gradient;

    GradientFill fill;
    const auto around = [&](const Vec2& centre) {
        fill.radial = true;
        fill.from = centre + Vec2{-shift * size.x, shift * size.y};
        fill.stops = {{0.0, second}, {1.0, first}};
    };
    switch (shape) {
        case GradientShape::Linear:
        case GradientShape::Cylinder: {
            fill.from = {box.min.x, middle.y};
            fill.to = {box.max.x, middle.y};
            if (shape == GradientShape::Cylinder) {
                fill.stops = {{0.0, first}, {0.5 - shift, second}, {1.0, first}};
                break;
            }
            fill.stops = {{0.0, first}, {1.0, second}};
            if (!centered) {
                const auto half = [](std::uint8_t a, std::uint8_t b) { return static_cast<std::uint8_t>((a + b) / 2); };
                fill.stops.insert(
                    fill.stops.begin() + 1,
                    {0.5 - shift, {half(first.r, second.r), half(first.g, second.g), half(first.b, second.b)}}
                );
            }
            break;
        }
        case GradientShape::Spherical:
            around(middle);
            break;
        case GradientShape::Hemispherical:
            around({middle.x, box.min.y});
            break;
        case GradientShape::Curved:
            around(box.min);
            break;
    }
    if (fill.radial) {
        // Up to the farthest corner of the area.
        const Vec2 off{std::max(fill.from.x - box.min.x, box.max.x - fill.from.x),
                       std::max(fill.from.y - box.min.y, box.max.y - fill.from.y)};
        fill.to = fill.from + off;
    }
    fill.from = fill.from.rotated(rotation);
    fill.to = fill.to.rotated(rotation);
    return fill;
}

double Hatch::lineSpacing() const noexcept {
    double spacing = std::numeric_limits<double>::infinity();
    for (const auto& line : pattern.lines) {
        if (std::abs(line.offset.y) > kDefaultEps) {
            spacing = std::min(spacing, std::abs(line.offset.y) * scale);
        }
    }
    return spacing;
}

double Hatch::visibleSpacing() const noexcept {
    double spacing = std::numeric_limits<double>::infinity();
    for (const auto& line : pattern.lines) {
        const double apart = std::abs(line.offset.y);
        if (apart <= kDefaultEps) {
            continue;
        }
        double drawn = 1.0; // which part of the line
        if (const double period = dashPeriod(line); period > 0.0) {
            drawn = 0.0;
            for (const double dash : line.dashes) {
                drawn += dash < 0.0 ? 0.0 : std::max(dash, apart) / period; // a dot takes some room too
            }
        }
        if (drawn > 0.0) {
            spacing = std::min(spacing, apart / std::min(drawn, 1.0) * scale);
        }
    }
    return spacing;
}

std::optional<std::vector<LineSegment>> Hatch::patternLines(
    std::size_t limit,
    const std::optional<BoundingBox>& window
) const {
    std::vector<LineSegment> out;
    const double most = static_cast<double>(limit);
    for (const auto& line : pattern.lines) {
        // In a frame turned with the lines each of them has a constant y.
        const Angle angle = rotation + line.angle;
        const Vec2 base = (origin + (line.base * scale).rotated(rotation)).rotated(Angle::fromRadians(-angle.radians()));
        const Vec2 step = line.offset * scale;
        const bool single = std::abs(step.y) <= kDefaultEps * std::max(1.0, scale);
        const double period = dashPeriod(line) * scale;

        BoundingBox shown;
        if (window) {
            for (const Vec2 corner : {window->min, Vec2{window->max.x, window->min.y}, window->max,
                                      Vec2{window->min.x, window->max.y}}) {
                shown.expandToInclude(corner.rotated(Angle::fromRadians(-angle.radians())));
            }
        }

        struct Crossing {
            double line;
            double x;
        };
        std::vector<Crossing> crossings;
        for (const auto& rise : risesOf(loops, angle)) {
            double low = std::min(rise.from.y, rise.to.y);
            double high = std::max(rise.from.y, rise.to.y);
            if (window) {
                low = std::max(low, shown.min.y);
                high = std::min(high, shown.max.y);
            }
            if (low > high) {
                continue;
            }
            double first = 0.0;
            double last = 0.0;
            if (!single) {
                const double u = (low - base.y) / step.y;
                const double v = (high - base.y) / step.y;
                first = std::ceil(std::min(u, v) - 1e-9);
                last = std::floor(std::max(u, v) + 1e-9);
            }
            if (last - first > most) {
                return std::nullopt;
            }
            for (double k = first; k <= last; k += 1.0) {
                const double y = base.y + (single ? 0.0 : k * step.y);
                if (rise.crosses(y)) {
                    crossings.push_back(Crossing{k, rise.xAt(y)});
                }
            }
            if (crossings.size() > 4 * limit) {
                return std::nullopt;
            }
        }
        std::ranges::sort(crossings, [](const Crossing& a, const Crossing& b) {
            return a.line < b.line || (a.line == b.line && a.x < b.x);
        });

        const auto emit = [&](double y, double from, double to) {
            out.emplace_back(Vec2{from, y}.rotated(angle), Vec2{to, y}.rotated(angle));
        };
        for (std::size_t i = 0; i + 1 < crossings.size(); i += 2) {
            const double k = crossings[i].line;
            const double y = base.y + (single ? 0.0 : k * step.y);
            double from = crossings[i].x;
            double to = crossings[i + 1].x;
            if (window) {
                from = std::max(from, shown.min.x);
                to = std::min(to, shown.max.x);
            }
            if (to - from <= kDefaultEps) {
                continue;
            }
            if (period <= kDefaultEps) {
                emit(y, from, to);
            } else {
                const double start = base.x + k * step.x;
                const double firstPeriod = std::floor((from - start) / period);
                if ((to - from) / period * static_cast<double>(line.dashes.size()) > most) {
                    return std::nullopt;
                }
                for (double n = firstPeriod; start + n * period <= to; n += 1.0) {
                    double at = start + n * period;
                    for (const double dash : line.dashes) {
                        const double end = at + std::abs(dash) * scale;
                        if (dash >= 0.0 && at <= to && end >= from) {
                            emit(y, std::max(at, from), std::min(end, to));
                        }
                        at = end;
                    }
                }
            }
            if (out.size() > limit) {
                return std::nullopt;
            }
        }
    }
    return out;
}

std::vector<Vec2> Hatch::gripPoints() const {
    std::vector<Vec2> grips{boundingBox().center()};
    for (const auto& loop : loops) {
        for (std::size_t i = 0; i < loop.vertices.size(); ++i) {
            if (isCorner(loop, i)) {
                grips.push_back(loop.vertices[i].position);
            }
        }
    }
    return grips;
}

Hatch Hatch::withGripMoved(std::size_t grip, const Vec2& to) const {
    Hatch result = *this;
    if (grip == 0) {
        const Vec2 delta = to - boundingBox().center();
        result.origin += delta;
        for (auto& loop : result.loops) {
            for (auto& v : loop.vertices) {
                v.position += delta;
            }
        }
        return result;
    }
    std::size_t corner = 0;
    for (std::size_t k = 0; k < loops.size(); ++k) {
        for (std::size_t i = 0; i < loops[k].vertices.size(); ++i) {
            if (isCorner(loops[k], i) && ++corner == grip) {
                result.loops[k].vertices[i].position = to;
                return result;
            }
        }
    }
    return result;
}

BoundingBox Hatch::boundingBox() const noexcept {
    BoundingBox box;
    for (const auto& loop : loops) {
        box.expandToInclude(loop.boundingBox());
    }
    return box;
}

Vec2 Hatch::closestPoint(const Vec2& point) const noexcept {
    // Enough to hold the lines around the point; anything further away is
    // as well described by the edge of the hatch.
    constexpr std::size_t kLimit = 4096;
    if (!pattern.isSolid()) {
        const double reach = lineSpacing();
        if (std::isfinite(reach)) {
            const auto lines = patternLines(kLimit, BoundingBox{point, point}.inflated(reach));
            if (lines && !lines->empty()) {
                Vec2 best = lines->front().closestPoint(point);
                for (const auto& line : *lines) {
                    if (const Vec2 p = line.closestPoint(point); p.distanceTo(point) < best.distanceTo(point)) {
                        best = p;
                    }
                }
                return best;
            }
            if (lines) {
                return closestOnLoops(loops, point);
            }
        }
    }
    return contains(point) ? point : closestOnLoops(loops, point);
}

double Hatch::distanceToPoint(const Vec2& point) const noexcept {
    return closestPoint(point).distanceTo(point);
}

std::optional<Hatch> solidFill(const std::array<Vec2, 4>& corners) {
    // Around the area the fourth corner comes before the third.
    const auto& [a, b, d, c] = corners;
    Hatch out;
    out.pattern = *findHatchPattern("SOLID");
    const auto addLoop = [&](std::initializer_list<Vec2> points) {
        Polyline loop;
        loop.closed = true;
        for (const auto& point : points) {
            if (loop.vertices.empty()
                || (!areClose(loop.vertices.back().position, point) && !areClose(loop.vertices.front().position, point))) {
                loop.vertices.emplace_back(point);
            }
        }
        if (loop.vertices.size() > 2 && std::abs(signedArea(loop)) > kDefaultEps) {
            out.loops.push_back(std::move(loop));
        }
    };
    const auto crossing = [](const LineSegment& one, const LineSegment& other) -> std::optional<Vec2> {
        const bool meet = areClose(one.start, other.start) || areClose(one.start, other.end) || areClose(one.end, other.start)
            || areClose(one.end, other.end);
        const auto hits = meet ? std::vector<Vec2>{} : intersectSegments(one, other);
        return hits.size() == 1 ? std::optional{hits.front()} : std::nullopt;
    };
    if (const auto at = crossing({a, b}, {c, d})) {
        addLoop({a, *at, d});
        addLoop({b, c, *at});
    } else if (const auto other = crossing({b, c}, {d, a})) {
        addLoop({a, b, *other});
        addLoop({c, d, *other});
    } else {
        addLoop({a, b, c, d});
    }
    return out.loops.empty() ? std::nullopt : std::optional{std::move(out)};
}

} // namespace microcad::core::geometry
