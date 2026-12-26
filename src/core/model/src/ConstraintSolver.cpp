#include <pongocad/core/model/ConstraintSolver.hpp>

#include <pongocad/core/model/BlockFormulas.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Block.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <numeric>
#include <set>
#include <utility>

namespace pongocad::core::model {

namespace {

using geometry::Vec2;
using Spot = ConstraintSpot;

// ---------------------------------------------------------------- places

const geometry::Polyline* polylineOf(const Entity& entity) noexcept {
    return std::get_if<geometry::Polyline>(&entity.geometry);
}

/// The ends of a line or of a side of a polyline, also of a bent one.
std::optional<std::pair<Vec2, Vec2>> endsOf(const Entity& entity, std::uint32_t part) noexcept {
    if (const auto* line = std::get_if<geometry::LineSegment>(&entity.geometry); line != nullptr && part == 0) {
        return std::pair{line->start, line->end};
    }
    if (const auto* polyline = polylineOf(entity); polyline != nullptr && part < polyline->segmentCount()) {
        const auto& all = polyline->vertices;
        return std::pair{all[part].position, all[(part + 1) % all.size()].position};
    }
    return std::nullopt;
}

struct Round {
    Vec2 centre{};
    double radius{0.0};
};

std::optional<Round> roundOf(const Entity& entity, std::uint32_t part) noexcept {
    if (part != 0) {
        return std::nullopt;
    }
    if (const auto* circle = std::get_if<geometry::Circle>(&entity.geometry)) {
        return Round{circle->center, circle->radius};
    }
    if (const auto* arc = std::get_if<geometry::Arc>(&entity.geometry)) {
        return Round{arc->center, arc->radius};
    }
    return std::nullopt;
}

Vec2 onCircle(const Vec2& centre, double radius, geometry::Angle angle) noexcept {
    return centre + Vec2{radius, 0.0}.rotated(angle);
}

/// Where an object lies that is only moved as a whole.
std::optional<Vec2> placeOf(const Entity& entity) noexcept {
    if (const auto* point = std::get_if<geometry::Point>(&entity.geometry)) {
        return point->position;
    }
    if (const auto* text = std::get_if<geometry::Text>(&entity.geometry)) {
        return text->position;
    }
    if (const auto* insert = std::get_if<Insert>(&entity.geometry)) {
        return insert->position;
    }
    if (const auto* ellipse = std::get_if<geometry::Ellipse>(&entity.geometry)) {
        return ellipse->center;
    }
    return std::nullopt;
}

bool isStraight(const Entity& entity, std::uint32_t part) noexcept {
    const auto* polyline = polylineOf(entity);
    return endsOf(entity, part).has_value() && (polyline == nullptr || geometry::isZero(polyline->vertices[part].bulge));
}

bool isCurve(const Entity& entity, const ConstraintPlace& place) noexcept {
    return place.spot == Spot::Curve && (isStraight(entity, place.part) || roundOf(entity, place.part));
}

} // namespace

std::optional<Vec2> pointAt(const Entity& entity, const ConstraintPlace& place) noexcept {
    const auto* arc = std::get_if<geometry::Arc>(&entity.geometry);
    switch (place.spot) {
        case Spot::Curve: break;
        case Spot::Start:
        case Spot::End:
            if (const auto ends = endsOf(entity, place.part)) {
                return place.spot == Spot::Start ? ends->first : ends->second;
            }
            if (arc != nullptr && place.part == 0) {
                return onCircle(arc->center, arc->radius, place.spot == Spot::Start ? arc->startAngle : arc->endAngle);
            }
            break;
        case Spot::Middle:
            if (isStraight(entity, place.part)) {
                const auto ends = endsOf(entity, place.part);
                return geometry::midpoint(ends->first, ends->second);
            }
            if (arc != nullptr && place.part == 0) {
                return arc->midPoint();
            }
            break;
        case Spot::Centre:
            if (const auto round = roundOf(entity, place.part)) {
                return round->centre;
            }
            if (place.part == 0) {
                return placeOf(entity);
            }
            break;
    }
    return std::nullopt;
}

std::vector<ConstraintPlace> placesOf(const Entity& entity) {
    std::vector<ConstraintPlace> out;
    const auto* polyline = polylineOf(entity);
    const auto parts = polyline != nullptr ? polyline->segmentCount() : 1;
    for (std::uint32_t part = 0; part < parts; ++part) {
        for (const auto spot : {Spot::Curve, Spot::Start, Spot::End, Spot::Middle, Spot::Centre}) {
            const ConstraintPlace place{entity.id, part, spot};
            if (spot == Spot::Curve ? isCurve(entity, place) : pointAt(entity, place).has_value()) {
                out.push_back(place);
            }
        }
    }
    return out;
}

std::optional<ConstraintPlace> pointNear(const Entity& entity, const Vec2& near) {
    std::optional<ConstraintPlace> best;
    double least = 0.0;
    for (const auto& place : placesOf(entity)) {
        const auto point = pointAt(entity, place);
        if (point && (!best || point->distanceTo(near) < least)) {
            least = point->distanceTo(near);
            best = place;
        }
    }
    return best;
}

std::optional<ConstraintPlace> curveNear(const Entity& entity, const Vec2& near) {
    std::optional<ConstraintPlace> best;
    double least = 0.0;
    for (const auto& place : placesOf(entity)) {
        if (place.spot != Spot::Curve) {
            continue;
        }
        const auto ends = endsOf(entity, place.part);
        const double away = ends ? geometry::LineSegment{ends->first, ends->second}.distanceToPoint(near) : 0.0;
        if (!best || away < least) {
            least = away;
            best = place;
        }
    }
    return best;
}

bool isLine(const Entity& entity, const ConstraintPlace& place) noexcept {
    return place.spot == Spot::Curve && isStraight(entity, place.part);
}

// ---------------------------------------------------------------- what makes sense

namespace {

struct Seen {
    std::vector<const Entity*> objects;
    std::size_t points{0};
    std::size_t lines{0};
    std::size_t rounds{0};
};

std::optional<Seen> seenAt(const std::vector<ConstraintPlace>& places, const EntityLookup& find) {
    if (places.empty() || places.size() > 2 || (places.size() == 2 && places[0] == places[1])) {
        return std::nullopt;
    }
    Seen out;
    for (const auto& place : places) {
        const auto* entity = find(place.object);
        if (entity == nullptr) {
            return std::nullopt;
        }
        if (isLine(*entity, place)) {
            ++out.lines;
        } else if (isCurve(*entity, place)) {
            ++out.rounds;
        } else if (pointAt(*entity, place)) {
            ++out.points;
        } else {
            return std::nullopt;
        }
        out.objects.push_back(entity);
    }
    return out;
}

} // namespace

bool canHold(const BlockConstraint& constraint, const EntityLookup& find) {
    const auto seen = seenAt(constraint.places, find);
    if (!seen) {
        return false;
    }
    const auto count = constraint.places.size();
    switch (constraint.kind) {
        case ConstraintKind::Coincident:
            // A point always lies on its own line, so that would say nothing or squash it.
            return count == 2 && seen->points > 0
                && (constraint.places[0].object != constraint.places[1].object || polylineOf(*seen->objects[0]) != nullptr);
        case ConstraintKind::Collinear:
        case ConstraintKind::Parallel:
        case ConstraintKind::Perpendicular: return count == 2 && seen->lines == 2;
        case ConstraintKind::Horizontal:
        case ConstraintKind::Vertical: return (count == 1 && seen->lines == 1) || (count == 2 && seen->points == 2);
        case ConstraintKind::Tangent: return count == 2 && seen->points == 0 && seen->rounds > 0;
        case ConstraintKind::Concentric: return count == 2 && seen->rounds == 2;
        case ConstraintKind::Equal: return count == 2 && (seen->lines == 2 || seen->rounds == 2);
        case ConstraintKind::Fixed: return count == 1 && seen->points == 1;
    }
    return false;
}

bool canMeasure(const BlockMeasure& measure, const EntityLookup& find) {
    const auto seen = seenAt(measure.places, find);
    if (!seen) {
        return false;
    }
    const auto count = measure.places.size();
    switch (measure.kind) {
        case MeasureKind::Distance: return count == 2 && (seen->points == 2 || (seen->points == 1 && seen->lines == 1));
        case MeasureKind::Horizontal:
        case MeasureKind::Vertical: return count == 2 && seen->points == 2;
        case MeasureKind::Radius:
        case MeasureKind::Diameter: return count == 1 && seen->rounds == 1;
        case MeasureKind::Angle: return count == 2 && seen->lines == 2;
    }
    return false;
}

// ---------------------------------------------------------------- measuring

namespace {

/// Two lines seen from where they meet: the way each one goes from there.
struct Corner {
    Vec2 at{};
    bool firstBack{false}; ///< it goes from its end to its start
    bool secondBack{false};
};

Corner cornerOf(const std::pair<Vec2, Vec2>& a, const std::pair<Vec2, Vec2>& b) noexcept {
    const auto u = a.second - a.first;
    const auto v = b.second - b.first;
    const double across = u.cross(v);
    Corner out{geometry::midpoint(a.first, a.second)};
    if (std::abs(across) > 1e-9 * u.length() * v.length()) {
        out.at = a.first + u * ((b.first - a.first).cross(v) / across);
    }
    const auto back = [&](const auto& ends) { return ends.first.distanceTo(out.at) > ends.second.distanceTo(out.at) + 1e-9; };
    out.firstBack = back(a);
    out.secondBack = back(b);
    return out;
}

void measureOne(BlockParameter& p, const EntityLookup& find) {
    auto& measure = *p.measure;
    const auto& first = *find(measure.places[0].object);
    const auto point = [&](std::size_t i) { return pointAt(*find(measure.places[i].object), measure.places[i]); };
    switch (measure.kind) {
        case MeasureKind::Radius:
        case MeasureKind::Diameter: {
            const auto round = *roundOf(first, measure.places[0].part);
            const auto* arc = std::get_if<geometry::Arc>(&first.geometry);
            const auto arm = Vec2{round.radius, 0.0}.rotated(arc != nullptr ? arc->midAngle() : geometry::Angle::fromRadians(std::numbers::pi / 4.0));
            p.start = measure.kind == MeasureKind::Radius ? round.centre : round.centre - arm;
            p.end = round.centre + arm;
            break;
        }
        case MeasureKind::Angle: {
            const auto a = *endsOf(first, measure.places[0].part);
            const auto b = *endsOf(*find(measure.places[1].object), measure.places[1].part);
            const auto corner = cornerOf(a, b);
            const auto u = (a.second - a.first) * (corner.firstBack ? -1.0 : 1.0);
            const auto v = (b.second - b.first) * (corner.secondBack ? -1.0 : 1.0);
            measure.angle = std::atan2(u.cross(v), u.dot(v));
            p.start = corner.at;
            p.end = geometry::midpoint(b.first, b.second);
            break;
        }
        case MeasureKind::Distance:
        case MeasureKind::Horizontal:
        case MeasureKind::Vertical: {
            const auto a = point(0);
            const auto b = point(1);
            if (a && b) {
                p.start = *a;
                p.end = measure.kind == MeasureKind::Horizontal ? Vec2{b->x, a->y}
                    : measure.kind == MeasureKind::Vertical     ? Vec2{a->x, b->y}
                                                                : *b;
                break;
            }
            const auto& line = measure.places[a ? 1 : 0];
            const auto ends = *endsOf(*find(line.object), line.part);
            const auto way = (ends.second - ends.first).normalized();
            const auto from = a ? *a : *b;
            const auto foot = ends.first + way * (from - ends.first).dot(way);
            p.start = a ? from : foot;
            p.end = a ? foot : from;
            break;
        }
    }
}

} // namespace

void measureAll(BlockBehavior& behavior, const EntityLookup& find) {
    for (auto& p : behavior.parameters) {
        if (p.measure && canMeasure(*p.measure, find)) {
            measureOne(p, find);
        }
    }
    for (auto& constraint : behavior.constraints) {
        if (constraint.kind == ConstraintKind::Fixed && canHold(constraint, find)) {
            constraint.at = *pointAt(*find(constraint.places[0].object), constraint.places[0]);
        }
    }
}

void dropBroken(BlockBehavior& behavior, const EntityLookup& find) {
    std::erase_if(behavior.constraints, [&](const auto& constraint) { return !canHold(constraint, find); });
    removeParameters(behavior, [&](const auto& p) { return p.measure && !canMeasure(*p.measure, find); });
}

// ---------------------------------------------------------------- solving

namespace {

/// A number with its derivative by one of the unknowns.
struct Dual {
    double v{0.0};
    double d{0.0};
};
Dual operator+(const Dual& a, const Dual& b) noexcept { return {a.v + b.v, a.d + b.d}; }
Dual operator-(const Dual& a, const Dual& b) noexcept { return {a.v - b.v, a.d - b.d}; }
Dual operator*(const Dual& a, const Dual& b) noexcept { return {a.v * b.v, a.d * b.v + a.v * b.d}; }
Dual operator/(const Dual& a, const Dual& b) noexcept { return {a.v / b.v, (a.d * b.v - a.v * b.d) / (b.v * b.v)}; }
Dual number(double v) noexcept { return {v, 0.0}; }

struct DualPoint {
    Dual x;
    Dual y;
};
DualPoint operator-(const DualPoint& a, const DualPoint& b) noexcept { return {a.x - b.x, a.y - b.y}; }
Dual dot(const DualPoint& a, const DualPoint& b) noexcept { return a.x * b.x + a.y * b.y; }
Dual cross(const DualPoint& a, const DualPoint& b) noexcept { return a.x * b.y - a.y * b.x; }
Dual lengthOf(const DualPoint& a) noexcept {
    constexpr double kLeast = 1e-12; // a line may shrink to a point on the way
    const double length = std::max(std::hypot(a.x.v, a.y.v), kLeast);
    return {length, (a.x.v * a.x.d + a.y.v * a.y.d) / length};
}

/// The numbers that describe an object: the ends of a line, the vertices of a
/// polyline, a centre and a radius, for an arc followed by its ends, or a place.
struct Body {
    const Entity* entity{nullptr};
    std::size_t first{0};
    std::size_t count{0};

