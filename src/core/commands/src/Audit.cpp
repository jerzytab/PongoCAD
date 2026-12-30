#include <pongocad/core/commands/Audit.hpp>

#include <pongocad/core/geometry/Intersections.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/index/SpatialIndex.hpp>
#include <pongocad/core/model/PolylineEdit.hpp>
#include <pongocad/core/model/Units.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <numeric>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>

namespace pongocad::core::commands {

namespace {

namespace geo = geometry;

bool isBlank(const geo::Text& text) {
    return !text.attribute && std::string_view{text.content}.find_first_not_of(" \t\r\n") == std::string_view::npos;
}

bool isFinite(const geo::BoundingBox& box) {
    return std::isfinite(box.min.x) && std::isfinite(box.min.y) && std::isfinite(box.max.x) && std::isfinite(box.max.y);
}

bool isEmpty(const model::EntityGeometry& geometry) {
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        return !isFinite(line->boundingBox()) || geo::areClose(line->start, line->end);
    }
    if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        return !isFinite(circle->boundingBox()) || circle->radius <= geo::kDefaultEps;
    }
    if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        return !isFinite(arc->boundingBox()) || arc->radius <= geo::kDefaultEps;
    }
    if (const auto* polyline = std::get_if<geo::Polyline>(&geometry)) {
        return polyline->vertices.empty() || !isFinite(polyline->boundingBox())
            || std::ranges::all_of(polyline->vertices, [&](const geo::PolylineVertex& vertex) {
                   return geo::areClose(vertex.position, polyline->vertices.front().position);
               });
    }
    if (const auto* text = std::get_if<geo::Text>(&geometry)) {
        return isBlank(*text);
    }
    return false;
}

/// Equal only for the same shape; empty for objects that are not compared.
std::vector<double> shapeOf(const model::EntityGeometry& geometry) {
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        auto from = std::pair{line->start.x, line->start.y};
        auto to = std::pair{line->end.x, line->end.y};
        if (to < from) {
            std::swap(from, to); // drawn the other way it looks the same
        }
        return {from.first, from.second, to.first, to.second};
    }
    if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        return {circle->center.x, circle->center.y, circle->radius};
    }
    if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        return {arc->center.x, arc->center.y, arc->radius, arc->startAngle.radians(), arc->endAngle.radians()};
    }
    if (const auto* point = std::get_if<geo::Point>(&geometry)) {
        return {point->position.x, point->position.y};
    }
    if (const auto* polyline = std::get_if<geo::Polyline>(&geometry)) {
        std::vector<double> out{polyline->closed ? 1.0 : 0.0};
        for (const auto& vertex : polyline->vertices) {
            out.insert(out.end(), {vertex.position.x, vertex.position.y, vertex.bulge, vertex.startWidth, vertex.endWidth});
        }
        return out;
    }
    return {};
}

/// Closer than this things touch: less than anyone draws, more than files round off.
constexpr double kTouch = 1e-6;
/// Curves are met by formulas that come only near.
constexpr double kCurveTouch = 1e-4;

std::string opens(const model::Entity& entity) {
    return entity.hyperlink ? entity.hyperlink->address + '#' + entity.hyperlink->place : std::string{};
}

bool looksSame(const model::Entity& a, const model::Entity& b) {
    return a.space == b.space && a.layerId == b.layerId && a.color == b.color && a.linetype == b.linetype
        && a.lineweight == b.lineweight && a.linetypeScale == b.linetypeScale && a.hiddenIn == b.hiddenIn && a.group == b.group
        && opens(a) == opens(b) && model::isSameData(a.data, b.data);
}

/// Something else decides about its shape.
bool isLed(const model::Entity& entity) {
    return entity.links && entity.links->holds();
}

/// Whether two pieces of one line or circle have something in common.
enum class Meeting { None, Touch, Overlap };

