#include <pongocad/core/model/MultilineEdit.hpp>

#include <pongocad/core/geometry/ConstructionLine.hpp>
#include <pongocad/core/geometry/PolylineOffset.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace pongocad::core::model {

using geometry::Vec2;

namespace {

constexpr double kEps = 1e-7;
constexpr double kEnd = std::numeric_limits<double>::infinity();

/// A cut with the end of the segment as a number.
struct Gap {
    double from{0.0};
    double to{0.0};
};

Gap gapOf(const MultilineCut& cut) {
    return {cut.from, cut.to.value_or(kEnd)};
}

MultilineCut cutOf(std::size_t segment, std::size_t element, const Gap& gap) {
    return {segment, element, gap.from, std::isinf(gap.to) ? std::nullopt : std::optional{gap.to}};
}

bool isOf(const MultilineCut& cut, std::size_t segment, std::size_t element) {
    return cut.segment == segment && cut.element == element;
}

/// One segment of a multiline, whose elements are cut by places along it.
struct Track {
    std::size_t index{0};
    Multiline::Segment segment{};

    [[nodiscard]] double startOf(const Multiline& line, std::size_t element) const {
        return segment.startSlant * line.offsetOf(element);
    }
    [[nodiscard]] double lengthOf(const Multiline& line, std::size_t element) const {
        return segment.length + (segment.endSlant - segment.startSlant) * line.offsetOf(element);
    }
};

/// Adds a gap between two places measured along the element.
void addGap(Multiline& line, const Track& track, std::size_t element, Gap gap) {
    gap.from = std::max(gap.from, 0.0);
    if (gap.to >= track.lengthOf(line, element) - kEps) {
        gap.to = kEnd;
    }
    if (gap.to - gap.from <= kEps) {
        return;
    }
    std::erase_if(line.cuts, [&](const MultilineCut& cut) {
        const auto old = gapOf(cut);
        if (!isOf(cut, track.index, element) || old.from > gap.to || old.to < gap.from) {
            return false;
        }
        gap = {std::min(gap.from, old.from), std::max(gap.to, old.to)};
        return true;
    });
    line.cuts.push_back(cutOf(track.index, element, gap));
}

/// The same with places measured along the segment.
void cutAlong(Multiline& line, const Track& track, std::size_t element, double a, double b) {
    const double start = track.startOf(line, element);
    addGap(line, track, element, {std::min(a, b) - start, std::max(a, b) - start});
}

void weld(Multiline& line, const Track& track, std::size_t element, const Gap& gap) {
    std::vector<MultilineCut> left;
    for (const auto& cut : line.cuts) {
        const auto old = gapOf(cut);
        if (!isOf(cut, track.index, element) || old.from >= gap.to || old.to <= gap.from) {
            left.push_back(cut);
            continue;
        }
        if (gap.from - old.from > kEps) {
            left.push_back(cutOf(track.index, element, {old.from, gap.from}));
        }
        if (old.to > gap.to + kEps && gap.to < track.lengthOf(line, element) - kEps) {
            left.push_back(cutOf(track.index, element, {gap.to, old.to}));
        }
    }
    line.cuts = std::move(left);
}

/// The place where a line beside `a` crosses one beside `b`, along `a`.
double crossingBeside(const Track& a, double offset, const Track& b, double otherOffset) {
    const auto normal = b.segment.normal();
    const double across = (a.segment.at(0.0, offset) - b.segment.origin).dot(normal);
    return (otherOffset - across) / a.segment.direction.dot(normal);
}

/// The same for element `e` of `a` and element `f` of `b`.
double crossing(const Multiline& a, const Track& at, std::size_t e, const Multiline& b, const Track& bt, std::size_t f) {
    return crossingBeside(at, a.offsetOf(e), bt, b.offsetOf(f));
}

bool areParallel(const Track& a, const Track& b) {
    return std::abs(a.segment.direction.cross(b.segment.direction)) < 1e-6;
}

/// Where the lines through the points of both cross, along `a`.
double middleCrossing(const Track& a, const Track& b) {
    return crossingBeside(a, 0.0, b, 0.0);
}

bool isWithin(const Track& track, double along) {
    return along >= -kEps && along <= track.segment.length + kEps;
}

std::vector<Track> tracksOf(const Multiline& line) {
    std::vector<Track> out;
    for (const auto& segment : line.segments()) {
        out.push_back({out.size(), segment});
    }
    return out;
}

/// The segment pointed at, its middle taken as the middle of the elements.
Track nearestTrack(const Multiline& line, const Vec2& point) {
    const auto order = line.fromLeft();
    const double middle = 0.5 * (line.offsetOf(order.front()) + line.offsetOf(order.back()));
    Track best;
    double nearest = kEnd;
    for (const auto& track : tracksOf(line)) {
        const auto& s = track.segment;
        const geometry::LineSegment axis{s.at(s.startSlant * middle, middle), s.at(s.length + s.endSlant * middle, middle)};
        if (const double distance = axis.distanceToPoint(point); distance < nearest) {
            nearest = distance;
            best = track;
        }
    }
    return best;
}

/// The elements of a line in pairs from the outside: its first and last one,
/// the next to them and so on. The middle one of an odd number is alone.
struct Ring {
    std::size_t a;
    std::size_t b;
};

std::vector<Ring> ringsOf(const std::vector<std::size_t>& order) {
    std::vector<Ring> out;
    for (std::size_t i = 0; 2 * i < order.size(); ++i) {
        out.push_back({order[i], order[order.size() - 1 - i]});
    }
    return out;
}

/// Cuts `element` of `line` between two elements of `other`.
void cutBetweenElements(
    Multiline& line, const Track& track, std::size_t element, const Multiline& other, const Track& otherTrack, const Ring& ring
) {
    cutAlong(
        line, track, element, crossing(line, track, element, other, otherTrack, ring.a),
        crossing(line, track, element, other, otherTrack, ring.b)
    );
}

struct Meeting {
    Track first;
    Track second;
};

std::optional<Meeting> nearestCross(const Multiline& first, const Vec2& firstAt, const Multiline& second, const Vec2& secondAt) {
    std::optional<Meeting> best;
    double nearest = kEnd;
    const auto others = tracksOf(second);
    for (const auto& a : tracksOf(first)) {
        for (const auto& b : others) {
            if (areParallel(a, b)) {
                continue;
            }
            const double along = middleCrossing(a, b);
            if (!isWithin(a, along) || !isWithin(b, middleCrossing(b, a))) {
                continue;
            }
            const auto at = a.segment.at(along, 0.0);
            if (const double distance = at.distanceTo(firstAt) + at.distanceTo(secondAt); distance < nearest) {
                nearest = distance;
                best = Meeting{a, b};
            }
        }
    }
    return best;
}

std::optional<JoinedMultilines> crossed(
    const Multiline& first, const Vec2& firstAt, const Multiline& second, const Vec2& secondAt, MultilineJoint joint
) {
    const auto meeting = nearestCross(first, firstAt, second, secondAt);
    if (!meeting) {
        return std::nullopt;
    }
    const auto& [a, b] = *meeting;
    JoinedMultilines out{first, second};
    const auto firstRings = ringsOf(first.fromLeft());
    const auto secondRings = ringsOf(second.fromLeft());
    if (joint == MultilineJoint::MergedCross) {
        for (std::size_t i = 0; i < std::min(firstRings.size(), secondRings.size()); ++i) {
            for (const auto e : {firstRings[i].a, firstRings[i].b}) {
                cutBetweenElements(out.first, a, e, second, b, secondRings[i]);
            }
            for (const auto e : {secondRings[i].a, secondRings[i].b}) {
                cutBetweenElements(out.second, b, e, first, a, firstRings[i]);
            }
        }
        return out;
    }
    for (std::size_t e = 0; e < first.style.elements.size(); ++e) {
        cutBetweenElements(out.first, a, e, second, b, secondRings.front());
    }
    if (joint == MultilineJoint::OpenCross) {
        for (const auto e : {secondRings.front().a, secondRings.front().b}) {
            cutBetweenElements(out.second, b, e, first, a, firstRings.front());
        }
    }
    return out;
}

/// `line` with one end moved to the places its elements end at, measured along
/// the segment; `before`: the part before them stays.
std::optional<Multiline> endedAt(const Multiline& line, const Track& track, bool before, std::span<const double> ends) {
    auto out = line;
    std::erase_if(out.cuts, [&](const MultilineCut& cut) { return before ? cut.segment > track.index : cut.segment < track.index; });
    // What an earlier joint took away at this end may be needed now.
    std::erase_if(out.cuts, [&](const MultilineCut& cut) {
        return cut.segment == track.index && (before ? !cut.to : cut.from <= kEps);
    });
    if (before) {
        const double last = std::ranges::max(ends);
        if (last <= kEps) {
            return std::nullopt;
        }
        out.points.resize(track.index + 1);
        out.points.push_back(track.segment.at(last, 0.0));
        out.endCap = false;
        for (std::size_t e = 0; e < ends.size(); ++e) {
            if (last - ends[e] > kEps) {
                out.cuts.push_back({track.index, e, std::max(0.0, ends[e] - track.startOf(line, e)), std::nullopt});
            }
        }
        return out;
    }
    const double first = std::ranges::min(ends);
    if (first >= track.segment.length - kEps) {
        return std::nullopt;
    }
    out.points.erase(out.points.begin(), out.points.begin() + static_cast<std::ptrdiff_t>(track.index));
    out.points.front() = track.segment.at(first, 0.0);
    out.startCap = false;
    for (auto& cut : out.cuts) {
        if (cut.segment == track.index) {
            const double shift = track.startOf(line, cut.element) - first;
            cut.from += shift;
            if (cut.to) {
                *cut.to += shift;
            }
        }
        cut.segment -= track.index;
    }
    for (std::size_t e = 0; e < ends.size(); ++e) {
        if (ends[e] - first > kEps) {
            out.cuts.push_back({0, e, 0.0, ends[e] - first});
        }
    }
    return out;
}

/// The elements of `line` from the side of `towards`.
std::vector<std::size_t> orderFrom(const Multiline& line, const Track& track, const Vec2& towards) {
    auto order = line.fromLeft();
    if (track.segment.normal().dot(towards) < 0.0) {
        std::ranges::reverse(order);
    }
    return order;
}

/// The way from the crossing to the part pointed at.
Vec2 wayTo(const Track& track, double crossingAt, const Vec2& point) {
    return track.segment.along(point) < crossingAt ? -track.segment.direction : track.segment.direction;
}

std::optional<JoinedMultilines> teed(
    const Multiline& first, const Track& a, const Vec2& firstAt, const Multiline& second, const Track& b, MultilineJoint joint
) {
    if (first.closed || !isWithin(b, middleCrossing(b, a))) {
        return std::nullopt;
    }
    const double at = middleCrossing(a, b);
    const auto way = wayTo(a, at, firstAt);
    const auto order = orderFrom(second, b, way); // from the near side
    const auto rings = ringsOf(first.fromLeft());
    const bool merged = joint == MultilineJoint::MergedTee;
    std::vector<double> ends(first.style.elements.size());
    for (std::size_t i = 0; i < rings.size(); ++i) {
        const auto stop = order[merged ? std::min(i, order.size() - 1) : 0];
        for (const auto e : {rings[i].a, rings[i].b}) {
            ends[e] = crossing(first, a, e, second, b, stop);
        }
    }
    auto ended = endedAt(first, a, way.dot(a.segment.direction) < 0.0, ends);
    if (!ended) {
        return std::nullopt;
    }
    JoinedMultilines out{std::move(*ended), second};
    if (joint != MultilineJoint::ClosedTee) {
        const std::size_t opened = merged ? std::min(rings.size(), order.size()) : 1;
        for (std::size_t i = 0; i < opened; ++i) {
            cutBetweenElements(out.second, b, order[i], first, a, rings[i]);
        }
    }
    return out;
}

/// Where the elements of `line` end in a corner with `other`; both orders are
/// from its inside.
std::vector<double> cornerEnds(
    const Multiline& line, const Track& track, const std::vector<std::size_t>& order,
    const Multiline& other, const Track& otherTrack, const std::vector<std::size_t>& otherOrder
) {
    const std::size_t last = order.size() - 1;
    std::vector<double> out(order.size());
    const auto meet = [&](std::size_t mine, std::size_t others) {
        out[order[mine]] = crossing(line, track, order[mine], other, otherTrack, otherOrder[others]);
    };
    meet(0, 0);
    meet(last, otherOrder.size() - 1);
    const auto inner = track.segment.at(out[order.front()], line.offsetOf(order.front()));
    const auto outer = track.segment.at(out[order.back()], line.offsetOf(order.back()));
    const Track diagonal{0, {inner, (outer - inner).normalized(), 0.0, 0.0, 0.0}};
    for (std::size_t i = 1; i < last; ++i) {
        if (order.size() == otherOrder.size() || inner.distanceTo(outer) <= kEps) {
            meet(i, std::min(i, otherOrder.size() - 1));
        } else { // it has no partner
            out[order[i]] = crossingBeside(track, line.offsetOf(order[i]), diagonal, 0.0);
        }
    }
    return out;
}

/// The ways lead from the corner along the parts that stay.
std::optional<JoinedMultilines> cornered(
    const Multiline& first, const Track& a, const Vec2& firstWay, const Multiline& second, const Track& b, const Vec2& secondWay
) {
    if (first.closed || second.closed) {
        return std::nullopt;
    }
    const auto firstOrder = orderFrom(first, a, secondWay); // from the inside of the corner
    const auto secondOrder = orderFrom(second, b, firstWay);
    const auto firstEnds = cornerEnds(first, a, firstOrder, second, b, secondOrder);
    const auto secondEnds = cornerEnds(second, b, secondOrder, first, a, firstOrder);
    auto one = endedAt(first, a, firstWay.dot(a.segment.direction) < 0.0, firstEnds);
    auto two = endedAt(second, b, secondWay.dot(b.segment.direction) < 0.0, secondEnds);
    if (!one || !two) {
        return std::nullopt;
    }
    return JoinedMultilines{std::move(*one), std::move(*two)};
}

/// Calls `change` for the parts of the elements between two places of the line.
template <typename Change>
void between(const Multiline& line, const Vec2& a, const Vec2& b, Change change) {
    auto first = nearestTrack(line, a);
    auto last = nearestTrack(line, b);
    double from = first.segment.along(a);
    double to = last.segment.along(b);
    if (std::pair{first.index, from} > std::pair{last.index, to}) {
        std::swap(first, last);
        std::swap(from, to);
    }
    for (const auto& track : tracksOf(line)) {
        if (track.index < first.index || track.index > last.index) {
            continue;
        }
        for (std::size_t e = 0; e < line.style.elements.size(); ++e) {
            const double start = track.startOf(line, e);
            change(track, e, Gap{track.index == first.index ? from - start : 0.0, track.index == last.index ? to - start : kEnd});
        }
    }
}

std::size_t nearestElement(const Multiline& line, const Vec2& point) {
    const auto track = nearestTrack(line, point);
    const double across = (point - track.segment.origin).dot(track.segment.normal());
    std::size_t best = 0;
    for (std::size_t e = 1; e < line.style.elements.size(); ++e) {
        if (std::abs(line.offsetOf(e) - across) < std::abs(line.offsetOf(best) - across)) {
            best = e;
        }
    }
    return best;
}

// --- Trimming and extending -------------------------------------------------

/// Where something crosses a segment. Another multiline has two sides; of
/// anything else both are the same. Everything is measured along the segment.
struct Stop {
    std::size_t track{0};
    double lower{0.0}; ///< on the middle of the elements
    double upper{0.0};
    std::vector<double> before{}; ///< where the elements of a part before it end
    std::vector<double> after{};  ///< where those of a part after it start
};

double middleOf(const Multiline& line) {
    const auto order = line.fromLeft();
    return 0.5 * (line.offsetOf(order.front()) + line.offsetOf(order.back()));
}

geometry::ConstructionLine carrierOf(const Track& track, double offset) {
    return {track.segment.at(0.0, offset), track.segment.direction};
}

double elementTip(const Multiline& line, const Track& track, bool atStart, std::size_t element) {
    const double start = track.startOf(line, element);
    for (const auto& cut : line.cuts) {
        if (isOf(cut, track.index, element) && (atStart ? cut.from <= kEps && cut.to.has_value() : !cut.to)) {
            return start + (atStart ? *cut.to : cut.from);
        }
    }
    return atStart ? start : start + track.lengthOf(line, element);
}

/// Where an open multiline starts or ends along its first or last segment: in
/// the middle, when its elements end in different places.
double tipOf(const Multiline& line, const Track& track, bool atStart) {
    const auto order = line.fromLeft();
    return 0.5 * (elementTip(line, track, atStart, order.front()) + elementTip(line, track, atStart, order.back()));
}

/// The nearest crossing to one on the middle; straight across where the edge
/// does not reach.
double alongNear(const Multiline& line, const Track& track, std::size_t element, const EntityGeometry& piece, const EntityGeometry& whole, double middle) {
    const auto carrier = carrierOf(track, line.offsetOf(element));
    const double most = 6.0 * line.width(); // of an edge at 10 degrees
    for (const auto* edge : {&piece, &whole}) {
        std::optional<double> best;
        for (const auto& hit : intersectGeometries(carrier, *edge)) {
            const double at = carrier.along(hit);
            if (std::abs(at - middle) <= most && (!best || std::abs(at - middle) < std::abs(*best - middle))) {
                best = at;
            }
        }
        if (best) {
            return *best;
        }
    }
    return middle;
}

void addStops(std::vector<Stop>& out, const Multiline& line, const Track& track, const Multiline& other) {
    const double middle = middleOf(line);
    const double otherMiddle = middleOf(other);
    const auto order = other.fromLeft();
    for (const auto& b : tracksOf(other)) {
        if (areParallel(track, b)) {
            continue;
        }
        const auto normal = b.segment.normal();
        const auto crossingAt = [&](double offset, std::size_t f) {
            return (other.offsetOf(f) - (track.segment.at(0.0, offset) - b.segment.origin).dot(normal)) / track.segment.direction.dot(normal);
        };
        auto near = order.front();
        auto far = order.back();
        if (crossingAt(middle, near) > crossingAt(middle, far)) {
            std::swap(near, far);
        }
        Stop stop{track.index, crossingAt(middle, near), crossingAt(middle, far), {}, {}};
        const double across = b.segment.along(track.segment.at(0.5 * (stop.lower + stop.upper), middle));
        if (across < b.segment.startSlant * otherMiddle - kEps || across > b.segment.length + b.segment.endSlant * otherMiddle + kEps) {
            continue;
        }
        for (std::size_t e = 0; e < line.style.elements.size(); ++e) {
            stop.before.push_back(crossingAt(line.offsetOf(e), near));
            stop.after.push_back(crossingAt(line.offsetOf(e), far));
        }
        out.push_back(std::move(stop));
    }
}

void addStops(std::vector<Stop>& out, const Multiline& line, const Track& track, const EntityGeometry& edge) {
    if (const auto* other = std::get_if<Multiline>(&edge)) {
        if (other->isValid()) {
            addStops(out, line, track, *other);
        }
        return;
    }
    const auto axis = carrierOf(track, middleOf(line));
    if (intersectGeometries(axis, edge).empty()) {
        return;
    }
    // Sides one by one: that of the next one may be nearer at another element.
    auto pieces = explodeGeometry(edge);
    if (pieces.empty()) {
        pieces.push_back(edge);
    }
    for (const auto& piece : pieces) {
        for (const auto& hit : intersectGeometries(axis, piece)) {
            const double at = axis.along(hit);
            Stop stop{track.index, at, at, {}, {}};
            for (std::size_t e = 0; e < line.style.elements.size(); ++e) {
                stop.before.push_back(alongNear(line, track, e, piece, edge, at));
            }
            stop.after = stop.before;
            out.push_back(std::move(stop));
        }
    }
}

/// Those on the line itself, in order.
std::vector<Stop> stopsOn(const Multiline& line, std::span<const EntityGeometry> edges) {
    std::vector<Stop> out;
    const double middle = middleOf(line);
    const auto tracks = tracksOf(line);
    for (const auto& track : tracks) {
        const auto& s = track.segment;
        const bool starts = !line.closed && track.index == 0;
        const bool ends = !line.closed && track.index + 1 == tracks.size();
        // An edge that touches an end cuts nothing.
        const double from = starts ? tipOf(line, track, true) + kEps : s.startSlant * middle - kEps;
        const double to = ends ? tipOf(line, track, false) - kEps : s.length + s.endSlant * middle + kEps;
        std::vector<Stop> here;
        for (const auto& edge : edges) {
            addStops(here, line, track, edge);
        }
        std::erase_if(here, [&](const Stop& stop) {
            const double at = 0.5 * (stop.lower + stop.upper);
            return at <= from || at >= to;
        });
        std::ranges::sort(here, {}, [](const Stop& stop) { return stop.lower + stop.upper; });
        std::ranges::move(here, std::back_inserter(out));
    }
    return out;
}

/// endedAt() for a line that gets shorter: what is missing at the end stays so.
std::optional<Multiline> shortenedTo(const Multiline& line, const Track& track, bool before, std::vector<double> ends) {
    auto out = line;
    for (std::size_t e = 0; e < ends.size(); ++e) {
        const double start = track.startOf(line, e);
        const double end = start + track.lengthOf(line, e);
        ends[e] = std::clamp(ends[e], std::min(start, end), std::max(start, end));
        for (const auto& cut : line.cuts) {
            if (!isOf(cut, track.index, e)) {
                continue;
            }
            if (before && !cut.to) {
                ends[e] = std::min(ends[e], start + cut.from);
            } else if (!before && cut.from <= kEps) {
                ends[e] = std::max(ends[e], cut.to ? start + *cut.to : end);
            }
        }
        std::erase_if(out.cuts, [&](const MultilineCut& cut) {
            return isOf(cut, track.index, e) && cut.to && (before ? start + cut.from >= ends[e] - kEps : start + *cut.to <= ends[e] + kEps);
        });
    }
    auto ended = endedAt(out, track, before, ends);
    if (ended) {
        for (auto& cut : ended->cuts) {
            cut.from = std::max(cut.from, 0.0);
        }
    }
    return ended;
}

/// A closed line opened at the segment `first`, which it then has at both ends.
Multiline openedAt(const Multiline& line, std::size_t first) {
    const std::size_t n = line.points.size();
    const auto track = tracksOf(line)[first];
    auto out = line;
    out.closed = false;
    out.startCap = false;
    out.endCap = false;
    out.points.clear();
    for (std::size_t i = 0; i < n + 2; ++i) {
        out.points.push_back(line.points[(first + i) % n]);
    }
    out.cuts.clear();
    for (auto cut : line.cuts) {
        const bool twice = cut.segment == first;
        cut.segment = twice ? n : (cut.segment + n - first) % n;
        out.cuts.push_back(cut);
        if (twice) { // the first one starts straight across
            const double start = track.startOf(line, cut.element);
            cut.segment = 0;
            cut.from = cut.from <= kEps ? 0.0 : std::max(cut.from + start, 0.0);
            if (cut.to) {
                *cut.to = std::max(*cut.to + start, 0.0);
            }
            out.cuts.push_back(cut);
        }
    }
    return out;
}

std::unexpected<EditError> fail(const char* message) {
    return std::unexpected{EditError{message}};
}

/// `line` bent at `from`, with a new segment up to `to` in place of what was
/// there. Both points are on the middle of the elements.
std::optional<Multiline> bentAt(const Multiline& line, const Track& track, bool before, const Vec2& from, const Vec2& to) {
    const auto direction = (before ? to - from : from - to).normalized();
    const auto aside = direction.perpCcw() * -middleOf(line); // to the line through the points
    const Track bridge{0, {from + aside, direction, from.distanceTo(to), 0.0, 0.0}};
    const std::vector<double> ends(line.style.elements.size(), middleCrossing(track, bridge));
    auto out = endedAt(line, track, before, ends);
    if (!out) {
        return std::nullopt;
    }
    if (before) {
        out->points.push_back(to + aside);
        return out;
    }
    out->points.insert(out->points.begin(), to + aside);
    const auto next = tracksOf(*out)[1];
    for (auto& cut : out->cuts) {
        if (cut.segment == 0) { // its elements start on the slant now
            const double shift = next.startOf(*out, cut.element);
            cut.from = std::max(cut.from - shift, 0.0);
            if (cut.to) {
                *cut.to -= shift;
            }
        }
        ++cut.segment;
    }
    std::erase_if(out->cuts, [](const MultilineCut& cut) { return cut.to && *cut.to - cut.from <= kEps; });
    return out;
}

/// Whether there is room for every element in the segment.
bool hasAllElements(const Multiline& line, std::size_t segment) {
    const auto track = tracksOf(line)[segment];
    for (std::size_t e = 0; e < line.style.elements.size(); ++e) {
        if (elementTip(line, track, false, e) - elementTip(line, track, true, e) <= kEps) {
            return false;
        }
    }
    return true;
}

/// A place on the middle of the elements, along one of the segments.
struct Place {
    std::size_t track{0};
    double along{0.0};