    [[nodiscard]] bool isRound() const noexcept { return roundOf(*entity, 0).has_value(); }
    [[nodiscard]] std::size_t radius() const noexcept { return first + 2; }
};

/// What has to be zero.
struct Equation {
    enum class Kind {
        Same,       ///< two points
        SameX,
        SameY,
        OnLine,     ///< the point 0 on the line 1
        OnRound,    ///< the point 0 on the circle 1
        Parallel,
        Perpendicular,
        LineTangent,   ///< the line 0 to the circle 1
        RoundTangent,  ///< from outside when the sign is positive
        LineTangentAt,  ///< the line 0 at the end 1 of an arc, which lies on it
        RoundTangentAt, ///< the curve 0 at the end 1 of an arc, which lies on it
        EqualLength,
        EqualRadius,
        At,         ///< a point in one place
        Distance,
        AlongX,
        AlongY,
        FromLine,   ///< how far the point 0 is from the line 1
        Radius,
        Angle
    };
    struct Place {
        std::size_t body{0};
        std::uint32_t part{0};
        Spot spot{Spot::Curve};
        bool back{false}; ///< a line taken from its end to its start
    };
    Kind kind{Kind::Same};
    std::array<Place, 2> places{};
    double sign{1.0};
    double drawn{0.0};  ///< the value there is, for those that have one
    double wanted{0.0};
    Vec2 at{};

