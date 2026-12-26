#include "DockTitle.hpp"

#include "Translated.hpp"

#include <pongocad/ui/Theme.hpp>

#include <pongocad/ui/CadIcons.hpp>

#include <QDockWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QShowEvent>
#include <QToolButton>

namespace pongocad::ui {

namespace {

constexpr Shade kEdge{0xff6f737a};

} // namespace

DockTitle::DockTitle(QDockWidget& panel) : QWidget{&panel}, panel_{panel} {
    auto* row = new QHBoxLayout{this};
    row->setContentsMargins(8, 3, 4, 3);
    row->setSpacing(2);
    auto* title = new QLabel{panel.windowTitle(), this};
    title->setTextFormat(Qt::PlainText);
    title->setMinimumWidth(0);
    connect(&panel, &QDockWidget::windowTitleChanged, title, &QLabel::setText);
    row->addWidget(title, 1);
    const auto add = [&](const char* name) {
        auto* button = new QToolButton{this};
        button->setObjectName(QString::fromLatin1(name));
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setIconSize({16, 16});
        row->addWidget(button);
        return button;
    };
    place_ = add("panelPlace");
    connect(place_, &QToolButton::clicked, &panel, [&panel] { panel.setFloating(!panel.isFloating()); });
    auto* close = add("panelClose");
    close->setIcon(CadIcons::icon(CadIconId::PanelClose, 16));
    close->setToolTip(tl("Close"));
    connect(close, &QToolButton::clicked, &panel, &QDockWidget::close);
    connect(&panel, &QDockWidget::topLevelChanged, this, &DockTitle::showState);
    panel.installEventFilter(this);
    showState();
}

void DockTitle::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    showState();
}

bool DockTitle::eventFilter(QObject* watched, QEvent* event) {
    if (watched == &panel_ && event->type() == QEvent::Paint && panel_.isFloating()) {
        QPainter painter{&panel_};
        painter.setPen(kEdge);
        painter.drawRect(panel_.rect().adjusted(0, 0, -1, -1));
    }
    return QWidget::eventFilter(watched, event);
}

void DockTitle::showState() {
    const bool floating = panel_.isFloating();
    panel_.setContentsMargins(floating ? QMargins{1, 1, 1, 1} : QMargins{});
    place_->setIcon(CadIcons::icon(floating ? CadIconId::PanelDock : CadIconId::PanelUndock, 16));
    place_->setToolTip(floating ? tl("Dock the panel where it was. You can also drag its title bar to a side of the window.") : tl("Undock the panel"));
}

} // namespace pongocad::ui