    [[nodiscard]] auto operator<=>(const Place&) const noexcept = default;
};

/// What is left of a closed line from one place on to another. Its elements
/// start at `starts` and end at `ends`, measured along the segments.
std::optional<Multiline> openPart(
    const Multiline& line, const Place& from, std::span<const double> starts, const Place& to, std::span<const double> ends
) {
    const auto open = openedAt(line, from.track);
    const std::size_t n = line.points.size();
    const std::size_t last = to.track != from.track ? (to.track + n - from.track) % n : to.along > from.along ? 0 : n;
    const auto part = shortenedTo(open, tracksOf(open)[last], true, {ends.begin(), ends.end()});
    return part ? shortenedTo(*part, tracksOf(*part).front(), false, {starts.begin(), starts.end()}) : std::nullopt;
}

/// The middle of the elements in one segment.
struct Stretch {
    double from{0.0};
    double to{0.0};
};

std::vector<Stretch> middleOfTracks(const Multiline& line, const std::vector<Track>& tracks) {
    const double middle = middleOf(line);
    std::vector<Stretch> out;
    for (const auto& track : tracks) {
        const auto& s = track.segment;
        out.push_back({s.startSlant * middle, s.length + s.endSlant * middle});
    }
    if (!line.closed) {
        out.front().from = tipOf(line, tracks.front(), true);
        out.back().to = tipOf(line, tracks.back(), false);
    }
    return out;
}

Place placeNear(const Multiline& line, const std::vector<Stretch>& stretches, const Vec2& point) {
    const auto track = nearestTrack(line, point);
    const auto& [from, to] = stretches[track.index];
    return {track.index, std::clamp(track.segment.along(point), from, std::max(from, to))};
}

double lengthOf(const std::vector<Stretch>& stretches) {
    double sum = 0.0;
    for (const auto& [from, to] : stretches) {
        sum += std::max(to - from, 0.0);
    }
    return sum;
}

bool isNearStart(const Multiline& line, const std::vector<Track>& tracks, const Vec2& pick) {
    const auto stretches = middleOfTracks(line, tracks);
    const auto at = placeNear(line, stretches, pick);
    return lengthOf({stretches.begin(), stretches.begin() + static_cast<std::ptrdiff_t>(at.track)}) + at.along - stretches[at.track].from
        < 0.5 * lengthOf(stretches);
}

constexpr const char* kNoLength = "The object would have no length left.";
constexpr const char* kNoEnd = "A closed object has no end to move.";
constexpr const char* kNotLengthened = "The length of this object cannot be changed.";

/// One end moved along the line, or beyond it.
std::expected<Multiline, EditError> withTipAt(const Multiline& line, const std::vector<Track>& tracks, bool atStart, const Place& to) {
    const auto& old = atStart ? tracks.front() : tracks.back();
    const auto& track = tracks[to.track];
    const double tip = tipOf(line, old, atStart);
    const bool hasCap = atStart ? line.startCap : line.endCap;
    const double slant = atStart ? old.segment.startSlant : old.segment.endSlant;
    std::vector<double> ends;
    for (std::size_t e = 0; e < line.style.elements.size(); ++e) {
        // A cap brings its own slant.
        ends.push_back(to.along + (hasCap ? -slant * middleOf(line) : elementTip(line, old, atStart, e) - tip));
    }
    const bool grows = track.index == old.index && (atStart ? to.along < tip : to.along > tip);
    auto moved = grows ? endedAt(line, track, !atStart, ends) : shortenedTo(line, track, !atStart, ends);
    if (!moved) {
        return fail(kNoLength);
    }
    (atStart ? moved->startCap : moved->endCap) = hasCap;
    if (atStart && hasCap) {
        for (auto& cut : moved->cuts) {
            if (cut.segment == 0) {
                const double shift = slant * line.offsetOf(cut.element);
                cut.from = cut.from <= kEps ? 0.0 : std::max(cut.from - shift, 0.0);
                if (cut.to) {
                    *cut.to = std::max(*cut.to - shift, 0.0);
                }
            }
        }
    }
    return std::move(*moved);
}

} // namespace