    [[nodiscard]] std::size_t rows() const noexcept { return kind == Kind::Same || kind == Kind::At ? 2 : 1; }
    [[nodiscard]] bool isMeasure() const noexcept { return kind >= Kind::Distance; }
    [[nodiscard]] bool hasTwo() const noexcept { return kind != Kind::At && kind != Kind::Radius; }
};

class System {
public:
    System(const BlockBehavior& behavior, const EntityLookup& find, const ConstraintRequest& request) : find_{find} {
        for (const auto& constraint : behavior.constraints) {
            if (constraint.kind == ConstraintKind::Coincident && canHold(constraint, find)) {
                join(constraint);
            }
        }
        for (const auto& constraint : behavior.constraints) {
            if (canHold(constraint, find)) {
                add(constraint);
            }
        }
        for (std::size_t i = 0; request.measures && i < behavior.parameters.size(); ++i) {
            const auto& p = behavior.parameters[i];
            if (p.measure && canMeasure(*p.measure, find)) {
                add(p, i < request.values.size() ? request.values[i].x : p.drawnValue().x);
            }
        }
        for (const auto id : request.steady) {
            if (const auto it = numbers_.find(id); it != numbers_.end()) {
                steady_.push_back(it->second);
                if (const auto own = std::ranges::find(request.before, id, &Entity::id); own != request.before.end()) {
                    noteUnmoved(bodies_[it->second], *own);
                }
            }
        }
        for (const auto id : request.still) {
            if (const auto it = numbers_.find(id); it != numbers_.end()) {
                still_.push_back(it->second);
            }
        }
        normalise();
        if (steady_.empty()) {
            anchor();
        }
    }

    /// How far the worst constraint is from being met, in sizes of the whole.
    [[nodiscard]] double off() const { return worst(valuesAt(1.0)); }

    [[nodiscard]] std::optional<std::vector<Entity>> solve() {
        // Far from 0,0 the numbers of a drawing are not finer than that.
        constexpr double kDigits = 8.0 * std::numeric_limits<double>::epsilon();
        if (off() <= 1e-13 + kDigits * std::max(std::abs(middle_.x), std::abs(middle_.y)) / size_) {
            return std::vector<Entity>{};
        }
        const auto start = x_;
        // What need not move or grow is held at first, then let go bit by bit.
        struct Try {
            double held;
            double radii;
            double unmoved;
        };
        for (const auto& [held, radii, unmoved] : {Try{0.0, 0.0, 0.0}, Try{0.0, 1.0, 0.0}, Try{0.0, 1.0, 1.0}, Try{1e-3, 1.0, 1.0}}) {
            if (held == 0.0 && unmoved != 0.0 && unmoved_.empty()) {
                continue; // the same as the one before
            }
            x_ = start;
            weigh(held, radii, unmoved);
            if (walk()) {
                return changed(start);
            }
        }
        return std::nullopt;
    }

private:
    // ------------------------------------------------ building

