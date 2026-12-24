// CanvasWidget painting: constraints, and dimensions of the block being edited.

#include <microcad/core/model/BlockTies.hpp>
#include <microcad/ui/CanvasWidget.hpp>

#include "Translated.hpp"

#include <QLineF>
#include <QPainter>
#include <QPen>
#include <QPolygonF>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>
#include <utility>
#include <vector>

namespace microcad::ui {

namespace {

namespace model = core::model;
using Tie = model::ConstraintKind;
using Spot = model::ConstraintSpot;

const QColor kColour{0x4e, 0xc9, 0xb0};

/// What the constraint is, drawn around 0,0 in a square of 12.
void drawSign(QPainter& painter, Tie kind) {
    const auto line = [&](double x1, double y1, double x2, double y2) { painter.drawLine(QPointF{x1, y1}, QPointF{x2, y2}); };
    switch (kind) {
        case Tie::Horizontal: line(-5, 0, 5, 0); break;
        case Tie::Vertical: line(0, -5, 0, 5); break;
        case Tie::Parallel:
            line(-4, 4, 0, -4);
            line(0, 4, 4, -4);
            break;
        case Tie::Perpendicular:
            line(-5, 4, 5, 4);
            line(0, 4, 0, -5);
            break;
        case Tie::Collinear:
            line(-5, 4, -1, 1);
            line(1, -1, 5, -4);
            break;
        case Tie::Tangent:
            line(-5, 4, 5, 4);
            painter.drawEllipse(QPointF{0, 0}, 3.5, 3.5);
            break;
        case Tie::Concentric:
            painter.drawEllipse(QPointF{0, 0}, 5.0, 5.0);
            painter.drawEllipse(QPointF{0, 0}, 2.0, 2.0);
            break;
        case Tie::Equal:
            line(-4, -2, 4, -2);
            line(-4, 2, 4, 2);
            break;
        case Tie::Fixed: // a padlock
            painter.drawRect(QRectF{-4, -1, 8, 6});
            painter.drawArc(QRectF{-3, -6, 6, 9}, 0, 180 * 16);
            break;
        case Tie::Coincident:
            line(-5, 5, 0, 0);
            line(0, 0, 5, 5);
            painter.drawEllipse(QPointF{0, 0}, 1.5, 1.5);
            break;
    }
}

/// Where the sign of a line or a curve goes: its middle.
core::geometry::Vec2 middleOf(const model::Entity& entity, const model::ConstraintPlace& place) {
    if (const auto middle = model::pointAt(entity, {place.object, place.part, Spot::Middle})) {
        return *middle;
    }
    if (const auto* arc = std::get_if<core::geometry::Arc>(&entity.geometry)) {
        return arc->center + core::geometry::Vec2{arc->radius, 0.0}.rotated(arc->midAngle());
    }
    const auto box = entity.boundingBox();
    return {(box.min.x + box.max.x) / 2.0, box.max.y};
}

} // namespace

void CanvasWidget::drawConstraints(QPainter& painter) const {
    if (document_ == nullptr || document_->ties().constraints.empty()) {
        return;
    }
    const bool isBlock = document_->blockBehavior() != nullptr;
    if (!isBlock && !constraintsShown_) {
        return;
    }
    const auto isSeen = [&](const model::Entity& entity) {
        const auto* layer = document_->findLayer(entity.layerId);
        if (entity.space != document_->currentSpace() || layer == nullptr || !layer->visible || layer->frozen) {
            return false;
        }
        // Signs would cover a drawing seen from afar.
        constexpr double kLeast = 24.0;
        const auto box = entity.boundingBox();
        return isBlock || QLineF{worldToScreen(box.min), worldToScreen(box.max)}.length() >= kLeast;
    };
    const QRectF screen = QRectF{rect()}.adjusted(-20.0, -20.0, 20.0, 20.0);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    std::vector<QRectF> taken; // signs do not cover each other
    std::set<std::pair<Tie, std::pair<std::uint64_t, std::uint32_t>>> told; // an object equal to three others has one sign
    for (const auto& constraint : document_->ties().constraints) {
        const bool isPoint = constraint.kind == Tie::Coincident && constraint.places[0].spot != Spot::Curve && constraint.places[1].spot != Spot::Curve;
        for (const auto& place : constraint.places) {
            const auto* entity = document_->findEntity(place.object);
            if (entity == nullptr || !isSeen(*entity)) {
                continue;
            }
            const auto point = model::pointAt(*entity, place);
            const QPointF at = worldToScreen(point ? *point : middleOf(*entity, place));
            if (!screen.contains(at)) {
                continue;
            }
            if (isPoint) { // one small square says it
                painter.setPen(Qt::NoPen);
                painter.setBrush(kColour);
                painter.drawRect(QRectF{at - QPointF{3.0, 3.0}, QSizeF{6.0, 6.0}});
                break;
            }
            if (!point && !told.insert({constraint.kind, {place.object.value, place.part}}).second) {
                continue;
            }
            constexpr double kSide = 16.0;
            QRectF box{at + QPointF{4.0, 6.0}, QSizeF{kSide, kSide}};
            while (std::ranges::any_of(taken, [&](const QRectF& other) { return other.intersects(box); })) {
                box.translate(kSide + 2.0, 0.0);
            }
            taken.push_back(box);
            painter.setPen(QPen{QColor{0x4e, 0xc9, 0xb0, 150}, 1.0});
            painter.setBrush(QColor{0x2b, 0x2d, 0x30, 230});
            painter.drawRoundedRect(box, 3.0, 3.0);
            painter.save();
            painter.translate(box.center());
            painter.setPen(QPen{kColour, 1.4});
            painter.setBrush(Qt::NoBrush);
            drawSign(painter, constraint.kind);
            painter.restore();
        }
    }
    painter.restore();
}

void CanvasWidget::drawBlockMeasure(QPainter& painter, const model::BlockParameter& parameter) const {
    const auto& measure = *parameter.measure;
    const bool isAngle = measure.kind == model::MeasureKind::Angle;
    const double value = parameter.drawnValue().x;
    const auto text = (parameter.formula.empty() ? QStringLiteral("%1 = %2") : QStringLiteral("fx: %1 = %2")).arg(
        QString::fromStdString(parameter.name),
        QString::fromStdString(isAngle ? model::formatSpan(document_->units(), value) : model::formatLength(document_->units(), value))
    );
    QPointF from = worldToScreen(parameter.start);
    QPointF to = worldToScreen(parameter.end);
    const QLineF line{from, to};
    if (line.length() < 1.0) {
        return;
    }
    painter.setPen(QPen{kColour, 1.2});
    const auto arrow = [&](const QPointF& tip, const QPointF& along) {
        const QPointF across{-along.y(), along.x()};
        painter.setBrush(kColour);
        painter.drawPolygon(QPolygonF{{tip, tip - along * 9.0 + across * 3.0, tip - along * 9.0 - across * 3.0}});
        painter.setBrush(Qt::NoBrush);
    };
    if (isAngle) {
        const double radius = std::min(line.length(), 46.0);
        const double end = std::atan2(from.y() - to.y(), to.x() - from.x()); // counterclockwise, as in the drawing
        constexpr double kStep = 180.0 * 16.0 / std::numbers::pi;
        painter.setBrush(Qt::NoBrush);
        painter.drawArc(QRectF{from - QPointF{radius, radius}, from + QPointF{radius, radius}}, qRound(end * kStep), qRound(-measure.angle * kStep));
        const double middle = end - measure.angle / 2.0;
        drawDimensionBadge(painter, from + QPointF{std::cos(middle), -std::sin(middle)} * (radius + 8.0), text, false);
        return;
    }
    const QPointF along{line.dx() / line.length(), line.dy() / line.length()};
    const bool isRound = measure.kind == model::MeasureKind::Radius || measure.kind == model::MeasureKind::Diameter;
    if (!isRound) { // aside, away from the middle of the block
        QPointF across{-along.y(), along.x()};
        core::geometry::BoundingBox box;
        for (const auto& entity : document_->entities()) {
            box.expandToInclude(entity.boundingBox());
        }
        const QPointF outwards = line.center() - worldToScreen(box.center());
        if (QPointF::dotProduct(outwards, across) < 0.0) {
            across = -across;
        }
        constexpr double kAside = 26.0;
        for (auto* end : {&from, &to}) {
            painter.drawLine(*end + across * 4.0, *end + across * (kAside + 5.0));
            *end += across * kAside;
        }
        arrow(from, -along);
    } else if (measure.kind == model::MeasureKind::Diameter) {
        arrow(from, -along);
    }
    painter.drawLine(from, to);
    arrow(to, along);
    drawDimensionBadge(painter, (isRound ? to : (from + to) / 2.0) + QPointF{8.0, -10.0}, text, false);
}

} // namespace microcad::ui