Meeting meetingOf(const geo::LineSegment& a, const geo::LineSegment& b) {
    const bool aLonger = a.lengthSquared() >= b.lengthSquared();
    const auto& base = aLonger ? a : b;
    const auto& other = aLonger ? b : a;
    const double length = base.length();
    const auto along = base.direction();
    const auto isOff = [&](const geo::Vec2& p) { return std::abs(along.cross(p - base.start)) > kTouch; };
    if (isOff(other.start) || isOff(other.end)) {
        return Meeting::None;
    }
    const auto [from, to] = std::minmax({along.dot(other.start - base.start), along.dot(other.end - base.start)});
    const double common = std::min(length, to) - std::max(0.0, from);
    return common < -kTouch ? Meeting::None : common > kTouch ? Meeting::Overlap : Meeting::Touch;
}

/// A circle has no ends: a sweep of a full turn.
struct Round {
    geo::Vec2 center;
    double radius;
    double start;
    double sweep;

    /// How far `angle` is after the start.
    [[nodiscard]] double after(double angle) const {
        const double slack = kTouch / radius;
        double turn = std::fmod(angle - start, geo::kTwoPi);
        if (turn < 0.0) {
            turn += geo::kTwoPi;
        }
        return turn > geo::kTwoPi - slack ? 0.0 : turn;
    }
    [[nodiscard]] double end() const { return start + sweep; }
    [[nodiscard]] bool isFull() const { return sweep >= geo::kTwoPi - kTouch / radius; }
};

std::optional<Round> roundOf(const model::EntityGeometry& geometry) {
    if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        return Round{circle->center, circle->radius, 0.0, geo::kTwoPi};
    }
    if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        return Round{arc->center, arc->radius, arc->startAngle.radians(), arc->sweepAngle().radians()};
    }
    return std::nullopt;
}

Meeting meetingOf(const Round& a, const Round& b) {
    if (!geo::areClose(a.center, b.center, kTouch) || !geo::isClose(a.radius, b.radius, kTouch)) {
        return Meeting::None;
    }
    if (a.isFull() || b.isFull()) {
        return Meeting::Overlap;
    }
    const double slack = kTouch / a.radius;
    const auto beginsIn = [&](const Round& one, const Round& other) { return one.after(other.start) < one.sweep - slack; };
    if (beginsIn(a, b) || beginsIn(b, a)) {
        return Meeting::Overlap;
    }
    const auto continues = [&](const Round& one, const Round& other) { return one.after(other.start) <= one.sweep + slack; };
    return continues(a, b) || continues(b, a) ? Meeting::Touch : Meeting::None;
}

Meeting meetingOf(const model::EntityGeometry& a, const model::EntityGeometry& b) {
    const auto* line = std::get_if<geo::LineSegment>(&a);
    const auto* other = std::get_if<geo::LineSegment>(&b);
    if (line != nullptr && other != nullptr) {
        return meetingOf(*line, *other);
    }
    const auto round = roundOf(a);
    const auto otherRound = roundOf(b);
    return round && otherRound ? meetingOf(*round, *otherRound) : Meeting::None;
}

/// One line in place of all; nullopt when they turned away little by little.
std::optional<model::EntityGeometry> mergedLines(std::span<const geo::LineSegment> lines) {
    const auto base = *std::ranges::max_element(lines, {}, &geo::LineSegment::lengthSquared);
    const auto along = base.direction();
    geo::LineSegment out = base;
    const auto place = [&](const geo::Vec2& p) { return along.dot(p - base.start); };
    for (const auto& line : lines) {
        for (const auto& p : {line.start, line.end}) {
            out.start = place(p) < place(out.start) ? p : out.start;
            out.end = place(p) > place(out.end) ? p : out.end;
        }
    }
    const bool straight = std::ranges::all_of(lines, [&](const auto& line) {
        return out.distanceToPoint(line.start) <= 2.0 * kTouch && out.distanceToPoint(line.end) <= 2.0 * kTouch;
    });
    if (along.dot(lines.front().end - lines.front().start) < 0.0) {
        std::swap(out.start, out.end); // what follows an end of the kept one stays at that side
    }
    return straight ? std::optional<model::EntityGeometry>{out} : std::nullopt;
}