std::expected<std::vector<Multiline>, EditError> trimmed(
    const Multiline& line, std::span<const EntityGeometry> cutters, const Vec2& pick
) {
    if (!line.isValid()) {
        return fail("This object cannot be trimmed.");
    }
    const auto stops = stopsOn(line, cutters);
    const auto picked = nearestTrack(line, pick);
    const std::pair at{picked.index, picked.segment.along(pick)};
    const Stop* low = nullptr;
    const Stop* high = nullptr;
    for (const auto& stop : stops) { // inside another multiline both are the same
        if (std::pair{stop.track, stop.lower} < at) {
            low = &stop;
        }
        if (high == nullptr && std::pair{stop.track, stop.upper} > at) {
            high = &stop;
        }
    }
    const auto tracks = tracksOf(line);
    std::vector<Multiline> left;
    if (!line.closed) {
        if (low != nullptr) {
            if (auto part = shortenedTo(line, tracks[low->track], true, low->before)) {
                left.push_back(std::move(*part));
            }
        }
        if (high != nullptr) {
            if (auto part = shortenedTo(line, tracks[high->track], false, high->after)) {
                left.push_back(std::move(*part));
            }
        }
        if (left.empty()) {
            return fail("This part is not between cutting edges.");
        }
        return left;
    }
    const bool inside = low != nullptr && low == high;
    if (stops.empty() || (stops.size() == 1 && !inside)) {
        return fail("A closed object must be cut in at least two places.");
    }
    low = low != nullptr ? low : &stops.back();
    high = high != nullptr ? high : &stops.front();
    auto part = openPart(line, {high->track, high->upper}, high->after, {low->track, low->lower}, low->before);
    if (!part) {
        return fail("This part is not between cutting edges.");
    }
    left.push_back(std::move(*part));
    return left;
}