    static void putNumbers(const Entity& entity, std::vector<double>& out) {
        const auto put = [&](const Vec2& point) {
            out.push_back(point.x);
            out.push_back(point.y);
        };
        if (const auto* polyline = polylineOf(entity)) {
            for (const auto& vertex : polyline->vertices) {
                put(vertex.position);
            }
        } else if (const auto ends = endsOf(entity, 0)) {
            put(ends->first);
            put(ends->second);
        } else if (const auto round = roundOf(entity, 0)) {
            put(round->centre);
            out.push_back(round->radius);
            if (std::holds_alternative<geometry::Arc>(entity.geometry)) {
                put(*pointAt(entity, {entity.id, 0, Spot::Start}));
                put(*pointAt(entity, {entity.id, 0, Spot::End}));
            }
        } else if (const auto place = placeOf(entity)) {
            put(*place);
        }
    }

    void noteUnmoved(const Body& body, const Entity& before) {
        std::vector<double> own;
        putNumbers(before, own);
        for (std::size_t i = 0; own.size() == body.count && i < body.count; ++i) {
            if (x_[body.first + i] == own[i]) {
                unmoved_.push_back(body.first + i);
            }
        }
    }

    std::size_t bodyOf(EntityId id) {
        const auto [it, isNew] = numbers_.try_emplace(id, bodies_.size());
        if (!isNew) {
            return it->second;
        }
        const auto& entity = *find_(id);
        Body body{&entity, x_.size(), 0};
        putNumbers(entity, x_);
        body.count = x_.size() - body.first;
        bodies_.push_back(body);
        if (std::holds_alternative<geometry::Arc>(entity.geometry)) {
            for (const auto spot : {Spot::Start, Spot::End}) {
                put_(Equation::Kind::OnRound, {it->second, 0, spot}, {it->second, 0, Spot::Curve});
            }
        }
        return it->second;
    }

    Equation& put_(Equation::Kind kind, const Equation::Place& a, const Equation::Place& b = {}) {
        equations_.push_back({kind, {a, b}});
        return equations_.back();
    }

    /// An end of a line or an arc, or a vertex: sides of a polyline share theirs.
    using Joint = std::pair<EntityId, std::size_t>;
    [[nodiscard]] Joint jointOf(const ConstraintPlace& p) const {
        const auto at = static_cast<std::size_t>(p.part) + (p.spot == Spot::End ? 1 : 0);
        const auto* polyline = polylineOf(*find_(p.object));
        return {p.object, polyline != nullptr ? at % polyline->vertices.size() : at};
    }
    [[nodiscard]] Joint rootOf(Joint joint) const {
        for (auto it = joined_.find(joint); it != joined_.end(); it = joined_.find(joint)) {
            joint = it->second;
        }
        return joint;
    }
    static bool isEnd(const ConstraintPlace& p) noexcept { return p.spot == Spot::Start || p.spot == Spot::End; }

    void join(const BlockConstraint& constraint) {
        const auto& a = constraint.places[0];
        const auto& b = constraint.places[1];
        if (isEnd(a) && isEnd(b)) {
            if (const auto from = rootOf(jointOf(a)), to = rootOf(jointOf(b)); from != to) {
                joined_[from] = to;
            }
        } else if (isEnd(a) && b.spot == Spot::Curve) {
            lying_.emplace_back(a, b);
        } else if (isEnd(b) && a.spot == Spot::Curve) {
            lying_.emplace_back(b, a);
        }
    }

    /// The end of the arc that lies on the other curve.
    [[nodiscard]] std::optional<Spot> touchingEnd(const ConstraintPlace& arc, const ConstraintPlace& other) const {
        if (!std::holds_alternative<geometry::Arc>(find_(arc.object)->geometry)) {
            return std::nullopt;
        }
        for (const auto spot : {Spot::Start, Spot::End}) {
            const auto root = rootOf(jointOf({arc.object, 0, spot}));
            const auto meets = [&](Spot end) {
                const ConstraintPlace its{other.object, other.part, end};
                return pointAt(*find_(other.object), its) && rootOf(jointOf(its)) == root;
            };
            const auto liesOn = [&](const auto& pair) { return pair.second == other && rootOf(jointOf(pair.first)) == root; };
            if (meets(Spot::Start) || meets(Spot::End) || std::ranges::any_of(lying_, liesOn)) {
                return spot;
            }
        }
        return std::nullopt;
    }

    [[nodiscard]] Equation::Place place(const ConstraintPlace& p) { return {bodyOf(p.object), p.part, p.spot}; }
    [[nodiscard]] bool isLineAt(const Equation::Place& p) const noexcept {
        return p.spot == Spot::Curve && isStraight(*bodies_[p.body].entity, p.part);
    }
    [[nodiscard]] bool isRoundAt(const Equation::Place& p) const noexcept { return p.spot == Spot::Curve && !isLineAt(p); }

    void add(const BlockConstraint& constraint) {
        using Kind = Equation::Kind;
        auto a = place(constraint.places[0]);
        auto b = constraint.places.size() > 1 ? place(constraint.places[1]) : a;
        switch (constraint.kind) {
            case ConstraintKind::Coincident:
                if (a.spot == Spot::Curve) {
                    std::swap(a, b);
                }
                put_(b.spot != Spot::Curve ? Kind::Same : isLineAt(b) ? Kind::OnLine : Kind::OnRound, a, b);
                break;
            case ConstraintKind::Collinear:
                for (const auto spot : {Spot::Start, Spot::End}) {
                    put_(Kind::OnLine, {b.body, b.part, spot}, a);
                }
                break;
            case ConstraintKind::Parallel: put_(Kind::Parallel, a, b); break;
            case ConstraintKind::Perpendicular: put_(Kind::Perpendicular, a, b); break;
            case ConstraintKind::Horizontal:
            case ConstraintKind::Vertical: {
                const auto kind = constraint.kind == ConstraintKind::Horizontal ? Kind::SameY : Kind::SameX;
                if (constraint.places.size() == 1) {
                    put_(kind, {a.body, a.part, Spot::Start}, {a.body, a.part, Spot::End});
                } else {
                    put_(kind, a, b);
                }
                break;
            }
            case ConstraintKind::Tangent: {
                auto first = constraint.places[0];
                auto second = constraint.places[1];
                if (isRoundAt(a) && !isRoundAt(b)) {
                    std::swap(a, b);
                    std::swap(first, second);
                }
                // Where they touch in a known point, the radius there tells the
                // direction. The distance from the centre would hardly change.
                if (const auto end = touchingEnd(second, first)) {
                    put_(isRoundAt(a) ? Kind::RoundTangentAt : Kind::LineTangentAt, a, {b.body, 0, *end});
                    break;
                }
                if (const auto end = isRoundAt(a) ? touchingEnd(first, second) : std::nullopt) {
                    put_(Kind::RoundTangentAt, b, {a.body, 0, *end});
                    break;
                }
                const auto its = *roundOf(*bodies_[b.body].entity, 0);
                if (isRoundAt(a)) {
                    const auto other = *roundOf(*bodies_[a.body].entity, 0);
                    const double apart = other.centre.distanceTo(its.centre);
                    const bool outside = std::abs(apart - other.radius - its.radius) < std::abs(apart - std::abs(other.radius - its.radius));
                    put_(Kind::RoundTangent, a, b).sign = outside ? 1.0 : other.radius >= its.radius ? -1.0 : -2.0;
                } else {
                    const auto ends = *endsOf(*bodies_[a.body].entity, a.part);
                    put_(Kind::LineTangent, a, b).sign = (ends.second - ends.first).cross(its.centre - ends.first) < 0.0 ? -1.0 : 1.0;
                }
                break;
            }
            case ConstraintKind::Concentric: put_(Kind::Same, {a.body, 0, Spot::Centre}, {b.body, 0, Spot::Centre}); break;
            case ConstraintKind::Equal: put_(isLineAt(a) ? Kind::EqualLength : Kind::EqualRadius, a, b); break;
            case ConstraintKind::Fixed:
                put_(Kind::At, a).at = constraint.at;
                fixed_.push_back(a.body);
                break;
        }
    }