model::EntityGeometry mergedRounds(std::span<const Round> rounds) {
    const auto& any = rounds.front();
    const geo::Circle whole{any.center, any.radius};
    const double slack = kTouch / any.radius;
    // The first one begins where no other goes on.
    const auto first = std::ranges::find_if(rounds, [&](const Round& one) {
        return std::ranges::none_of(rounds, [&](const Round& other) {
            const double after = other.after(one.start);
            return &other != &one && after > slack && after <= other.sweep + slack;
        });
    });
    if (first == rounds.end() || std::ranges::any_of(rounds, &Round::isFull)) {
        return whole;
    }
    Round out = *first;
    for (std::size_t again = 0; again < rounds.size(); ++again) {
        for (const auto& one : rounds) {
            const double from = out.after(one.start);
            if (from <= out.sweep + slack) {
                out.sweep = std::max(out.sweep, from + one.sweep);
            }
        }
    }
    if (out.isFull()) {
        return whole;
    }
    return geo::Arc{out.center, out.radius, geo::Angle::fromRadians(out.start), geo::Angle::fromRadians(out.end())};
}

/// Does a straight segment of the polyline hide the line?
bool covers(const geo::Polyline& polyline, const geo::LineSegment& line) {
    for (std::size_t i = 0; i < polyline.segmentCount(); ++i) {
        const auto& from = polyline.vertices[i];
        const geo::LineSegment side{from.position, polyline.vertices[(i + 1) % polyline.vertices.size()].position};
        if (from.bulge == 0.0 && side.distanceToPoint(line.start) <= kTouch && side.distanceToPoint(line.end) <= kTouch) {
            return true;
        }
    }
    return false;
}

/// An end of a line or a curve.
struct End {
    std::size_t entity;
    bool atStart;
    geo::Vec2 at;
    geo::Vec2 outward;                         ///< where it would go on
    std::optional<geo::LineSegment> straight{}; ///< the last piece, unless it is bent
    bool movable;
};

std::vector<End> endsOf(const model::EntityGeometry& geometry) {
    std::vector<End> out;
    const auto addPiece = [&](bool atStart, const geo::Vec2& at, const geo::Vec2& inner, bool straight) {
        out.push_back({0, atStart, at, (at - inner).normalized(), straight ? std::optional{geo::LineSegment{inner, at}} : std::nullopt, true});
    };
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        addPiece(true, line->start, line->end, true);
        addPiece(false, line->end, line->start, true);
    } else if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        const auto start = arc->startPoint();
        const auto end = arc->endPoint();
        out.push_back({0, true, start, (start - arc->center).normalized().perpCw(), {}, true});
        out.push_back({0, false, end, (end - arc->center).normalized().perpCcw(), {}, true});
    } else if (const auto* polyline = std::get_if<geo::Polyline>(&geometry)) {
        if (!polyline->closed && polyline->vertices.size() > 1) {
            const auto& v = polyline->vertices;
            addPiece(true, v[0].position, v[1].position, v[0].bulge == 0.0);
            addPiece(false, v.back().position, v[v.size() - 2].position, v[v.size() - 2].bulge == 0.0);
        }
    } else if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
        if (!ellipse->isFull()) {
            out.push_back({0, true, ellipse->startPoint(), {}, {}, false});
            out.push_back({0, false, ellipse->endPoint(), {}, {}, false});
        }
    } else if (const auto* spline = std::get_if<geo::Spline>(&geometry)) {
        if (spline->isValid() && !geo::areClose(spline->startPoint(), spline->endPoint(), kTouch)) {
            out.push_back({0, true, spline->startPoint(), {}, {}, false});
            out.push_back({0, false, spline->endPoint(), {}, {}, false});
        }
    }
    return out;
}