std::expected<Multiline, EditError> extended(const Multiline& line, std::span<const EntityGeometry> boundaries, const Vec2& pick) {
    if (!line.isValid()) {
        return fail("This object cannot be extended.");
    }
    if (line.closed) {
        return fail("A closed object cannot be extended.");
    }
    const auto tracks = tracksOf(line);
    const bool atStart = isNearStart(line, tracks, pick);
    const auto& track = atStart ? tracks.front() : tracks.back();
    const double tip = tipOf(line, track, atStart);
    std::vector<Stop> stops;
    for (const auto& edge : boundaries) {
        addStops(stops, line, track, edge);
    }
    const auto ahead = [&](const Stop& stop) { return atStart ? tip - stop.upper : stop.lower - tip; };
    std::erase_if(stops, [&](const Stop& stop) { return ahead(stop) <= kEps; });
    if (stops.empty()) {
        return fail("There is no edge to extend to in this direction.");
    }
    const auto nearest = std::ranges::min_element(stops, {}, ahead);
    auto longer = endedAt(line, track, !atStart, atStart ? nearest->after : nearest->before);
    if (!longer) {
        return fail("The object could not be extended.");
    }
    return std::move(*longer);
}

double middleLength(const Multiline& line) {
    return line.isValid() ? lengthOf(middleOfTracks(line, tracksOf(line))) : 0.0;
}