    void add(const BlockParameter& p, double wanted) {
        using Kind = Equation::Kind;
        const auto& measure = *p.measure;
        auto now = p;
        measureOne(now, find_);
        auto a = place(measure.places[0]);
        auto b = measure.places.size() > 1 ? place(measure.places[1]) : a;
        Equation out;
        out.drawn = now.drawnValue().x;
        out.wanted = wanted;
        const auto away = now.end - now.start;
        switch (measure.kind) {
            case MeasureKind::Distance:
                out.kind = Kind::Distance;
                if (a.spot == Spot::Curve || b.spot == Spot::Curve) {
                    if (a.spot == Spot::Curve) {
                        std::swap(a, b);
                    }
                    const auto ends = *endsOf(*bodies_[b.body].entity, b.part);
                    const auto point = *pointAt(*bodies_[a.body].entity, measure.places[measure.places[0].spot == Spot::Curve ? 1 : 0]);
                    out.kind = Kind::FromLine;
                    out.sign = (ends.second - ends.first).cross(point - ends.first) < 0.0 ? -1.0 : 1.0;
                }
                break;
            case MeasureKind::Horizontal:
                out.kind = Kind::AlongX;
                out.sign = away.x < 0.0 ? -1.0 : 1.0;
                break;
            case MeasureKind::Vertical:
                out.kind = Kind::AlongY;
                out.sign = away.y < 0.0 ? -1.0 : 1.0;
                break;
            case MeasureKind::Diameter:
                out.drawn /= 2.0;
                out.wanted /= 2.0;
                [[fallthrough]];
            case MeasureKind::Radius:
                out.kind = Kind::Radius;
                sized_.push_back(a.body);
                break;
            case MeasureKind::Angle: {
                const auto corner = cornerOf(*endsOf(*bodies_[a.body].entity, a.part), *endsOf(*bodies_[b.body].entity, b.part));
                a.back = corner.firstBack;
                b.back = corner.secondBack;
                out.kind = Kind::Angle;
                out.sign = now.measure->angle < 0.0 ? -1.0 : 1.0;
                break;
            }
        }
        out.places = {a, b};
        equations_.push_back(out);
    }

    /// Everything is counted from the middle and in sizes of the whole, so
    /// that lengths and angles weigh alike.
    void normalise() {
        geometry::BoundingBox box;
        for (const auto& body : bodies_) {
            box.expandToInclude(body.entity->boundingBox());
        }
        if (bodies_.empty() || !box.isValid()) {
            return;
        }
        middle_ = box.center();
        size_ = std::max({box.max.x - box.min.x, box.max.y - box.min.y, 1e-6});
        eachNumber([&](std::size_t at, double from) { x_[at] = (x_[at] - from) / size_; });
        for (auto& equation : equations_) {
            equation.at = (equation.at - middle_) * (1.0 / size_);
            if (equation.kind != Equation::Kind::Angle) {
                equation.drawn /= size_;
                equation.wanted /= size_;
            }
        }
    }

    /// Calls it with the number of each unknown and what it is counted from.
    void eachNumber(const auto& call) const {
        for (const auto& body : bodies_) {
            for (std::size_t i = 0; i < body.count; ++i) {
                const auto at = body.first + i;
                const bool isRadius = body.isRound() && i == 2;
                const bool isX = body.isRound() && i > 2 ? i % 2 == 1 : i % 2 == 0;
                call(at, isRadius ? 0.0 : isX ? middle_.x : middle_.y);
            }
        }
    }

    /// Without a fixed point the objects would drift: those tied together are
    /// held by the first point of their first dimension.
    void anchor() {
        std::vector<std::size_t> group(bodies_.size());
        std::iota(group.begin(), group.end(), std::size_t{0});
        const auto rootOf = [&](std::size_t i) {
            while (group[i] != i) {
                i = group[i] = group[group[i]];
            }
            return i;
        };
        for (const auto& equation : equations_) {
            if (equation.hasTwo()) {
                group[rootOf(equation.places[1].body)] = rootOf(equation.places[0].body);
            }
        }
        std::vector<bool> held(bodies_.size(), false);
        for (const auto body : fixed_) {
            held[rootOf(body)] = true;
        }
        for (const auto& equation : equations_) {
            const auto& p = equation.places[0];
            if (!equation.isMeasure() || held[rootOf(p.body)]) {
                continue;
            }
            held[rootOf(p.body)] = true;
            const auto& body = bodies_[p.body];
            if (body.isRound()) {
                anchors_.insert(anchors_.end(), {body.first, body.first + 1});
                continue;
            }
            const auto count = body.count / 2;
            const auto ends = {p.part % count, (p.part + 1) % count};
            for (const auto end : ends) {
                const bool taken = p.spot == Spot::Curve || p.spot == Spot::Middle || p.spot == Spot::Centre
                    || (p.spot == Spot::Start) == (end == *ends.begin());
                if (taken) {
                    anchors_.insert(anchors_.end(), {body.first + 2 * end, body.first + 2 * end + 1});
                }
            }
        }
    }