/// What an outline can be made of.
bool isBody(const model::EntityGeometry& geometry) {
    return std::holds_alternative<geo::LineSegment>(geometry) || std::holds_alternative<geo::Circle>(geometry)
        || std::holds_alternative<geo::Arc>(geometry) || std::holds_alternative<geo::Polyline>(geometry)
        || std::holds_alternative<geo::Ellipse>(geometry) || std::holds_alternative<geo::Spline>(geometry)
        || std::holds_alternative<geo::Region>(geometry);
}

double touchOf(const model::EntityGeometry& geometry) {
    const bool exact = std::holds_alternative<geo::LineSegment>(geometry) || std::holds_alternative<geo::Circle>(geometry)
        || std::holds_alternative<geo::Arc>(geometry) || std::holds_alternative<geo::Polyline>(geometry);
    return exact ? kTouch : kCurveTouch;
}

/// The straight piece of the object nearest to the point; nullopt when it is bent there.
std::optional<geo::LineSegment> straightNear(const model::EntityGeometry& geometry, const geo::Vec2& point) {
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        return *line;
    }
    const auto* polyline = std::get_if<geo::Polyline>(&geometry);
    if (polyline == nullptr || polyline->segmentCount() == 0) {
        return std::nullopt;
    }
    const auto at = model::nearestSegment(*polyline, point);
    const auto& from = polyline->vertices[at];
    return from.bulge == 0.0 ? std::optional{geo::LineSegment{from.position, polyline->vertices[(at + 1) % polyline->vertices.size()].position}}
                             : std::nullopt;
}

/// The object with one end elsewhere; an arc keeps how much it is bent.
std::optional<model::EntityGeometry> withEnd(const model::EntityGeometry& geometry, bool start, const geo::Vec2& to) {
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        return start ? geo::LineSegment{to, line->end} : geo::LineSegment{line->start, to};
    }
    if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        const double bulge = std::tan(arc->sweepAngle().radians() / 4.0);
        const auto moved = geo::bulgeToArc(start ? to : arc->startPoint(), start ? arc->endPoint() : to, bulge);
        return moved ? std::optional<model::EntityGeometry>{*moved} : std::nullopt;
    }
    if (const auto* polyline = std::get_if<geo::Polyline>(&geometry)) {
        auto out = *polyline;
        (start ? out.vertices.front() : out.vertices.back()).position = to;
        return out;
    }
    return std::nullopt;
}

/// The usual size of an object, so that most fit in a few cells.
double cellFor(std::span<const model::Entity> entities) {
    double sum = 0.0;
    std::size_t count = 0;
    for (const auto& entity : entities) {
        const auto box = entity.boundingBox();
        if (isBody(entity.geometry) && isFinite(box)) {
            sum += std::max(box.width(), box.height());
            ++count;
        }
    }
    return count == 0 || sum <= 0.0 ? index::SpatialIndex::kDefaultCellSize : sum / static_cast<double>(count);
}

class Checkup {
public:
    Checkup(const model::Document& document, std::span<const model::Entity> entities, double gap)
        : entities_{entities}, gap_{gap}, bodies_{cellFor(entities)}, points_{std::max(4.0 * gap, 1e-3)} {
        for (const auto& entity : entities) {
            const auto* layer = document.findLayer(entity.layerId);
            locked_.push_back(layer != nullptr && layer->locked);
        }
        aside_.resize(entities.size());
    }

    [[nodiscard]] std::vector<Problem> run() {
        findEmpty();
        findDoubles();
        for (std::size_t i = 0; i < entities_.size(); ++i) {
            if (!aside_[i] && isBody(entities_[i].geometry) && isFinite(entities_[i].boundingBox())) {
                bodies_.insert(i, entities_[i].boundingBox());
            }
        }
        findRuns();
        findGaps();
        std::ranges::stable_sort(problems_, {}, &Problem::fault);
        return std::move(problems_);
    }

private:
    Problem& add(Fault fault, std::size_t entity) {
        const auto& one = entities_[entity];
        problems_.push_back({.fault = fault, .space = one.space, .area = one.boundingBox(), .objects = {one.id}});
        return problems_.back();
    }