std::expected<Multiline, EditError> withMiddleLength(const Multiline& line, double length, const Vec2& pick) {
    if (!line.isValid()) {
        return fail(kNotLengthened);
    }
    if (line.closed) {
        return fail(kNoEnd);
    }
    if (length <= kEps) {
        return fail(kNoLength);
    }
    const auto tracks = tracksOf(line);
    const auto stretches = middleOfTracks(line, tracks);
    const bool atStart = isNearStart(line, tracks, pick);
    const std::size_t n = tracks.size();
    double left = length;
    for (std::size_t i = 0; i < n; ++i) { // from the end that stays
        const std::size_t at = atStart ? n - 1 - i : i;
        const auto& [from, to] = stretches[at];
        if (left <= to - from || i + 1 == n) {
            return withTipAt(line, tracks, atStart, {at, atStart ? to - left : from + left});
        }
        left -= std::max(to - from, 0.0);
    }
    return fail(kNoLength);
}

std::expected<Multiline, EditError> withMiddleEndAt(const Multiline& line, const Vec2& point, const Vec2& pick) {
    if (!line.isValid()) {
        return fail(kNotLengthened);
    }
    if (line.closed) {
        return fail(kNoEnd);
    }
    const auto tracks = tracksOf(line);
    const auto stretches = middleOfTracks(line, tracks);
    const bool atStart = isNearStart(line, tracks, pick);
    const auto& old = atStart ? tracks.front() : tracks.back();
    const double along = old.segment.along(point);
    const bool beyond = atStart ? along < stretches.front().from : along > stretches.back().to;
    const auto to = beyond ? Place{old.index, along} : placeNear(line, stretches, point);
    const Place other = atStart ? Place{tracks.size() - 1, stretches.back().to} : Place{0, stretches.front().from};
    if (to.track == other.track && std::abs(to.along - other.along) <= kEps) {
        return fail(kNoLength);
    }
    return withTipAt(line, tracks, atStart, to);
}