    /// How easily each number changes.
    void weigh(double held, double radii, double unmoved) {
        weights_.assign(x_.size(), 1.0);
        std::vector<bool> sized(bodies_.size(), false);
        for (const auto body : sized_) {
            sized[body] = true;
        }
        for (bool more = true; more;) { // those of equal radii go along
            more = false;
            for (const auto& equation : equations_) {
                const auto a = equation.places[0].body;
                const auto b = equation.places[1].body;
                if (equation.kind == Equation::Kind::EqualRadius && sized[a] != sized[b]) {
                    sized[a] = sized[b] = more = true;
                }
            }
        }
        for (std::size_t i = 0; i < bodies_.size(); ++i) {
            if (bodies_[i].isRound() && !sized[i]) {
                weights_[bodies_[i].radius()] = radii;
            }
        }
        for (const auto at : anchors_) {
            weights_[at] = held;
        }
        for (const auto body : steady_) {
            for (std::size_t i = 0; i < bodies_[body].count; ++i) {
                weights_[bodies_[body].first + i] = held;
            }
        }
        for (const auto at : unmoved_) {
            weights_[at] = unmoved;
        }
        for (const auto body : still_) {
            for (std::size_t i = 0; i < bodies_[body].count; ++i) {
                weights_[bodies_[body].first + i] = 0.0;
            }
        }
    }

    // ------------------------------------------------ numbers

    [[nodiscard]] Dual get(std::size_t at, std::size_t by) const noexcept { return {x_[at], at == by ? 1.0 : 0.0}; }
    [[nodiscard]] DualPoint pointFrom(std::size_t at, std::size_t by) const noexcept { return {get(at, by), get(at + 1, by)}; }
    [[nodiscard]] std::pair<DualPoint, DualPoint> lineAt(const Equation::Place& p, std::size_t by) const noexcept {
        const auto& body = bodies_[p.body];
        const auto count = body.count / 2;
        const auto a = pointFrom(body.first + 2 * p.part, by);
        const auto b = pointFrom(body.first + 2 * ((p.part + 1) % count), by);
        return p.back ? std::pair{b, a} : std::pair{a, b};
    }
    [[nodiscard]] DualPoint pointOf(const Equation::Place& p, std::size_t by) const noexcept {
        const auto& body = bodies_[p.body];
        if (body.isRound() && p.spot == Spot::Middle) { // of an arc: across its chord
            const auto across = pointFrom(body.first + 5, by) - pointFrom(body.first + 3, by);
            const auto centre = pointFrom(body.first, by);
            const auto share = get(body.radius(), by) / lengthOf(across);
            return {centre.x + across.y * share, centre.y - across.x * share};
        }
        if (body.isRound()) {
            return pointFrom(body.first + (p.spot == Spot::Start ? 3 : p.spot == Spot::End ? 5 : 0), by);
        }
        if (p.spot == Spot::Centre) {
            return pointFrom(body.first, by);
        }
        const auto [a, b] = lineAt(p, by);
        if (p.spot == Spot::Middle) {
            return {(a.x + b.x) * number(0.5), (a.y + b.y) * number(0.5)};
        }
        return p.spot == Spot::Start ? a : b;
    }

    /// What the equation gives, with derivatives by the unknown number `by`.
    [[nodiscard]] std::array<Dual, 2> valueOf(const Equation& e, double part, std::size_t by) const noexcept {
        using Kind = Equation::Kind;
        const auto& [a, b] = e.places;
        const Dual target = number(e.drawn + (e.wanted - e.drawn) * part);
        const Dual sign = number(e.sign);
        const auto way = [&](const Equation::Place& p) {
            const auto [from, to] = lineAt(p, by);
            return to - from;
        };
        const auto fromLine = [&](const DualPoint& point, const Equation::Place& line) {
            const auto [from, to] = lineAt(line, by);
            return cross(to - from, point - from) / lengthOf(to - from);
        };
        const auto radius = [&](const Equation::Place& p) { return get(bodies_[p.body].radius(), by); };
        const auto centre = [&](const Equation::Place& p) { return pointFrom(bodies_[p.body].first, by); };
        switch (e.kind) {
            case Kind::Same: {
                const auto off = pointOf(b, by) - pointOf(a, by);
                return {off.x, off.y};
            }
            case Kind::SameX: return {(pointOf(b, by) - pointOf(a, by)).x};
            case Kind::SameY: return {(pointOf(b, by) - pointOf(a, by)).y};
            case Kind::OnLine: return {fromLine(pointOf(a, by), b)};
            case Kind::OnRound: return {lengthOf(pointOf(a, by) - centre(b)) - radius(b)};
            case Kind::Parallel:
            case Kind::Perpendicular: {
                const auto u = way(a);
                const auto v = way(b);
                return {(e.kind == Kind::Parallel ? cross(u, v) : dot(u, v)) / (lengthOf(u) * lengthOf(v))};
            }
            case Kind::LineTangent: return {sign * fromLine(centre(b), a) - radius(b)};
            case Kind::RoundTangent: {
                const auto apart = lengthOf(centre(b) - centre(a));
                return {e.sign > 0.0 ? apart - radius(a) - radius(b) : e.sign > -1.5 ? apart - radius(a) + radius(b) : apart + radius(a) - radius(b)};
            }
            case Kind::LineTangentAt: {
                const auto u = way(a);
                const auto arm = pointOf(b, by) - centre(b);
                return {dot(u, arm) / (lengthOf(u) * lengthOf(arm))};
            }
            case Kind::RoundTangentAt: {
                const auto arm = pointOf(b, by) - centre(b);
                const auto other = pointOf(b, by) - centre(a);
                return {cross(arm, other) / (lengthOf(arm) * lengthOf(other))};
            }
            case Kind::EqualLength: return {lengthOf(way(a)) - lengthOf(way(b))};
            case Kind::EqualRadius: return {radius(a) - radius(b)};
            case Kind::At: {
                const auto point = pointOf(a, by);
                return {point.x - number(e.at.x), point.y - number(e.at.y)};
            }
            case Kind::Distance: return {lengthOf(pointOf(b, by) - pointOf(a, by)) - target};
            case Kind::AlongX: return {sign * (pointOf(b, by) - pointOf(a, by)).x - target};
            case Kind::AlongY: return {sign * (pointOf(b, by) - pointOf(a, by)).y - target};
            case Kind::FromLine: return {sign * fromLine(pointOf(a, by), b) - target};
            case Kind::Radius: return {radius(a) - target};
            case Kind::Angle: {
                const auto u = way(a);
                const auto v = way(b);
                const auto s = cross(u, v);
                const auto c = dot(u, v);
                const double all = std::max(s.v * s.v + c.v * c.v, 1e-24);
                const double off = std::atan2(s.v, c.v) - e.sign * target.v;
                return {Dual{std::remainder(off, 2.0 * std::numbers::pi), (s.d * c.v - s.v * c.d) / all}};
            }
        }
        return {};
    }

