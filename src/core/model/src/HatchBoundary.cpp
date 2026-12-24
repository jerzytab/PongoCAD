#include <microcad/core/model/HatchBoundary.hpp>

#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/core/geometry/Spline.hpp>
#include <microcad/core/geometry/Text.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/geometry/WidePolyline.hpp>
#include <microcad/core/model/EditGeometry.hpp>

#include <algorithm>
#include <cmath>
#include <deque>
#include <utility>

namespace microcad::core::model {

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

/// The objects, with the parts of blocks in place of the blocks; `parts` owns those.
/// Hidden ones too when `all`.
std::vector<const Entity*> withBlocksOpened(
    std::span<const Entity* const> entities, const Document& document, std::deque<Entity>& parts, bool all = false
) {
    std::vector<const Entity*> out;
    for (const auto* entity : entities) {
        if (!all && !isShown(document, *entity)) {
            continue;
        }
        if (!std::holds_alternative<Insert>(entity->geometry)) {
            out.push_back(entity);
            continue;
        }
        for (auto& part : partsOf(*entity)) {
            if (all || isShown(document, part)) {
                out.push_back(&parts.emplace_back(std::move(part)));
            }
        }
    }
    return out;
}

/// The frame of the text the object shows, if any.
std::optional<geo::Polyline> textFrameOf(const EntityGeometry& geometry) {
    if (const auto* text = std::get_if<geo::Text>(&geometry)) {
        return frameOf(*text);
    }
    if (const auto* dimension = std::get_if<geo::Dimension>(&geometry)) {
        return frameOf(dimension->parts().text);
    }
    if (const auto* leader = std::get_if<geo::Leader>(&geometry); leader != nullptr && !leader->text.empty()) {
        return frameOf(leader->parts().text);
    }
    return std::nullopt;
}

bool cross(const geo::Polyline& a, const geo::Polyline& b) {
    return !intersectGeometries(a, b).empty();
}

/// Leaves the texts lying in an area out of it.
void cutOut(std::vector<geo::Polyline>& loops, std::span<const geo::Polyline> frames) {
    const auto box = loops.front().boundingBox();
    for (const auto& frame : frames) {
        // A frame over an edge or another text would spoil the even-odd rule.
        const bool fits = box.containsBox(frame.boundingBox())
            && geo::isInsideLoops(loops, frame.vertices.front().position)
            && std::ranges::none_of(loops, [&](const auto& loop) {
                   return cross(frame, loop)
                       || geo::isInsideLoops(std::span{&frame, 1}, loop.vertices.front().position);
               });
        if (fits) {
            loops.push_back(frame);
        }
    }
}

} // namespace

bool isBoundary(const EntityGeometry& geometry) {
    return std::holds_alternative<geo::Region>(geometry) || std::holds_alternative<geo::ConstructionLine>(geometry)
        || std::holds_alternative<Multiline>(geometry) || boundaryCurve(geometry).has_value();
}

std::optional<geo::Polyline> boundaryCurve(
    const EntityGeometry& geometry, std::span<const geo::Vec2> touching, CurveDetail detail
) {
    const auto tolerance = [](const geo::BoundingBox& box) { return 1e-7 * std::hypot(box.width(), box.height()); };
    geo::Polyline curve;
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        curve.vertices = {line->start, line->end};
    } else if (const auto* polyline = std::get_if<geo::Polyline>(&geometry)) {
        curve = *polyline;
        geo::setWidth(curve, 0.0); // the middle of it is what bounds
    } else if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        const geo::Vec2 east{circle->radius, 0.0};
        curve.closed = true;
        curve.vertices = {{circle->center + east, 1.0}, {circle->center - east, 1.0}};
    } else if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        const double bulge = std::tan(arc->sweepAngle().radians() / 8.0);
        curve.vertices = {{arc->startPoint(), bulge}, {arc->midPoint(), bulge}, {arc->endPoint(), 0.0}};
    } else if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
        const int arcs = std::max(4, static_cast<int>(std::ceil(32.0 * ellipse->sweepRadians() / geo::kTwoPi)));
        const double start = ellipse->startParam.radians();
        std::vector<double> params;
        for (int i = 0; i <= arcs; ++i) {
            params.push_back(start + ellipse->sweepRadians() * i / arcs);
        }
        std::vector<double> alsoAt;
        for (const auto& p : touching) {
            alsoAt.push_back(start + (ellipse->paramTowards(p) - ellipse->startParam).normalizedTwoPi().radians());
        }
        const auto at = [&](double t) { return ellipse->pointAt(geo::Angle::fromRadians(t)); };
        if (detail == CurveDetail::Fine) {
            params = geo::refinedForArcs(params, tolerance(ellipse->boundingBox()), at);
        }
        curve = geo::arcChain(std::move(params), alsoAt, ellipse->isFull(), at);
    } else if (const auto* spline = std::get_if<geo::Spline>(&geometry)) {
        std::vector<double> alsoAt;
        for (const auto& p : touching) {
            alsoAt.push_back(spline->closestParam(p));
        }
        curve = detail == CurveDetail::Fine ? spline->toArcsWithin(tolerance(spline->boundingBox()), alsoAt)
                                            : spline->toArcs(alsoAt);
    } else {
        return std::nullopt;
    }
    return curve;
}

