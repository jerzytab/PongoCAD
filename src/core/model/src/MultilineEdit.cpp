#include <microcad/core/model/MultilineEdit.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace microcad::core::model {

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

/// The place where element `e` of `a` crosses element `f` of `b`, along `a`.
double crossing(const Multiline& a, const Track& at, std::size_t e, const Multiline& b, const Track& bt, std::size_t f) {
    const auto normal = bt.segment.normal();
    const double across = (at.segment.at(0.0, a.offsetOf(e)) - bt.segment.origin).dot(normal);
    return (b.offsetOf(f) - across) / at.segment.direction.dot(normal);
}

bool areParallel(const Track& a, const Track& b) {
    return std::abs(a.segment.direction.cross(b.segment.direction)) < 1e-6;
}

/// Where the lines through the points of both cross, along `a`.
double middleCrossing(const Track& a, const Track& b) {
    const auto normal = b.segment.normal();
    return (b.segment.origin - a.segment.origin).dot(normal) / a.segment.direction.dot(normal);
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

std::optional<JoinedMultilines> cornered(
    const Multiline& first, const Track& a, const Vec2& firstAt, const Multiline& second, const Track& b, const Vec2& secondAt
) {
    if (first.closed || second.closed) {
        return std::nullopt;
    }
    const auto firstWay = wayTo(a, middleCrossing(a, b), firstAt);
    const auto secondWay = wayTo(b, middleCrossing(b, a), secondAt);
    const auto firstOrder = orderFrom(first, a, secondWay); // from the inside of the corner
    const auto secondOrder = orderFrom(second, b, firstWay);
    std::vector<double> firstEnds(firstOrder.size());
    std::vector<double> secondEnds(secondOrder.size());
    const auto other = [](const auto& order, std::size_t i) { return order[std::min(i, order.size() - 1)]; };
    for (std::size_t i = 0; i < firstOrder.size(); ++i) {
        firstEnds[firstOrder[i]] = crossing(first, a, firstOrder[i], second, b, other(secondOrder, i));
    }
    for (std::size_t i = 0; i < secondOrder.size(); ++i) {
        secondEnds[secondOrder[i]] = crossing(second, b, secondOrder[i], first, a, other(firstOrder, i));
    }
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

} // namespace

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
    return joint == MultilineJoint::Corner ? cornered(first, a, firstAt, second, b, secondAt) : teed(first, a, firstAt, second, b, joint);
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

} // namespace microcad::core::model