    void findEmpty() {
        for (std::size_t i = 0; i < entities_.size(); ++i) {
            if (!isEmpty(entities_[i].geometry)) {
                continue;
            }
            aside_[i] = true;
            if (!locked_[i]) {
                auto& problem = add(Fault::Empty, i);
                problem.removed = problem.objects;
            }
        }
    }

    void findDoubles() {
        std::map<std::pair<std::size_t, std::vector<double>>, std::vector<std::size_t>> seen;
        for (std::size_t i = 0; i < entities_.size(); ++i) {
            auto shape = aside_[i] || locked_[i] ? std::vector<double>{} : shapeOf(entities_[i].geometry);
            if (shape.empty()) {
                continue;
            }
            auto& others = seen[{entities_[i].geometry.index(), std::move(shape)}];
            const bool again = std::ranges::any_of(others, [&](std::size_t other) {
                // In which group they are does not matter: only one of them is seen.
                auto alike = entities_[other];
                alike.group = entities_[i].group;
                return looksSame(alike, entities_[i]);
            });
            if (!again) {
                others.push_back(i);
                continue;
            }
            aside_[i] = true;
            auto& problem = add(Fault::Double, i);
            problem.removed = problem.objects;
        }
    }

    [[nodiscard]] bool canMerge(std::size_t i) const {
        const auto& geometry = entities_[i].geometry;
        return !aside_[i] && !locked_[i] && !isLed(entities_[i])
            && (std::holds_alternative<geo::LineSegment>(geometry) || std::holds_alternative<geo::Arc>(geometry)
                || std::holds_alternative<geo::Circle>(geometry));
    }

    void findRuns() {
        std::vector<std::size_t> parent(entities_.size());
        std::iota(parent.begin(), parent.end(), std::size_t{0});
        const auto root = [&](std::size_t i) {
            while (parent[i] != i) {
                i = parent[i] = parent[parent[i]];
            }
            return i;
        };
        std::vector<bool> overlapping(entities_.size());
        for (std::size_t i = 0; i < entities_.size(); ++i) {
            if (!canMerge(i)) {
                continue;
            }
            for (const auto j : bodies_.query(entities_[i].boundingBox().inflated(kTouch))) {
                if (j <= i || !canMerge(j) || !looksSame(entities_[i], entities_[j])) {
                    continue;
                }
                const auto meeting = meetingOf(entities_[i].geometry, entities_[j].geometry);
                if (meeting != Meeting::None) {
                    parent[root(j)] = root(i);
                }
                overlapping[i] = overlapping[i] || meeting == Meeting::Overlap;
            }
        }
        std::map<std::size_t, std::vector<std::size_t>> runs;
        for (std::size_t i = 0; i < entities_.size(); ++i) {
            if (canMerge(i)) {
                runs[root(i)].push_back(i);
            }
        }
        for (const auto& [first, run] : runs) {
            if (run.size() == 1) {
                findCover(run.front());
            } else {
                const bool overlaps = std::ranges::any_of(run, [&](std::size_t i) { return overlapping[i]; });
                addRun(run, overlaps ? Fault::Overlap : Fault::Joinable);
            }
        }
    }

    void addRun(std::span<const std::size_t> run, Fault fault) {
        std::vector<geo::LineSegment> lines;
        std::vector<Round> rounds;
        for (const auto i : run) {
            if (const auto* line = std::get_if<geo::LineSegment>(&entities_[i].geometry)) {
                lines.push_back(*line);
            } else {
                rounds.push_back(*roundOf(entities_[i].geometry));
            }
        }
        auto merged = lines.empty() ? std::optional{mergedRounds(rounds)} : mergedLines(lines);
        if (!merged) {
            return;
        }
        auto& problem = add(fault, run.front());
        problem.changed = {entities_[run.front()]};
        problem.changed.front().geometry = std::move(*merged);
        for (const auto i : run.subspan(1)) {
            problem.objects.push_back(entities_[i].id);
            problem.removed.push_back(entities_[i].id);
            problem.area.expandToInclude(entities_[i].boundingBox());
        }
    }