namespace {

/// Where an area between the objects can be: around them, and around the places
/// where construction lines cross.
geo::BoundingBox areaBounds(std::span<const Entity* const> entities) {
    geo::BoundingBox box;
    std::vector<const geo::ConstructionLine*> endless;
    for (const auto* entity : entities) {
        box.expandToInclude(entity->boundingBox());
        if (const auto* line = std::get_if<geo::ConstructionLine>(&entity->geometry)) {
            endless.push_back(line);
            box.expandToInclude(line->base); // a ray may end inside an area
        }
    }
    for (std::size_t i = 0; i < endless.size(); ++i) {
        for (std::size_t j = i + 1; j < endless.size(); ++j) {
            if (const auto p = geo::intersect(*endless[i], *endless[j])) {
                box.expandToInclude(*p);
            }
        }
    }
    return box;
}

/// The curves of the objects. Ellipses and splines turn into arcs that only
/// come close to them, so the ends of other curves lying on them are made
/// vertices: otherwise a line trimmed to a spline would stop short of it.
std::vector<geo::Polyline> boundaryCurves(
    std::span<const Entity* const> entities, const geo::BoundingBox& bounds, CurveDetail detail = CurveDetail::Drawing
) {
    constexpr double kTouch = 1e-6;
    std::vector<geo::Polyline> curves;
    std::vector<const EntityGeometry*> curved;
    std::vector<geo::Vec2> ends;
    for (const auto* entity : entities) {
        const auto& geometry = entity->geometry;
        if (const auto* spline = std::get_if<geo::Spline>(&geometry)) {
            curved.push_back(&geometry);
            ends.push_back(spline->startPoint());
            ends.push_back(spline->endPoint());
        } else if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
            curved.push_back(&geometry);
            ends.push_back(ellipse->startPoint());
            ends.push_back(ellipse->endPoint());
        } else if (const auto* region = std::get_if<geo::Region>(&geometry)) {
            for (const auto& loop : region->loops) {
                for (const auto& v : loop.vertices) {
                    ends.push_back(v.position);
                }
                curves.push_back(loop);
            }
        } else if (std::holds_alternative<Multiline>(geometry)) {
            for (const auto& part : explodeGeometry(geometry)) {
                auto curve = *boundaryCurve(part);
                std::ranges::for_each(curve.vertices, [&](const auto& v) { ends.push_back(v.position); });
                curves.push_back(std::move(curve));
            }
        } else if (const auto* line = std::get_if<geo::ConstructionLine>(&geometry)) {
            // Beyond the bounds it encloses nothing.
            if (const auto part = line->near(bounds)) {
                ends.push_back(line->base);
                curves.push_back(*boundaryCurve(*part));
            }
        } else if (auto curve = boundaryCurve(geometry)) {
            for (const auto& v : curve->vertices) {
                ends.push_back(v.position);
            }
            curves.push_back(std::move(*curve));
        }
    }
    for (const auto* geometry : curved) {
        std::visit(
            [&](const auto& g) {
                const auto box = g.boundingBox().inflated(kTouch);
                std::vector<geo::Vec2> touching;
                for (const auto& p : ends) {
                    if (box.contains(p) && g.distanceToPoint(p) <= kTouch) {
                        touching.push_back(p);
                    }
                }
                curves.push_back(*boundaryCurve(*geometry, touching, detail));
            },
            *geometry
        );
    }
    return curves;
}

} // namespace

