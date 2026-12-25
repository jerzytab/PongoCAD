#include <microcad/core/model/DimensionBreaks.hpp>

#include <microcad/core/geometry/Dimension.hpp>
#include <microcad/core/geometry/Flatten.hpp>
#include <microcad/core/geometry/Intersections.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>

#include <algorithm>
#include <cmath>
#include <variant>

namespace microcad::core::model {

namespace geo = geometry;

namespace {

/// How far inside both lines a crossing has to be.
constexpr double kInside = 1e-6;

using Piece = std::variant<geo::LineSegment, geo::Arc, geo::Circle>;

void addChords(std::vector<Piece>& out, const std::vector<geo::Vec2>& points) {
    for (std::size_t i = 1; i < points.size(); ++i) {
        out.emplace_back(geo::LineSegment{points[i - 1], points[i]});
    }
}

/// What can be crossed: no texts and no hatches.
void addPieces(std::vector<Piece>& out, const Entity& entity, double chordError) {
    if (const auto* line = std::get_if<geo::LineSegment>(&entity.geometry)) {
        out.emplace_back(*line);
    } else if (const auto* arc = std::get_if<geo::Arc>(&entity.geometry)) {
        out.emplace_back(*arc);
    } else if (const auto* circle = std::get_if<geo::Circle>(&entity.geometry)) {
        out.emplace_back(*circle);
    } else if (const auto* ellipse = std::get_if<geo::Ellipse>(&entity.geometry)) {
        addChords(out, geo::flattened(*ellipse, chordError));
    } else if (const auto* spline = std::get_if<geo::Spline>(&entity.geometry)) {
        addChords(out, geo::flattened(*spline, chordError));
    } else if (!std::holds_alternative<geo::Hatch>(entity.geometry)) {
        for (const auto& part : explodeEntity(entity)) {
            addPieces(out, part, chordError);
        }
    }
}

std::vector<geo::Vec2> crossings(const geo::LineSegment& line, const Piece& other) {
    if (const auto* segment = std::get_if<geo::LineSegment>(&other)) {
        return geo::intersectSegments(line, *segment);
    }
    if (const auto* arc = std::get_if<geo::Arc>(&other)) {
        return geo::intersectSegmentArc(line, *arc);
    }
    return geo::intersectSegmentCircle(line, std::get<geo::Circle>(other));
}

std::vector<geo::Vec2> crossings(const geo::Arc& line, const Piece& other) {
    if (const auto* segment = std::get_if<geo::LineSegment>(&other)) {
        return geo::intersectSegmentArc(*segment, line);
    }
    if (const auto* arc = std::get_if<geo::Arc>(&other)) {
        return geo::intersectArcArc(line, *arc);
    }
    return geo::intersectCircleArc(std::get<geo::Circle>(other), line);
}

std::vector<geo::Vec2> endsOf(const Piece& piece) {
    if (const auto* line = std::get_if<geo::LineSegment>(&piece)) {
        return {line->start, line->end};
    }
    if (const auto* arc = std::get_if<geo::Arc>(&piece)) {
        return {arc->startPoint(), arc->endPoint()};
    }
    return {};
}

geo::LineSegment gapAt(const geo::LineSegment& line, const geo::Vec2& at, double half) {
    const auto along = line.direction() * half;
    return {at - along, at + along};
}

geo::LineSegment gapAt(const geo::Arc& arc, const geo::Vec2& at, double half) {
    const auto turn = geo::Angle::fromRadians(std::min(half / arc.radius, 1.0));
    return {at.rotatedAround(arc.center, -turn), at.rotatedAround(arc.center, turn)};
}

template <typename Line>
void addGaps(
    std::vector<geo::LineSegment>& out, const Line& line, const std::vector<Piece>& others, const geo::Dimension& d, double half
) {
    auto ends = endsOf(line);
    // An arrowhead on the circle measured is not a crossing.
    ends.insert(ends.end(), {d.first, d.second});
    for (const auto& other : others) {
        const auto otherEnds = endsOf(other);
        for (const auto& at : crossings(line, other)) {
            const auto isHere = [&](const geo::Vec2& end) { return end.distanceTo(at) <= kInside; };
            if (std::ranges::none_of(ends, isHere) && std::ranges::none_of(otherEnds, isHere)) {
                out.push_back(gapAt(line, at, half));
            }
        }
    }
}

/// `visit` gets each object that may cross the dimension, with the gaps it makes.
void visitCrossings(const Document& document, const Entity& entity, std::span<const EntityId> among, const auto& visit) {
    const auto* found = std::get_if<geo::Dimension>(&entity.geometry);
    if (found == nullptr) {
        return;
    }
    auto whole = *found;
    whole.breaks.clear();
    const auto drawn = whole.parts();
    const auto& style = whole.style;
    // AutoCAD's own ratio to the arrows.
    const double size = 1.5 * (style.arrowSize > 0.0 ? style.arrowSize : style.textHeight) * style.shownScale(whole.annotation);

    for (const auto* other : document.queryEntities(drawn.boundingBox(), entity.space)) {
        const auto* layer = document.findLayer(other->layerId);
        const bool shown = layer == nullptr || (layer->visible && !layer->frozen);
        if (other->id == entity.id || !shown || (!among.empty() && !std::ranges::binary_search(among, other->id))) {
            continue;
        }
        std::vector<Piece> pieces;
        addPieces(pieces, *other, 0.01 * size);
        std::vector<geo::LineSegment> gaps;
        for (const auto& line : drawn.lines) {
            addGaps(gaps, line, pieces, whole, 0.5 * size);
        }
        for (const auto& arc : drawn.arcs) {
            addGaps(gaps, arc, pieces, whole, 0.5 * size);
        }
        visit(other->id, gaps);
    }
}

} // namespace

std::vector<geo::LineSegment> breaksFor(const Document& document, const Entity& entity, std::span<const EntityId> among) {
    std::vector<geo::LineSegment> out;
    visitCrossings(document, entity, among, [&](EntityId, const auto& gaps) { out.insert(out.end(), gaps.begin(), gaps.end()); });
    return out;
}

std::vector<EntityId> crossersOf(const Document& document, const Entity& entity, std::span<const EntityId> among) {
    std::vector<EntityId> out;
    const auto* dimension = std::get_if<geo::Dimension>(&entity.geometry);
    if (dimension == nullptr || dimension->breaks.empty()) {
        return out;
    }
    const auto isThere = [&](const geo::LineSegment& gap) {
        return std::ranges::any_of(dimension->breaks, [&](const auto& own) {
            return own.midpoint().distanceTo(gap.midpoint()) <= 0.25 * own.start.distanceTo(own.end);
        });
    };
    visitCrossings(document, entity, among, [&](EntityId id, const auto& gaps) {
        if (std::ranges::any_of(gaps, isThere)) {
            out.push_back(id);
        }
    });
    std::ranges::sort(out);
    return out;
}

} // namespace microcad::core::model