    static constexpr std::size_t kNone = static_cast<std::size_t>(-1);

    [[nodiscard]] std::vector<double> valuesAt(double part) const {
        std::vector<double> out;
        for (const auto& equation : equations_) {
            const auto value = valueOf(equation, part, kNone);
            for (std::size_t i = 0; i < equation.rows(); ++i) {
                out.push_back(value[i].v);
            }
        }
        return out;
    }

    static double worst(const std::vector<double>& values) noexcept {
        double out = 0.0;
        for (const double v : values) {
            out = std::isfinite(v) ? std::max(out, std::abs(v)) : std::numeric_limits<double>::infinity();
        }
        return out;
    }

    /// The least change of the unknowns, by their weights, that brings `values` to zero.
    [[nodiscard]] std::vector<double> stepFor(const std::vector<double>& values, double part) const {
        const auto n = x_.size();
        const auto m = values.size();
        std::vector<double> slopes(m * n, 0.0);
        std::vector<std::vector<std::size_t>> used(m);
        std::size_t row = 0;
        for (const auto& equation : equations_) {
            const auto rows = equation.rows();
            const auto a = equation.places[0].body;
            const auto b = equation.hasTwo() ? equation.places[1].body : a;
            for (std::size_t k = 0; k < (a == b ? 1U : 2U); ++k) {
                const auto& body = bodies_[k == 0 ? a : b];
                for (std::size_t at = body.first; at < body.first + body.count; ++at) {
                    if (weights_[at] == 0.0) {
                        continue;
                    }
                    const auto value = valueOf(equation, part, at);
                    for (std::size_t i = 0; i < rows; ++i) {
                        if (value[i].d != 0.0) {
                            slopes[(row + i) * n + at] = value[i].d * weights_[at];
                            used[row + i].push_back(at);
                        }
                    }
                }
            }
            row += rows;
        }
        // (A A' + slack) z = -values; the slack lets one thing be said twice.
        constexpr double kSlack = 1e-12;
        std::vector<double> lower(m * m, 0.0);
        std::vector<double> z(m, 0.0);
        for (std::size_t i = 0; i < m; ++i) {
            for (std::size_t j = 0; j <= i; ++j) {
                double sum = i == j ? kSlack : 0.0;
                for (const auto at : used[j]) {
                    sum += slopes[i * n + at] * slopes[j * n + at];
                }
                for (std::size_t k = 0; k < j; ++k) {
                    sum -= lower[i * m + k] * lower[j * m + k];
                }
                lower[i * m + j] = i == j ? std::sqrt(std::max(sum, kSlack)) : sum / lower[j * m + j];
            }
            double sum = -values[i];
            for (std::size_t k = 0; k < i; ++k) {
                sum -= lower[i * m + k] * z[k];
            }
            z[i] = sum / lower[i * m + i];
        }
        for (std::size_t i = m; i-- > 0;) {
            for (std::size_t k = i + 1; k < m; ++k) {
                z[i] -= lower[k * m + i] * z[k];
            }
            z[i] /= lower[i * m + i];
        }
        std::vector<double> step(n, 0.0);
        for (std::size_t i = 0; i < m; ++i) {
            for (const auto at : used[i]) {
                step[at] += slopes[i * n + at] * z[i] * weights_[at];
            }
        }
        return step;
    }

    /// Makes everything hold with the values that far on their way.
    [[nodiscard]] bool settle(double part) {
        constexpr double kExact = 1e-13;
        constexpr double kEnough = 1e-10;
        constexpr int kMostSteps = 60;
        auto values = valuesAt(part);
        double off = worst(values);
        for (int i = 0; i < kMostSteps && off > kExact; ++i) {
            const auto step = stepFor(values, part);
            const auto before = x_;
            double share = 1.0;
            double reached = off;
            for (; share > 1e-3; share /= 2.0) {
                for (std::size_t k = 0; k < x_.size(); ++k) {
                    x_[k] = before[k] + step[k] * share;
                }
                values = valuesAt(part);
                reached = worst(values);
                if (reached < off) {
                    break;
                }
            }
            if (!(reached < off)) {
                x_ = before;
                break;
            }
            off = reached;
        }
        return off < kEnough;
    }

    /// Goes to the wanted values little by little, so that the shape stays the
    /// one drawn and not its mirror image.
    [[nodiscard]] bool walk() {
        double most = 0.0;
        for (const auto& e : equations_) {
            if (e.kind == Equation::Kind::Angle) {
                most = std::max(most, std::abs(e.wanted - e.drawn) * 4.0);
            } else if (e.isMeasure() && e.wanted != e.drawn) {
                most = std::max(most, 4.0 * std::abs(std::log(std::max(e.wanted, 1e-6) / std::max(e.drawn, 1e-6))));
            }
        }
        const int steps = std::clamp(static_cast<int>(std::ceil(most)), 1, 32);
        for (int i = 1; i <= steps; ++i) {
            if (!settle(static_cast<double>(i) / steps)) {
                return false;
            }
        }
        return std::ranges::all_of(bodies_, [&](const Body& body) { return !body.isRound() || x_[body.radius()] > 1e-9; });
    }

