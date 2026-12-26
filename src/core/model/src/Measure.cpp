#include <microcad/core/model/Measure.hpp>

#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/core/geometry/Region.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/HatchBoundary.hpp>

#include <algorithm>
#include <cmath>
#include <variant>

namespace microcad::core::model {

namespace {

namespace geo = geometry;

/// A curve as lines and arcs that can be walked along.
class Chain {
public:
    /// nullopt when the object is no curve, or one of no length.
    static std::optional<Chain> of(const EntityGeometry& geometry) {
        auto line = boundaryCurve(geometry, {}, CurveDetail::Fine);
        if (!line || line->vertices.size() < 2) {
            return std::nullopt;
        }
        Chain out;
        out.closed_ = line->closed;
        const auto& vertices = line->vertices;
        const std::size_t count = line->closed ? vertices.size() : vertices.size() - 1;
        for (std::size_t i = 0; i < count; ++i) {
            const auto& a = vertices[i];
            const auto& b = vertices[(i + 1) % vertices.size()];
            Piece piece{a.position, b.position, geo::bulgeToArc(a.position, b.position, a.bulge), a.bulge < 0.0, 0.0, 0.0};
            piece.length = piece.arc ? piece.arc->length() : a.position.distanceTo(b.position);
            if (piece.length > 0.0) {
                piece.from = out.length_;
                out.length_ += piece.length;
                out.pieces_.push_back(piece);
            }
        }
        return out.pieces_.empty() ? std::nullopt : std::optional{std::move(out)};
    }

    [[nodiscard]] double length() const noexcept { return length_; }
    [[nodiscard]] bool isClosed() const noexcept { return closed_; }

    [[nodiscard]] CurvePoint at(double along) const {
        const auto next = std::ranges::upper_bound(pieces_, along, {}, &Piece::from);
        const auto& piece = next == pieces_.begin() ? *next : *(next - 1);
        const double part = std::clamp((along - piece.from) / piece.length, 0.0, 1.0);
        if (!piece.arc) {
            return {geo::lerp(piece.start, piece.end, part), (piece.end - piece.start) / piece.start.distanceTo(piece.end)};
        }
        const auto& arc = *piece.arc;
        const double turned = arc.sweepAngle().radians() * (piece.backwards ? 1.0 - part : part);
        const auto out = geo::Vec2::fromPolar(1.0, arc.startAngle + geo::Angle::fromRadians(turned));
        return {arc.center + out * arc.radius, out.perpCcw() * (piece.backwards ? -1.0 : 1.0)};
    }

    /// How far along the chain its point nearest to `p` is.
    [[nodiscard]] double alongOf(const geo::Vec2& p) const {
        double best = 0.0;
        double nearest = -1.0;
        for (const auto& piece : pieces_) {
            const auto on = piece.arc ? piece.arc->closestPoint(p) : geo::LineSegment{piece.start, piece.end}.closestPoint(p);
            const double distance = on.distanceTo(p);
            if (nearest >= 0.0 && distance >= nearest) {
                continue;
            }
            nearest = distance;
            double done = piece.start.distanceTo(on);
            if (piece.arc) {
                const double turned = ((on - piece.arc->center).angle() - piece.arc->startAngle).normalizedTwoPi().radians();
                const double along = std::min(turned * piece.arc->radius, piece.length);
                done = piece.backwards ? piece.length - along : along;
            }
            best = piece.from + done;
        }
        return best;
    }

private:
    struct Piece {
        geo::Vec2 start;
        geo::Vec2 end;
        std::optional<geo::Arc> arc; ///< always counterclockwise
        bool backwards;              ///< from the end of the arc to its start
        double from;
        double length;
    };
    std::vector<Piece> pieces_;
    double length_{0.0};
    bool closed_{false};
};

/// Ellipses and splines were turned into arcs that only come close to them.
CurvePoint ontoCurve(const EntityGeometry& geometry, CurvePoint found) {
    if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
        found.point = ellipse->closestPoint(found.point);
    } else if (const auto* spline = std::get_if<geo::Spline>(&geometry)) {
        found.point = spline->closestPoint(found.point);
    }
    return found;
}

} // namespace

