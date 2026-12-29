// CanvasWidget: the same model seen in other parts of the screen (ModelPanes).
//
// They have no state but the place they show. Everything is painted from here,
// with the view of that part put for a moment in place of this one.

#include <pongocad/ui/CanvasWidget.hpp>

#include <QPainter>
#include <QTimer>
#include <QWheelEvent>

#include <utility>

namespace pongocad::ui {

void CanvasWidget::inOther(OtherView& other, const std::function<void()>& action) {
    const auto exchange = [&] {
        std::swap(viewport_, other.viewport);
        std::swap(seenViews_, other.seen);
        std::swap(scene_, other.scene);
    };
    exchange();
    action();
    exchange();
}

void CanvasWidget::paintOther(QPainter& painter, OtherView& other) {
    const auto cursor = screenToWorld(currentMousePos_);
    const auto cursorHere = currentMousePos_;
    auto badges = std::exchange(measureBadges_, {}); // clicks are looked for here only
    inOther(other, [&] {
        currentMousePos_ = worldToScreen(cursor);
        paintsOther_ = true;
        drawSceneLayer(painter);
        drawCompared(painter);
        drawConstraints(painter);
        drawBlockParameters(painter);
        drawHoverHighlight(painter);
        drawSelectionGrips(painter);
        drawDraft(painter);
        drawActiveToolPreview(painter);
        if (prefs_.axes) {
            drawUcsIcon(painter);
        }
    });
    paintsOther_ = false;
    currentMousePos_ = cursorHere;
    measureBadges_ = std::move(badges);
    if (tool_) {
        tool_->setPickReach(viewport_.pixelsToWorld(pickReach()));
    }
}

void CanvasWidget::zoomOther(OtherView& other, const QWheelEvent& event) {
    inOther(other, [&] {
        rememberMove();
        viewport_.zoomAt(event.position(), wheelFactor(event));
        zoomTimer_->start();
    });
}

void CanvasWidget::panOther(OtherView& other, const QPointF& delta) {
    inOther(other, [&] {
        rememberMove();
        viewport_.panByScreenDelta(delta.x(), delta.y());
    });
}

void CanvasWidget::zoomOtherToExtents(OtherView& other) {
    inOther(other, [this] {
        rememberView();
        zoomExtents();
    });
    placeTextEditor();
}

void CanvasWidget::exchangeView(OtherView& other) {
    if (!request_) {
        finishTextEditing();
    }
    selectionBoxActive_ = false; // its corner is a place on the screen
    isPanning_ = false;
    hoveringViewCube_ = false;
    hoveredEntityId_.reset();
    hoveredGrip_.reset();
    sinceMoved_.invalidate();
    std::swap(viewport_, other.viewport);
    std::swap(seenViews_, other.seen);
    std::swap(scene_, other.scene);
    if (document_ != nullptr && !core::geometry::isClose(document_->viewRotation().radians(), viewport_.rotation().radians(), 1e-12)) {
        keepViewRotation();
    }
    placeTextEditor();
    update();
}

} // namespace pongocad::ui
