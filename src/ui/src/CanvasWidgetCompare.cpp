// CanvasWidget: the differences between two drawings, in colours over a paler drawing.

#include <pongocad/ui/CanvasWidget.hpp>

#include <QPainter>

#include <utility>

namespace pongocad::ui {

ComparedLook::Colors ComparedLook::colors(bool otherIsNewer) {
    const QColor added{0x4c, 0xaf, 0x50};
    const QColor removed{0xe5, 0x5b, 0x5b};
    return {otherIsNewer ? added : removed, otherIsNewer ? removed : added, QColor{0xe8, 0xa3, 0x1c}};
}

void CanvasWidget::setComparedLook(std::optional<ComparedLook> look) {
    comparedLook_ = std::move(look);
    compared_ = {};
    update();
}

void CanvasWidget::dropPastChange() {
    if (showsPastChange()) {
        setComparedLook(std::nullopt);
        emit pastChangeDropped();
    }
}

void CanvasWidget::drawCompared(QPainter& painter) {
    if (!comparedLook_ || document_ == nullptr || (comparedLook_->here && comparedLook_->spaceShown != space_)) {
        return;
    }
    if (paintsOther_) { // the picture is kept for the view of this widget only
        drawDifferences(painter);
        return;
    }
    const qreal dpr = devicePixelRatioF();
    const QSize size = (paintedRect().size() * dpr).toSize();
    const ComparedPicture::Key key{document_->revision(), viewport_.revision(), space_.value};
    if (compared_.key != key || compared_.picture.size() != size) {
        compared_.picture = QPixmap{size};
        compared_.picture.setDevicePixelRatio(dpr);
        compared_.picture.fill(Qt::transparent);
        QPainter into{&compared_.picture};
        drawDifferences(into);
        compared_.key = key;
    }
    painter.drawPixmap(0, 0, compared_.picture);
}

void CanvasWidget::drawDifferences(QPainter& painter) const {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    QColor veil = isPaperSpace() ? QColor{Qt::white} : colors().background;
    constexpr int kVeil = 175;
    veil.setAlpha(kVeil);
    painter.fillRect(paintedRect(), veil);

    DrawStyle style;
    style.lineweights = prefs_.lineweights;
    style.background = colors().background;
    style.onPaper = isPaperSpace();
    const auto& past = comparedLook_->here;
    const auto& document = past ? *past : *document_;
    const auto space = past ? comparedLook_->spaceOfBoth : space_;
    const auto here = past ? EntityPainter{*past, viewport_, glyphs_, style} : entityPainter();
    const EntityPainter there{*comparedLook_->other, viewport_, glyphs_, style};
    const auto drawAll = [&](const EntityPainter& with, const core::model::Document& from, const std::vector<core::model::EntityId>& ids, const QPen& pen) {
        const auto seen = viewport_.visibleWorldBounds();
        for (const auto id : ids) {
            const auto* entity = from.findEntity(id);
            if (entity != nullptr && entity->space == space && with.isLayerShown(*entity) && core::model::searchBounds(entity->geometry).intersects(seen)) {
                with.drawShape(painter, entity->geometry, pen);
            }
        }
    };
    constexpr double kWidth = 2.0;
    const auto colors = ComparedLook::colors(comparedLook_->otherIsNewer);
    // How the changed ones were before is dashed and paler.
    QColor pale = colors.changed;
    pale.setAlpha(150);
    const QPen before{pale, 1.0, Qt::DashLine};
    const QPen after{colors.changed, kWidth};
    const bool newer = comparedLook_->otherIsNewer;
    drawAll(here, document, comparedLook_->changedHere, newer ? before : after);
    drawAll(there, *comparedLook_->other, comparedLook_->changedThere, newer ? after : before);
    drawAll(here, document, comparedLook_->onlyHere, QPen{colors.here, kWidth});
    drawAll(there, *comparedLook_->other, comparedLook_->onlyThere, QPen{colors.there, kWidth});
    painter.restore();
}

} // namespace pongocad::ui