std::optional<double> curveLength(const EntityGeometry& geometry) {
    return Chain::of(geometry).transform(&Chain::length);
}

std::optional<AreaMeasure> measureArea(const EntityGeometry& geometry) {
    if (const auto* region = std::get_if<geo::Region>(&geometry)) {
        return AreaMeasure{region->area(), region->perimeter()};
    }
    if (const auto* hatch = std::get_if<geo::Hatch>(&geometry)) {
        AreaMeasure out{hatch->area(), 0.0};
        for (const auto& loop : hatch->loops) {
            out.length += geo::lengthOf(loop);
        }
        return out;
    }
    if (std::holds_alternative<geo::LineSegment>(geometry)) {
        return std::nullopt;
    }
    auto line = boundaryCurve(geometry, {}, CurveDetail::Fine);
    if (!line || line->vertices.size() < 2) {
        return std::nullopt;
    }
    AreaMeasure out{0.0, geo::lengthOf(*line), line->closed};
    if (!line->closed) {
        line->vertices.back().bulge = 0.0;
        line->closed = true;
    }
    out.area = std::abs(geo::signedArea(*line));
    return out;
}

std::optional<std::pair<geometry::Vec2, geometry::Vec2>> openEnds(const EntityGeometry& geometry) {
    if (const auto* line = std::get_if<geometry::LineSegment>(&geometry)) {
        return std::pair{line->start, line->end};
    }
    if (const auto* arc = std::get_if<geometry::Arc>(&geometry)) {
        return std::pair{arc->startPoint(), arc->endPoint()};
    }
    if (const auto* poly = std::get_if<geometry::Polyline>(&geometry); poly != nullptr && !poly->closed && !poly->vertices.empty()) {
        return std::pair{poly->vertices.front().position, poly->vertices.back().position};
    }
    if (const auto* spline = std::get_if<geometry::Spline>(&geometry); spline != nullptr && !spline->closed) {
        return std::pair{spline->startPoint(), spline->endPoint()};
    }
    if (const auto* ellipse = std::get_if<geometry::Ellipse>(&geometry); ellipse != nullptr && !ellipse->isFull()) {
        return std::pair{ellipse->pointAt(ellipse->startParam), ellipse->pointAt(ellipse->endParam)};
    }
    return std::nullopt;
}

std::optional<CurvePoint> nearestOn(const EntityGeometry& geometry, const geo::Vec2& point) {
    if (const auto* line = std::get_if<geo::ConstructionLine>(&geometry)) {
        const double along = line->along(point);
        return CurvePoint{line->pointAt(line->ray ? std::max(along, 0.0) : along), line->direction};
    }
    return Chain::of(geometry).transform([&](const Chain& chain) { return ontoCurve(geometry, chain.at(chain.alongOf(point))); });
}

std::vector<CurvePoint> dividedAt(const EntityGeometry& geometry, int parts) {
    std::vector<CurvePoint> out;
    const auto chain = Chain::of(geometry);
    for (int i = chain && chain->isClosed() ? 0 : 1; chain && i < parts; ++i) {
        out.push_back(ontoCurve(geometry, chain->at(chain->length() * i / parts)));
    }
    return out;
}

std::vector<CurvePoint> measuredAt(const EntityGeometry& geometry, double step, const geo::Vec2& from) {
    std::vector<CurvePoint> out;
    const auto chain = Chain::of(geometry);
    if (!chain || step <= 0.0) {
        return out;
    }
    const bool hasEnds = !chain->isClosed() || std::holds_alternative<geo::Polyline>(geometry);
    const bool backwards = hasEnds && chain->alongOf(from) > 0.5 * chain->length();
    // The far end counts too when the length is a multiple of the step.
    const double count = std::floor(chain->length() / step * (1.0 + 1e-9));
    for (double i = 1.0; i <= count; i += 1.0) {
        const double along = std::min(i * step, chain->length());
        out.push_back(ontoCurve(geometry, chain->at(backwards ? chain->length() - along : along)));
    }
    return out;
}

} // namespace microcad::core::model