std::optional<std::vector<geo::Polyline>> HatchBoundary::around(const geo::Vec2& point, std::size_t mostObjects) {
    if (!extents_) {
        extents_ = document_->computeExtents();
        std::vector<const Entity*> endless;
        for (const auto& entity : document_->entities()) {
            if (std::holds_alternative<geo::ConstructionLine>(entity.geometry) && entity.space == document_->currentSpace()
                && isShown(*document_, entity)) {
                endless.push_back(&entity);
            }
        }
        extents_->expandToInclude(areaBounds(endless));
    }
    const auto& extents = *extents_;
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
            std::vector<const Entity*> shown;
            std::vector<geo::Polyline> frames;
            std::deque<Entity> blockParts;
            for (const auto* entity : withBlocksOpened(nearby, *document_, blockParts)) {
                if (!isShown(*document_, *entity)) {
                    continue;
                }
                shown.push_back(entity);
                if (auto frame = leaveTextsOut_ ? textFrameOf(entity->geometry) : std::nullopt) {
                    frames.push_back(std::move(*frame));
                }
            }
            part.emplace(Part{box, geo::RegionFinder{boundaryCurves(shown, box, detail_)}, std::move(frames)});
        }

        auto loops = part->finder.regionAt(point);
        // An area reaching out of the box may be cut by objects not seen yet.
        if (!loops || (!whole && !part->box.containsBox(loops->front().boundingBox()))) {
            continue;
        }
        cutOut(*loops, part->textFrames);
        return loops;
    }
    return std::nullopt;
}

namespace {

std::vector<const Entity*> listed(const Document& document, std::span<const EntityId> ids) {
    std::vector<const Entity*> entities;
    for (const auto id : ids) {
        if (const auto* entity = document.findEntity(id)) {
            entities.push_back(entity);
        }
    }
    return entities;
}

} // namespace

std::vector<geo::Polyline> outlinesOf(const Document& document, std::span<const EntityId> ids, bool hiddenToo) {
    std::deque<Entity> blockParts;
    const auto entities = withBlocksOpened(listed(document, ids), document, blockParts, hiddenToo);
    return geo::RegionFinder{boundaryCurves(entities, areaBounds(entities))}.outlines();
}

std::vector<std::vector<geo::Polyline>> areasOf(
    const Document& document, std::span<const EntityId> ids, CurveDetail detail
) {
    std::deque<Entity> blockParts;
    const auto entities = withBlocksOpened(listed(document, ids), document, blockParts, true);
    std::vector<geo::Polyline> frames;
    for (const auto* entity : entities) {
        if (auto frame = textFrameOf(entity->geometry)) {
            frames.push_back(std::move(*frame));
        }
    }
    auto areas = geo::RegionFinder{boundaryCurves(entities, areaBounds(entities), detail)}.areas();
    for (auto& loops : areas) {
        cutOut(loops, frames);
    }
    return areas;
}

std::vector<EntityId> objectsAlong(
    const Document& document, std::span<const geo::Polyline> loops, SpaceId space, std::span<const EntityId> among
) {
    std::vector<EntityId> found;
    const auto near = [&](const geo::Vec2& p, auto&& belongs) {
        for (const auto* entity : document.queryEntities(geo::BoundingBox{p, p}.inflated(1e-3), space)) {
            if (!isShown(document, *entity) || std::ranges::find(found, entity->id) != found.end()
                || (!among.empty() && !std::ranges::binary_search(among, entity->id))) {
                continue;
            }
            std::deque<Entity> parts;
            const Entity* const one[]{entity};
            for (const auto* piece : withBlocksOpened(one, document, parts)) {
                if (belongs(*piece)) {
                    found.push_back(entity->id);
                    break;
                }
            }
        }
    };
    for (const auto& loop : loops) {
        near(loop.vertices.front().position, [&](const Entity& e) {
            const auto frame = textFrameOf(e.geometry);
            return frame && geo::areClose(frame->vertices[0].position, loop.vertices[0].position, 1e-6)
                && loop.vertices.size() > 2 && geo::areClose(frame->vertices[2].position, loop.vertices[2].position, 1e-6);
        });
        const std::size_t n = loop.vertices.size();
        for (std::size_t i = 0; i < loop.segmentCount(); ++i) {
            const auto& from = loop.vertices[i];
            const auto to = loop.vertices[(i + 1) % n].position;
            const auto arc = geo::bulgeToArc(from.position, to, from.bulge);
            const auto middle = arc ? arc->midPoint() : geo::midpoint(from.position, to);
            near(middle, [&](const Entity& e) {
                if (!isBoundary(e.geometry)) {
                    return false;
                }
                // The loops only come close to ellipses and splines.
                const bool curved = std::holds_alternative<geo::Ellipse>(e.geometry)
                    || std::holds_alternative<geo::Spline>(e.geometry);
                const auto box = e.boundingBox();
                return e.distanceToPoint(middle) <= (curved ? 1e-3 * std::max(box.width(), box.height()) : 1e-6);
            });
        }
    }
    std::ranges::sort(found);
    return found;
}

} // namespace microcad::core::model
