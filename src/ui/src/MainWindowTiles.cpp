// MainWindow: two drawings seen at once.
//
// Everything works on canvasWidget_, so there is still one drawing being worked
// on. The other one is shown by a canvas of its own, straight from drawings_,
// and becomes the first after a click; the panes then change places, so that
// both drawings stay where they were on the screen.

#include <pongocad/ui/MainWindow.hpp>

#include <pongocad/ui/CanvasWidget.hpp>

#include "DrawingPane.hpp"
#include "ModelPanes.hpp"
#include "Translated.hpp"

#include <QApplication>
#include <QMouseEvent>
#include <QSplitter>
#include <QTimer>

#include <functional>
#include <utility>

namespace pongocad::ui {

namespace {

/// Lets the wheel and the middle button move the view of a canvas; any other
/// press only says that its drawing was chosen.
class LookOnly final : public QObject {
public:
    LookOnly(CanvasWidget& canvas, std::function<void()> chosen) : QObject{&canvas}, chosen_{std::move(chosen)} {
        canvas.installEventFilter(this);
        canvas.setFocusPolicy(Qt::NoFocus);
        canvas.setCursor(Qt::ArrowCursor);
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        switch (event->type()) {
            case QEvent::MouseButtonPress:
                if (static_cast<QMouseEvent*>(event)->button() == Qt::MiddleButton) {
                    return false;
                }
                chosen_();
                return true;
            case QEvent::MouseMove:
                return !static_cast<QMouseEvent*>(event)->buttons().testFlag(Qt::MiddleButton);
            case QEvent::MouseButtonRelease:
                if (static_cast<QMouseEvent*>(event)->button() == Qt::MiddleButton) {
                    watched->removeEventFilter(this);
                    QApplication::sendEvent(watched, event);
                    QEvent left{QEvent::Leave}; // no crosshair stays behind
                    QApplication::sendEvent(watched, &left);
                    watched->installEventFilter(this);
                    static_cast<QWidget*>(watched)->setCursor(Qt::ArrowCursor);
                }
                return true;
            case QEvent::MouseButtonDblClick:
            case QEvent::ContextMenu:
            case QEvent::KeyPress:
            case QEvent::ShortcutOverride:
                return true;
            default:
                return false;
        }
    }

private:
    std::function<void()> chosen_;
};

} // namespace

QWidget* MainWindow::createDrawingPanes(QWidget* parent) {
    panes_ = new QSplitter{parent};
    panes_->setObjectName(QStringLiteral("drawingPanes"));
    panes_->setChildrenCollapsible(false);
    panes_->setHandleWidth(4);
    modelPanes_ = new ModelPanes{*canvasWidget_, panes_};
    modelPanes_->setObjectName(QStringLiteral("modelPanes"));
    connect(canvasWidget_, &CanvasWidget::modelDivisionRequested, modelPanes_, &ModelPanes::divide);
    connect(modelPanes_, &ModelPanes::divisionChanged, this, [this] {
        keepScreenParts();
        updateDocumentTitle(); // it is a change to be saved
    });
    pane_ = new DrawingPane{*modelPanes_, panes_};
    panes_->addWidget(pane_);
    connect(pane_, &DrawingPane::closePressed, this, [this] {
        switchToDrawingTab(sideDrawing_);
        tileDrawings(std::nullopt);
    });
    return panes_;
}

void MainWindow::toggleTiling(Qt::Orientation way) {
    if (drawings_.size() < 2) {
        appendHistory(tl("Open a second drawing first."));
        return;
    }
    tileDrawings(tiling_ == way ? std::nullopt : std::optional{way});
}

void MainWindow::tileDrawings(std::optional<Qt::Orientation> way) {
    const bool begins = way && way != tiling_;
    canvasWidget_->setMiddleKept(true);
    tiling_ = way;
    showSideDrawing();
    if (begins && sidePane_ != nullptr) {
        panes_->setSizes({1000, 1000}); // equal parts
    }
    giveKeyboardToDrawing();
}

void MainWindow::showSideDrawing() {
    detachSideDrawing();
    const int count = static_cast<int>(drawings_.size());
    if (count < 2 || activeDocTabIndex_ < 0) {
        tiling_.reset();
    }
    if (!tiling_) {
        if (sideDrawing_ >= 0) {
            // The layouts settle only after this.
            QTimer::singleShot(0, this, [this] { canvasWidget_->setMiddleKept(tiling_.has_value()); });
        }
        sideDrawing_ = -1;
        pane_->setTitleShown(false);
        if (sidePane_ != nullptr) {
            sidePane_->hide();
        }
        return;
    }
    if (sidePane_ == nullptr) {
        sideCanvas_ = new CanvasWidget;
        sideCanvas_->setObjectName(QStringLiteral("sideCanvas"));
        sideCanvas_->setPreferences(savedPreferences_);
        sideCanvas_->setMiddleKept(true);
        sidePane_ = new DrawingPane{*sideCanvas_, panes_};
        panes_->addWidget(sidePane_);
        panes_->setStretchFactor(0, 1);
        panes_->setStretchFactor(1, 1);
        connect(sidePane_, &DrawingPane::closePressed, this, [this] { tileDrawings(std::nullopt); });
        new LookOnly{*sideCanvas_, [this] {
            // Not during the press: the canvas is about to change its place.
            QMetaObject::invokeMethod(this, [this] { switchToDrawingTab(sideDrawing_); }, Qt::QueuedConnection);
        }};
    }
    if (sideDrawing_ < 0 || sideDrawing_ >= count || sideDrawing_ == activeDocTabIndex_) {
        sideDrawing_ = activeDocTabIndex_ + 1 < count ? activeDocTabIndex_ + 1 : activeDocTabIndex_ - 1;
    }
    auto& parked = drawings_[static_cast<std::size_t>(sideDrawing_)];
    sideCanvas_->setDocumentAndUndoStack(&parked.document, &parked.undo);
    sideCanvas_->setViews(parked.views);
    sideAttached_ = true;
    panes_->setOrientation(*tiling_);
    pane_->setTitleShown(true);
    sidePane_->setTitleShown(true);
    sidePane_->show();
    showPaneTitles();
}

void MainWindow::detachSideDrawing() {
    if (!std::exchange(sideAttached_, false)) {
        return;
    }
    drawings_[static_cast<std::size_t>(sideDrawing_)].views = sideCanvas_->views();
    sideCanvas_->setDocumentAndUndoStack(nullptr, nullptr);
}

void MainWindow::swapPanes() {
    const auto sizes = panes_->sizes();
    panes_->insertWidget(0, panes_->widget(1));
    panes_->setSizes(sizes);
}

void MainWindow::showPaneTitles() {
    if (!sideAttached_ || activeDocTabIndex_ < 0) {
        return;
    }
    const auto title = [this](int docIndex) {
        return drawingName(docIndex) + (isDrawingModified(docIndex) ? QStringLiteral("*") : QString{});
    };
    pane_->setTitle(title(activeDocTabIndex_), true);
    sidePane_->setTitle(title(sideDrawing_), false);
    sideCanvas_->update();
}

} // namespace pongocad::ui