    /// The objects whose numbers are no longer those of `start`.
    [[nodiscard]] std::vector<Entity> changed(const std::vector<double>& start) const {
        std::vector<Entity> out;
        for (const auto& body : bodies_) {
            constexpr double kStill = 1e-11;
            std::vector<bool> moved;
            for (std::size_t i = body.first; i < body.first + body.count; ++i) {
                moved.push_back(std::abs(x_[i] - start[i]) > kStill);
            }
            if (std::ranges::find(moved, true) == moved.end()) {
                continue;
            }
            // A point that stays has the very numbers it had.
            const auto point = [&](std::size_t i, const Vec2& own) {
                const auto at = body.first + i;
                return Vec2{moved[i] ? x_[at] * size_ + middle_.x : own.x, moved[i + 1] ? x_[at + 1] * size_ + middle_.y : own.y};
            };
            auto entity = *body.entity;
            if (auto* polyline = std::get_if<geometry::Polyline>(&entity.geometry)) {
                for (std::size_t i = 0; i < polyline->vertices.size(); ++i) {
                    polyline->vertices[i].position = point(2 * i, polyline->vertices[i].position);
                }
            } else if (auto* line = std::get_if<geometry::LineSegment>(&entity.geometry)) {
                line->start = point(0, line->start);
                line->end = point(2, line->end);
            } else if (auto* circle = std::get_if<geometry::Circle>(&entity.geometry)) {
                circle->center = point(0, circle->center);
                circle->radius = moved[2] ? x_[body.radius()] * size_ : circle->radius;
            } else if (auto* arc = std::get_if<geometry::Arc>(&entity.geometry)) {
                const auto from = point(3, onCircle(arc->center, arc->radius, arc->startAngle));
                const auto to = point(5, onCircle(arc->center, arc->radius, arc->endAngle));
                arc->center = point(0, arc->center);
                arc->radius = moved[2] ? x_[body.radius()] * size_ : arc->radius;
                arc->startAngle = (from - arc->center).angle();
                arc->endAngle = (to - arc->center).angle();
            } else {
                const auto own = *placeOf(entity);
                entity.geometry = translateGeometry(entity.geometry, point(0, own) - own);
            }
            out.push_back(std::move(entity));
        }
        return out;
    }

    const EntityLookup& find_;
    std::map<EntityId, std::size_t> numbers_{};
    std::map<Joint, Joint> joined_{};
    std::vector<std::pair<ConstraintPlace, ConstraintPlace>> lying_{}; ///< ends and the curves they lie on
    std::vector<Body> bodies_{};
    std::vector<Equation> equations_{};
    std::vector<double> x_{};
    std::vector<double> weights_{};
    std::vector<std::size_t> steady_{};  ///< bodies
    std::vector<std::size_t> still_{};   ///< bodies
    std::vector<std::size_t> unmoved_{}; ///< unknowns of the steady ones
    std::vector<std::size_t> fixed_{};   ///< bodies with a fixed point
    std::vector<std::size_t> sized_{};   ///< bodies with a measured radius
    std::vector<std::size_t> anchors_{}; ///< unknowns
    Vec2 middle_{};
    double size_{1.0};
};

/// What is tied together, apart from the rest.
struct Island {
    BlockBehavior behavior{};
    std::vector<BlockValue> values{};
};

/// Solving takes the cube of the number of constraints, so each group of
/// objects is solved alone.
std::vector<Island> islandsOf(const BlockBehavior& behavior, const ConstraintRequest& request) {
    std::map<EntityId, EntityId> up;
    const auto rootOf = [&](EntityId id) {
        for (auto it = up.try_emplace(id, id).first; it->second != id; it = up.find(id)) {
            id = it->second = up.at(it->second);
        }
        return id;
    };
    const auto join = [&](const std::vector<ConstraintPlace>& places) {
        for (const auto& place : places) {
            up[rootOf(place.object)] = rootOf(places.front().object);
        }
    };
    for (const auto& constraint : behavior.constraints) {
        join(constraint.places);
    }
    for (const auto& p : behavior.parameters) {
        if (p.measure) {
            join(p.measure->places);
        }
    }
    std::set<EntityId> wanted;
    for (const auto id : request.steady) {
        wanted.insert(rootOf(id));
    }
    for (std::size_t i = 0; request.nearSteady && request.measures && i < std::min(behavior.parameters.size(), request.values.size()); ++i) {
        const auto& p = behavior.parameters[i];
        if (p.measure && !p.measure->places.empty() && request.values[i].x != p.drawnValue().x) {
            wanted.insert(rootOf(p.measure->places.front().object));
        }
    }
    std::vector<Island> out;
    std::map<EntityId, std::size_t> numbers;
    const auto islandAt = [&](const std::vector<ConstraintPlace>& places) -> Island* {
        if (places.empty()) {
            return nullptr;
        }
        const auto root = rootOf(places.front().object);
        if (request.nearSteady && !wanted.contains(root)) {
            return nullptr;
        }
        const auto [it, isNew] = numbers.try_emplace(root, out.size());
        return isNew ? &out.emplace_back() : &out[it->second];
    };
    for (const auto& constraint : behavior.constraints) {
        if (auto* island = islandAt(constraint.places)) {
            island->behavior.constraints.push_back(constraint);
        }
    }
    for (std::size_t i = 0; i < behavior.parameters.size(); ++i) {
        const auto& p = behavior.parameters[i];
        if (auto* island = p.measure ? islandAt(p.measure->places) : nullptr) {
            island->values.push_back(i < request.values.size() ? request.values[i] : p.drawnValue());
            island->behavior.parameters.push_back(p);
        }
    }
    return out;
}

} // namespace

bool holds(const BlockConstraint& constraint, const EntityLookup& find) {
    constexpr double kClose = 1e-7;
    BlockBehavior alone;
    alone.constraints = {constraint};
    return canHold(constraint, find) && System{alone, find, {}}.off() <= kClose;
}

std::optional<std::vector<Entity>> solveConstraints(
    const BlockBehavior& behavior, const EntityLookup& find, const ConstraintRequest& request
) {
    std::vector<Entity> out;
    auto its = request;
    for (auto& island : islandsOf(behavior, request)) {
        its.values = std::move(island.values);
        auto moved = System{island.behavior, find, its}.solve();
        if (!moved) {
            return std::nullopt;
        }
        std::ranges::move(*moved, std::back_inserter(out));
    }
    return out;
}

} // namespace pongocad::core::model
