#include "MultilinePicture.hpp"

#include <microcad/core/geometry/Flatten.hpp>

#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>

#include <algorithm>
#include <cmath>
#include <variant>

namespace microcad::ui {

namespace geo = core::geometry;
namespace model = core::model;

namespace {

geo::Polyline chainOf(const model::MultilinePiece& piece) {
    geo::Polyline out;
    if (const auto* segment = std::get_if<geo::LineSegment>(&piece.shape)) {
        out.vertices = {segment->start, segment->end};
        return out;
    }
    const auto& arc = std::get<geo::Arc>(piece.shape);
    const double bulge = std::tan(arc.sweepAngle().radians() / 4.0);
    out.vertices = {{arc.startPoint(), bulge}, {arc.endPoint()}};
    return out;
}

} // namespace

void drawMultilines(
    QPainter& painter, std::span<const model::Multiline> lines, const geo::BoundingBox& world, const QRectF& area, const QColor& line
) {
    const double fit = std::min(area.width() / std::max(world.width(), 1e-9), area.height() / std::max(world.height(), 1e-9));
    const auto middle = world.center();
    const auto polygon = [&](const geo::Polyline& chain) {
        QPolygonF out;
        for (const auto& p : geo::flattened(chain, 0.25 / fit)) {
            out.append(area.center() + QPointF{(p.x - middle.x) * fit, (middle.y - p.y) * fit});
        }
        return out;
    };
    const auto shown = [&](const model::ColorRgb& color) { return color.byLayer ? line : QColor{color.r, color.g, color.b}; };
    painter.save();
    for (const auto& multiline : lines) {
        const auto pieces = multiline.pieces();
        if (multiline.style.fill) {
            QPainterPath path;
            path.setFillRule(Qt::WindingFill);
            for (const auto& outline : pieces.fill) {
                path.addPolygon(polygon(outline));
                path.closeSubpath();
            }
            painter.fillPath(path, shown(*multiline.style.fill));
        }
        for (const auto& piece : pieces.lines) {
            const auto& element = multiline.style.elements[piece.element];
            const bool plain = element.linetype.isByLayer() || element.linetype == model::LinetypeId::continuous();
            painter.setPen(QPen{shown(element.color), 1.4, plain ? Qt::SolidLine : Qt::DashLine});
            painter.drawPolyline(polygon(chainOf(piece)));
        }
    }
    painter.restore();
}

} // namespace microcad::ui