    /// A line that lies on a side of a polyline.
    void findCover(std::size_t i) {
        const auto* line = std::get_if<geo::LineSegment>(&entities_[i].geometry);
        if (line == nullptr) {
            return;
        }
        for (const auto j : bodies_.query(line->boundingBox().inflated(kTouch))) {
            const auto* polyline = std::get_if<geo::Polyline>(&entities_[j].geometry);
            if (polyline != nullptr && looksSame(entities_[i], entities_[j]) && covers(*polyline, *line)) {
                auto& problem = add(Fault::Overlap, i);
                problem.removed = problem.objects;
                problem.objects.push_back(entities_[j].id);
                return;
            }
        }
    }

    void findGaps() {
        if (gap_ <= kTouch) {
            return;
        }
        for (std::size_t i = 0; i < entities_.size(); ++i) {
            if (aside_[i]) {
                continue;
            }
            for (auto& end : endsOf(entities_[i].geometry)) {
                end.entity = i;
                end.movable = end.movable && !locked_[i] && !isLed(entities_[i]);
                points_.insert(ends_.size(), {end.at, end.at});
                ends_.push_back(end);
            }
        }
        std::vector<std::optional<std::size_t>> nearest(ends_.size());
        std::vector<bool> loose(ends_.size());
        for (std::size_t e = 0; e < ends_.size(); ++e) {
            loose[e] = isLoose(e);
            nearest[e] = loose[e] ? nearestEnd(e) : std::nullopt;
        }
        for (std::size_t e = 0; e < ends_.size(); ++e) {
            if (!loose[e]) {
                continue;
            }
            if (!nearest[e]) {
                closeOnBody(e);
                continue;
            }
            const auto f = *nearest[e];
            const bool mutual = loose[f] && nearest[f] == e;
            if (!mutual) {
                addGap(e, ends_[f].at, ends_[f].entity);
            } else if (e < f || !ends_[f].movable) {
                closePair(e, f);
            }
        }
    }