std::expected<std::vector<Multiline>, EditError> broken(const Multiline& line, const Vec2& first, const Vec2& second) {
    if (!line.isValid()) {
        return fail("This object cannot be broken.");
    }
    const auto tracks = tracksOf(line);
    const auto stretches = middleOfTracks(line, tracks);
    auto low = placeNear(line, stretches, first);
    auto high = placeNear(line, stretches, second);
    const bool samePoint = low.track == high.track && std::abs(low.along - high.along) <= kEps;
    const auto across = [&](const Place& at) { return std::vector<double>(line.style.elements.size(), at.along); };
    std::vector<Multiline> left;
    if (line.closed) {
        if (samePoint) {
            return fail("A closed object cannot be broken at one point.");
        }
        if (auto part = openPart(line, high, across(high), low, across(low))) {
            left.push_back(std::move(*part));
        }
    } else {
        if (high < low) {
            std::swap(low, high);
        }
        const bool atStart = low.track == 0 && low.along <= stretches.front().from + kEps;
        const bool atEnd = high.track + 1 == tracks.size() && high.along >= stretches.back().to - kEps;
        if (samePoint && (atStart || atEnd)) {
            return fail("The break point is at the end of the object.");
        }
        if (!atStart) {
            if (auto part = shortenedTo(line, tracks[low.track], true, across(low))) {
                left.push_back(std::move(*part));
            }
        }
        if (!atEnd) {
            if (auto part = shortenedTo(line, tracks[high.track], false, across(high))) {
                left.push_back(std::move(*part));
            }
        }
    }
    if (left.empty()) {
        return fail("The break would remove the whole object.");
    }
    return left;
}

