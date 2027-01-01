#include "DrawingView.hpp"

#include <pongocad/core/model/Layout.hpp>
#include <pongocad/ui/CanvasColors.hpp>
#include <pongocad/ui/EntityPainter.hpp>

#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <cmath>
#include <utility>

namespace pongocad::ui {

namespace model = core::model;

DrawingView::DrawingView(const char* name, Told told, QWidget* parent) : QWidget{parent}, told_{std::move(told)} {
    setObjectName(QLatin1String{name});
    setMinimumSize(80, 80);
    setCursor(Qt::OpenHandCursor);
    setAttribute(Qt::WA_OpaquePaintEvent);
}

void DrawingView::see(Seen seen) {
    seen_ = std::move(seen);
    drawAnew();
}

void DrawingView::drawAnew() {
    picture_ = {};
    update();
}

void DrawingView::follow(const DrawingView& moved) {
    view_ = moved.view_;
    view_.resizeAroundMiddle(size());
    drawAnew();
}

void DrawingView::paintEvent(QPaintEvent*) {
    const qreal dpr = devicePixelRatioF();
    const QSize wanted = (QSizeF{size()} * dpr).toSize();
    if (picture_.size() != wanted) {
        picture_ = QPixmap{wanted};
        picture_.setDevicePixelRatio(dpr);
        QPainter into{&picture_};
        draw(into);
    }
    QPainter{this}.drawPixmap(0, 0, picture_);
}

void DrawingView::resizeEvent(QResizeEvent*) {
    view_.resizeAroundMiddle(size());
    told_.resized();
}

void DrawingView::wheelEvent(QWheelEvent* event) {
    constexpr double kNotch = 120.0;
    constexpr double kStep = 1.2;
    view_.zoomAt(event->position(), std::pow(kStep, event->angleDelta().y() / kNotch));
    drawAnew();
    told_.moved();
    event->accept();
}

void DrawingView::mousePressEvent(QMouseEvent* event) {
    from_ = event->position();
    setCursor(Qt::ClosedHandCursor);
}

void DrawingView::mouseMoveEvent(QMouseEvent* event) {
    if (event->buttons() == Qt::NoButton) {
        return;
    }
    const auto by = event->position() - std::exchange(from_, event->position());
    view_.panByScreenDelta(by.x(), by.y());
    drawAnew();
    told_.moved();
}

void DrawingView::mouseReleaseEvent(QMouseEvent*) { setCursor(Qt::OpenHandCursor); }

void DrawingView::mouseDoubleClickEvent(QMouseEvent*) { told_.wantsAll(); }

void DrawingView::draw(QPainter& painter) {
    const auto* layout = seen_.document != nullptr ? seen_.document->findLayout(seen_.space) : nullptr;
    const bool onPaper = layout != nullptr;
    const auto defaults = DefaultCanvasColors::load();
    const auto ground = seen_.document != nullptr ? CanvasColors::of(seen_.document->project(), defaults).background : CanvasColors::of({}, defaults).background;
    painter.fillRect(rect(), ground);
    if (seen_.document == nullptr) {
        return;
    }
    if (onPaper) {
        const auto sheet = layout->sheet();
        painter.fillRect(QRectF{view_.worldToScreen(sheet.min), view_.worldToScreen(sheet.max)}.normalized(), Qt::white);
    }
    DrawStyle style;
    style.background = ground;
    style.onPaper = onPaper;
    const EntityPainter objects{*seen_.document, view_, glyphs_, style};
    painter.setRenderHint(QPainter::Antialiasing);
    objects.drawSpace(painter, seen_.space);
    if (seen_.marked.empty()) {
        return;
    }
    QColor veil = onPaper ? QColor{Qt::white} : ground;
    constexpr int kVeil = 130;
    veil.setAlpha(kVeil);
    painter.fillRect(rect(), veil);
    const auto visible = view_.visibleWorldBounds();
    for (const auto& [id, color] : seen_.marked) {
        const auto* entity = seen_.document->findEntity(id);
        if (entity != nullptr && entity->space == seen_.space && model::searchBounds(entity->geometry).intersects(visible)) {
            constexpr double kWidth = 2.0;
            objects.drawShape(painter, entity->geometry, QPen{color, kWidth});
        }
    }
}

} // namespace pongocad::ui
