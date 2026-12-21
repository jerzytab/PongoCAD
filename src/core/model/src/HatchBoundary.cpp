#include <opencad2d/core/model/HatchBoundary.hpp>

#include <opencad2d/core/geometry/Hatch.hpp>
#include <opencad2d/core/geometry/Text.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/core/model/EditGeometry.hpp>

#include <algorithm>
#include <cmath>

namespace opencad2d::core::model {

namespace {

namespace geo = geometry;

bool isShown(const Document& document, const Entity& entity) {
    const auto* layer = document.findLayer(entity.layerId);
    return layer == nullptr || (layer->visible && !layer->frozen);
}

/// The frame of a text with some air around it.
geo::Polyline frameOf(const geo::Text& text) {
    const auto corners = text.corners();
    const auto center = text.frameCenter();
    const auto along = geo::Vec2::fromPolar(text.height * 0.4, text.rotation);
    const auto up = along.perpCcw();
    geo::Polyline frame;
    frame.closed = true;
    for (const auto& corner : corners) {
        const auto out = corner - center;
        frame.vertices.emplace_back(
            corner + (out.dot(along) < 0.0 ? along * -1.0 : along) + (out.dot(up) < 0.0 ? up * -1.0 : up)
        );
    }
    return frame;
}

bool cross(const geo::Polyline& a, const geo::Polyline& b) {
    return !intersectGeometries(a, b).empty();
}

} // namespace

std::optional<geo::Polyline> boundaryCurve(const EntityGeometry& geometry) {
    geo::Polyline curve;
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        curve.vertices = {line->start, line->end};
    } else if (const auto* polyline = std::get_if<geo::Polyline>(&geometry)) {
        curve = *polyline;
    } else if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        const geo::Vec2 east{circle->radius, 0.0};
        curve.closed = true;
        curve.vertices = {{circle->center + east, 1.0}, {circle->center - east, 1.0}};
    } else if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        const double bulge = std::tan(arc->sweepAngle().radians() / 8.0);
        curve.vertices = {{arc->startPoint(), bulge}, {arc->midPoint(), bulge}, {arc->endPoint(), 0.0}};
    } else if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
        // An arc through every other of the points taken from the ellipse.
        const int arcs = std::max(4, static_cast<int>(std::ceil(32.0 * ellipse->sweepRadians() / geo::kTwoPi)));
        const auto points = ellipse->flattened(2 * arcs);
        for (std::size_t i = 0; i + 2 < points.size(); i += 2) {
            const auto chord = points[i + 2] - points[i];
            curve.vertices.emplace_back(points[i], -2.0 * chord.cross(points[i + 1] - points[i]) / chord.lengthSquared());
        }
        curve.closed = ellipse->isFull();
        if (!curve.closed) {
            curve.vertices.emplace_back(points.back());
        }
    } else {
        return std::nullopt;
    }
    return curve;
}

std::optional<std::vector<geo::Polyline>> HatchBoundary::around(const geo::Vec2& point, std::size_t mostObjects) {
    const auto extents = document_->computeExtents();
    if (!extents.contains(point)) {
        return std::nullopt;
    }
    constexpr std::size_t kSteps = 4;
    parts_.resize(kSteps);
    double reach = std::max(extents.width(), extents.height()) / 64.0;
    for (std::size_t step = 0; step < kSteps; ++step, reach *= 4.0) {
        const bool whole = step + 1 == kSteps;
        auto& part = parts_[step];
        if (!part || !part->box.contains(point)) {
            const auto box = whole ? extents : geo::BoundingBox{point, point}.inflated(reach);
            const auto nearby = document_->queryEntities(box);
            if (nearby.size() > mostObjects) {
                return std::nullopt;
            }
            std::vector<geo::Polyline> curves;
            std::vector<geo::Polyline> frames;
            for (const auto* entity : nearby) {
                if (!isShown(*document_, *entity)) {
                    continue;
                }
                if (auto curve = boundaryCurve(entity->geometry)) {
                    curves.push_back(std::move(*curve));
                } else if (const auto* text = std::get_if<geo::Text>(&entity->geometry)) {
                    frames.push_back(frameOf(*text));
                } else if (const auto* dimension = std::get_if<geo::Dimension>(&entity->geometry)) {
                    frames.push_back(frameOf(dimension->parts().text));
                }
            }
            part.emplace(Part{box, geo::RegionFinder{curves}, std::move(frames)});
        }

        auto loops = part->finder.regionAt(point);
        // An area reaching out of the box may be cut by objects not seen yet.
        if (!loops || (!whole && !part->box.containsBox(loops->front().boundingBox()))) {
            continue;
        }
        const auto box = loops->front().boundingBox();
        for (const auto& frame : part->textFrames) {
            // A frame over an edge or another text would spoil the even-odd rule.
            const bool fits = box.containsBox(frame.boundingBox())
                && geo::isInsideLoops(*loops, frame.vertices.front().position)
                && std::ranges::none_of(*loops, [&](const auto& loop) {
                       return cross(frame, loop)
                           || geo::isInsideLoops(std::span{&frame, 1}, loop.vertices.front().position);
                   });
            if (fits) {
                loops->push_back(frame);
            }
        }
        return loops;
    }
    return std::nullopt;
}

std::vector<geo::Polyline> outlinesOf(const Document& document, std::span<const EntityId> ids) {
    std::vector<geo::Polyline> curves;
    for (const auto id : ids) {
        if (const auto* entity = document.findEntity(id)) {
            if (auto curve = boundaryCurve(entity->geometry)) {
                curves.push_back(std::move(*curve));
            }
        }
    }
    return geo::RegionFinder{curves}.outlines();
}

} // namespace opencad2d::core::model