    /// Movable, and touching nothing.
    [[nodiscard]] bool isLoose(std::size_t e) const {
        const auto& end = ends_[e];
        const geo::BoundingBox here{end.at, end.at};
        if (!end.movable) {
            return false;
        }
        for (const auto f : points_.query(here.inflated(kTouch))) {
            if (f != e && isInSameSpace(end.entity, ends_[f].entity) && geo::areClose(ends_[f].at, end.at, kTouch)) {
                return false;
            }
        }
        for (const auto i : bodies_.query(here.inflated(kCurveTouch))) {
            if (i != end.entity && isInSameSpace(end.entity, i) && entities_[i].distanceToPoint(end.at) <= touchOf(entities_[i].geometry)) {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] bool isInSameSpace(std::size_t a, std::size_t b) const { return entities_[a].space == entities_[b].space; }

    [[nodiscard]] std::optional<std::size_t> nearestEnd(std::size_t e) const {
        const auto& end = ends_[e];
        std::optional<std::size_t> best;
        double least = gap_;
        for (const auto f : points_.query(geo::BoundingBox{end.at, end.at}.inflated(gap_))) {
            const auto& other = ends_[f];
            const double away = other.at.distanceTo(end.at);
            if (f == e || away > least || !isInSameSpace(end.entity, other.entity) || !isSameOutline(end, other)) {
                continue;
            }
            best = f;
            least = away;
        }
        return best;
    }

    /// Not the open ends of two lines side by side, nor of lines that cross already.
    [[nodiscard]] bool isSameOutline(const End& a, const End& b) const {
        constexpr double kSameWay = 0.9;
        if (a.outward.dot(b.outward) > kSameWay) {
            return false;
        }
        if (a.entity == b.entity) {
            const auto* polyline = std::get_if<geo::Polyline>(&entities_[a.entity].geometry);
            return polyline != nullptr && polyline->vertices.size() > 3;
        }
        return !a.straight || !b.straight
            || geo::intersectSegments(*a.straight, *b.straight).empty();
    }

    void closePair(std::size_t e, std::size_t f) {
        const auto& a = ends_[e];
        const auto& b = ends_[f];
        if (!b.movable) {
            addGap(e, b.at, b.entity);
            return;
        }
        if (a.straight && b.straight) {
            const auto corner = geo::intersectInfiniteLines(a.straight->start, a.straight->end, b.straight->start, b.straight->end);
            if (corner && corner->distanceTo(a.at) <= gap_ && corner->distanceTo(b.at) <= gap_) {
                addGap(e, *corner, b.entity, f);
                return;
            }
        }
        // The straight one moves, which bends nothing; otherwise the newer one.
        if (a.straight && !b.straight) {
            addGap(e, b.at, b.entity);
        } else {
            addGap(f, a.at, a.entity);
        }
    }

    void closeOnBody(std::size_t e) {
        const auto& end = ends_[e];
        std::optional<std::pair<geo::Vec2, std::size_t>> best;
        double least = gap_;
        for (const auto i : bodies_.query(geo::BoundingBox{end.at, end.at}.inflated(gap_))) {
            if (i == end.entity || !isInSameSpace(end.entity, i) || entities_[i].distanceToPoint(end.at) > gap_) {
                continue;
            }
            const auto target = meetingPlace(end, entities_[i].geometry);
            if (target && target->distanceTo(end.at) <= least) {
                least = target->distanceTo(end.at);
                best = {*target, i};
            }
        }
        if (best) {
            addGap(e, best->first, best->second);
        }
    }

    /// Where the end reaches the object going on; nullopt when it is past it or runs beside it.
    [[nodiscard]] static std::optional<geo::Vec2> meetingPlace(const End& end, const model::EntityGeometry& body) {
        std::optional<geo::Vec2> place;
        const auto side = straightNear(body, end.at);
        if (end.straight && side) {
            place = geo::intersectInfiniteLines(end.straight->start, end.straight->end, side->start, side->end);
            if (place && side->distanceToPoint(*place) > kTouch) {
                return std::nullopt;
            }
        } else {
            place = std::visit([&](const auto& shape) { return shape.closestPoint(end.at); }, body);
        }
        return place && end.outward.dot(*place - end.at) > 0.0 ? place : std::nullopt;
    }

    /// Moves the end `e`, and `also` when given, to one place at the object `at`.
    void addGap(std::size_t e, const geo::Vec2& to, std::size_t at, std::optional<std::size_t> also = {}) {
        const auto& end = ends_[e];
        auto moved = entities_[end.entity];
        const auto move = [&](model::Entity& entity, const End& which) {
            auto geometry = withEnd(entity.geometry, which.atStart, to);
            if (!geometry || isEmpty(*geometry)) {
                return false;
            }
            entity.geometry = std::move(*geometry);
            return true;
        };
        if (!move(moved, end)) {
            return;
        }
        std::vector<model::Entity> changed;
        if (also && ends_[*also].entity == end.entity) {
            if (!move(moved, ends_[*also])) {
                return;
            }
        } else if (also) {
            auto other = entities_[ends_[*also].entity];
            if (!move(other, ends_[*also])) {
                return;
            }
            changed.push_back(std::move(other));
        }
        changed.insert(changed.begin(), std::move(moved));
        const auto from = also ? ends_[*also].at : to;
        const double wide = end.at.distanceTo(from);
        problems_.push_back({
            .fault = Fault::Gap, .space = entities_[end.entity].space,
            .area = geo::BoundingBox::fromTwoPoints(end.at, from).inflated(2.0 * wide),
            .objects = {entities_[end.entity].id}, .changed = std::move(changed), .gap = wide
        });
        if (at != end.entity) {
            problems_.back().objects.push_back(entities_[at].id);
        }
    }

    std::span<const model::Entity> entities_; ///< named by their places here
    double gap_;
    index::SpatialIndex bodies_;
    index::SpatialIndex points_;
    std::vector<bool> locked_{};
    std::vector<bool> aside_{}; ///< to be removed anyway
    std::vector<End> ends_{};
    std::vector<Problem> problems_{};
};

/// The drawing while it is being repaired.
class Bench {
public:
    explicit Bench(const model::Document& document) : document_{document}, entities_{document.entities()} {}

    /// Those that share an object with one repaired before are left out.
    bool repair(std::span<const Problem> problems) {
        std::unordered_set<std::uint64_t> touched;
        std::unordered_map<std::uint64_t, const model::Entity*> changed;
        std::unordered_set<std::uint64_t> removed;
        for (const auto& problem : problems) {
            if (std::ranges::any_of(problem.objects, [&](model::EntityId id) { return touched.contains(id.value); })) {
                continue;
            }
            for (const auto id : problem.objects) {
                touched.insert(id.value);
            }
            for (const auto& entity : problem.changed) {
                changed.emplace(entity.id.value, &entity);
            }
            for (const auto id : problem.removed) {
                removed.insert(id.value);
            }
        }
        std::erase_if(entities_, [&](const model::Entity& entity) { return removed.contains(entity.id.value); });
        for (auto& entity : entities_) {
            if (const auto now = changed.find(entity.id.value); now != changed.end()) {
                entity.geometry = now->second->geometry;
                changed_.insert(entity.id.value);
            }
        }
        for (const auto id : removed) {
            removed_.push_back(model::EntityId{id});
        }
        return !touched.empty();
    }

    void repairAll(double gap, std::span<const Fault> kinds) {
        constexpr int kMostPasses = 50; // each repairs what the ones before left out
        for (int pass = 0; pass < kMostPasses; ++pass) {
            auto problems = Checkup{document_, entities_, gap}.run();
            std::erase_if(problems, [&](const Problem& problem) { return !std::ranges::contains(kinds, problem.fault); });
            if (!repair(problems)) {
                return;
            }
        }
    }

    [[nodiscard]] std::unique_ptr<Command> command() {
        auto out = std::make_unique<CompositeCommand>("AUDIT");
        std::vector<model::Entity> before;
        std::vector<model::Entity> after;
        for (const auto& entity : entities_) {
            if (changed_.contains(entity.id.value)) {
                before.push_back(*document_.findEntity(entity.id));
                after.push_back(entity);
            }
        }
        if (!after.empty()) {
            out->add(std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(after), "AUDIT"));
        }
        if (!removed_.empty()) {
            std::ranges::sort(removed_, {}, &model::EntityId::value);
            out->add(std::make_unique<RemoveEntitiesCommand>(std::move(removed_), "AUDIT"));
        }
        return out->empty() ? nullptr : std::move(out);
    }

private:
    const model::Document& document_;
    std::vector<model::Entity> entities_;
    std::unordered_set<std::uint64_t> changed_{};
    std::vector<model::EntityId> removed_{};
};

} // namespace

std::vector<Problem> findProblems(const model::Document& document, double gap) {
    return Checkup{document, document.entities(), gap}.run();
}

double usualGap(const model::Document& document) noexcept {
    const auto units = model::insertUnits();
    const auto unit = static_cast<std::size_t>(std::max(0, document.units().insertUnit));
    const double millimetres = unit < units.size() ? units[unit].millimetres : 0.0;
    return millimetres > 0.0 ? 1.0 / millimetres : 1.0;
}

std::unique_ptr<Command> repairProblems(
    const model::Document& document, double gap, std::span<const Problem> chosen, std::span<const Fault> whole
) {
    Bench bench{document};
    bench.repair(chosen);
    if (!whole.empty()) {
        bench.repairAll(gap, whole);
    }
    return bench.command();
}

} // namespace pongocad::core::commands