std::vector<Multiline> offsetMultiline(const Multiline& line, double distance, const Vec2& sidePoint) {
    std::vector<Multiline> out;
    if (!line.isValid()) {
        return out;
    }
    const auto picked = nearestTrack(line, sidePoint);
    const bool left = (sidePoint - picked.segment.origin).dot(picked.segment.normal()) >= middleOf(line);
    const double by = left ? std::abs(distance) : -std::abs(distance);
    const auto segments = line.segments();
    // The ends move straight across, whatever the angle of the caps.
    const auto startSlant = [&](std::size_t i) { return !line.closed && i == 0 ? 0.0 : segments[i].startSlant; };
    const auto endSlant = [&](std::size_t i) { return !line.closed && i + 1 == segments.size() ? 0.0 : segments[i].endSlant; };
    auto moved = line;
    moved.points.clear();
    bool whole = true;
    for (std::size_t i = 0; i < segments.size(); ++i) {
        const auto& s = segments[i];
        moved.points.push_back(s.at(startSlant(i) * by, by));
        whole = whole && s.length + (endSlant(i) - startSlant(i)) * by > kEps;
    }
    if (!line.closed) {
        moved.points.push_back(segments.back().at(segments.back().length, by));
    }
    if (whole) {
        for (auto& cut : moved.cuts) {
            const double shift = startSlant(cut.segment) * by;
            cut.from = cut.from <= kEps ? 0.0 : std::max(cut.from - shift, 0.0);
            if (cut.to) {
                *cut.to = std::max(*cut.to - shift, 0.0);
            }
        }
        std::erase_if(moved.cuts, [](const MultilineCut& cut) { return cut.to && *cut.to - cut.from <= kEps; });
        out.push_back(std::move(moved));
        return out;
    }
    geometry::Polyline path;
    path.closed = line.closed;
    for (const auto& point : line.points) {
        path.vertices.emplace_back(point);
    }
    const auto beside = picked.segment.at(0.5 * picked.segment.length, (left ? 1e-3 : -1e-3) * picked.segment.length);
    for (const auto& part : geometry::offsetPolyline(path, std::abs(distance), beside)) {
        auto next = line;
        next.cuts.clear();
        next.closed = part.closed;
        next.points.clear();
        for (const auto& vertex : part.vertices) {
            next.points.push_back(vertex.position);
        }
        out.push_back(std::move(next));
    }
    return out;
}

std::optional<JoinedMultilines> joined(
    const Multiline& first, const Vec2& firstAt, const Multiline& second, const Vec2& secondAt, MultilineJoint joint
) {
    if (!first.isValid() || !second.isValid()) {
        return std::nullopt;
    }
    if (isCross(joint)) {
        return crossed(first, firstAt, second, secondAt, joint);
    }
    const auto a = nearestTrack(first, firstAt);
    const auto b = nearestTrack(second, secondAt);
    if (areParallel(a, b)) {
        return std::nullopt;
    }
    if (joint != MultilineJoint::Corner) {
        return teed(first, a, firstAt, second, b, joint);
    }
    return cornered(first, a, wayTo(a, middleCrossing(a, b), firstAt), second, b, wayTo(b, middleCrossing(b, a), secondAt));
}

std::expected<JoinedMultilines, EditError> chamfered(
    const Multiline& first, const Vec2& firstAt, const Multiline& second, const Vec2& secondAt, double firstDistance, double secondDistance
) {
    constexpr const char* kNoCorner = "No corner can be made here: the objects are parallel or the multiline is closed.";
    constexpr const char* kTooLong = "The chamfer is longer than the line.";
    if (firstDistance < 0.0 || secondDistance < 0.0) {
        return fail("The chamfer distance cannot be negative.");
    }
    if (firstDistance <= kEps || secondDistance <= kEps) {
        auto both = joined(first, firstAt, second, secondAt, MultilineJoint::Corner);
        return both ? std::expected<JoinedMultilines, EditError>{std::move(*both)} : fail(kNoCorner);
    }
    if (!first.isValid() || !second.isValid() || first.closed || second.closed) {
        return fail(kNoCorner);
    }
    const auto a = nearestTrack(first, firstAt);
    const auto b = nearestTrack(second, secondAt);
    if (areParallel(a, b)) {
        return fail(kNoCorner);
    }
    const double middle = middleOf(first);
    const double firstCorner = crossingBeside(a, middle, b, middleOf(second));
    const auto corner = a.segment.at(firstCorner, middle);
    const auto firstWay = wayTo(a, firstCorner, firstAt);
    const auto secondWay = wayTo(b, b.segment.along(corner), secondAt);
    const bool before = firstWay.dot(a.segment.direction) < 0.0;
    const auto bent = bentAt(first, a, before, corner + firstWay * firstDistance, corner + secondWay * secondDistance);
    if (!bent) {
        return fail(kTooLong);
    }
    const std::size_t slanted = before ? a.index + 1 : 0;
    const auto bridge = tracksOf(*bent)[slanted];
    auto out = cornered(*bent, bridge, before ? -bridge.segment.direction : bridge.segment.direction, second, b, secondWay);
    if (!out || !hasAllElements(out->first, before ? a.index : 1)
        || !hasAllElements(out->second, secondWay.dot(b.segment.direction) < 0.0 ? b.index : 0)) {
        return fail(kTooLong);
    }
    if (!hasAllElements(out->first, slanted)) {
        return fail("The chamfer is too small for the width of the multiline.");
    }
    return std::move(*out);
}

Multiline cutBetween(const Multiline& line, const Vec2& a, const Vec2& b, bool everyElement) {
    auto out = line;
    if (line.isValid()) {
        const auto only = nearestElement(line, a);
        between(line, a, b, [&](const Track& track, std::size_t e, const Gap& gap) {
            if (everyElement || e == only) {
                addGap(out, track, e, gap);
            }
        });
    }
    return out;
}

Multiline weldedBetween(const Multiline& line, const Vec2& a, const Vec2& b) {
    auto out = line;
    if (line.isValid()) {
        between(line, a, b, [&](const Track& track, std::size_t e, const Gap& gap) { weld(out, track, e, gap); });
    }
    return out;
}

std::optional<Multiline> withVertexAt(const Multiline& line, const Vec2& point) {
    if (!line.isValid()) {
        return std::nullopt;
    }
    const auto track = nearestTrack(line, point);
    const double along = track.segment.along(point);
    if (along <= kEps || along >= track.segment.length - kEps) {
        return std::nullopt;
    }
    auto out = line;
    out.points.insert(out.points.begin() + static_cast<std::ptrdiff_t>(track.index) + 1, track.segment.at(along, 0.0));
    out.cuts.clear();
    for (const auto& cut : line.cuts) {
        if (cut.segment != track.index) {
            out.cuts.push_back(cut);
            out.cuts.back().segment += cut.segment > track.index ? 1U : 0U;
            continue;
        }
        const auto gap = gapOf(cut);
        const double split = along - track.startOf(line, cut.element);
        if (gap.from < split - kEps) {
            out.cuts.push_back(cutOf(track.index, cut.element, {gap.from, gap.to >= split - kEps ? kEnd : gap.to}));
        }
        if (gap.to > split + kEps) {
            out.cuts.push_back(cutOf(track.index + 1, cut.element, {std::max(gap.from - split, 0.0), gap.to - split}));
        }
    }
    return out;
}

std::optional<Multiline> withoutVertexAt(const Multiline& line, const Vec2& point) {
    if (line.points.size() <= (line.closed ? 3U : 2U)) {
        return std::nullopt;
    }
    const auto nearest = std::ranges::min_element(line.points, {}, [&](const Vec2& p) { return p.distanceTo(point); });
    const auto gone = static_cast<std::size_t>(nearest - line.points.begin());
    auto out = line;
    out.points.erase(out.points.begin() + static_cast<std::ptrdiff_t>(gone));
    // The segments beside it become one other: their cuts go.
    const std::size_t before = gone > 0 ? gone - 1 : line.closed ? line.points.size() - 1 : gone;
    std::erase_if(out.cuts, [&](const MultilineCut& cut) { return cut.segment == gone || cut.segment == before; });
    for (auto& cut : out.cuts) {
        cut.segment -= cut.segment > gone ? 1U : 0U;
    }
    return out;
}

} // namespace pongocad::core::model
