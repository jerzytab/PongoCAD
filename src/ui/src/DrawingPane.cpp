#include "DrawingPane.hpp"

#include "Translated.hpp"

#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/Theme.hpp>

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>

namespace microcad::ui {

DrawingPane::DrawingPane(QWidget& canvas, QWidget* parent) : QWidget{parent} {
    auto* column = new QVBoxLayout{this};
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);

    bar_ = new QFrame{this};
    bar_->setObjectName(QStringLiteral("drawingPaneBar"));
    auto* row = new QHBoxLayout{bar_};
    row->setContentsMargins(8, 2, 4, 2);
    name_ = new QLabel{bar_};
    name_->setObjectName(QStringLiteral("drawingPaneName"));
    name_->setTextFormat(Qt::PlainText);
    name_->setMinimumWidth(1);
    row->addWidget(name_, 1);
    auto* close = new QToolButton{bar_};
    close->setObjectName(QStringLiteral("drawingPaneClose"));
    close->setAutoRaise(true);
    close->setFocusPolicy(Qt::NoFocus);
    close->setIcon(CadIcons::icon(CadIconId::PanelClose, 16));
    close->setToolTip(tl("Show only the other drawing. This one stays open in its tab."));
    connect(close, &QToolButton::clicked, this, &DrawingPane::closePressed);
    row->addWidget(close);
    bar_->hide();

    column->addWidget(bar_);
    column->addWidget(&canvas, 1);
}

void DrawingPane::setTitleShown(bool shown) { bar_->setVisible(shown); }

void DrawingPane::setTitle(const QString& name, bool active) {
    name_->setText(name);
    bar_->setStyleSheet(Theme::css(
        active ? QStringLiteral("#drawingPaneBar { background-color: #2e436e; } QLabel { color: #dfe1e5; }")
               : QStringLiteral("#drawingPaneBar { background-color: #2b2d30; } QLabel { color: #9da0a8; }")
    ));
}

} // namespace microcad::ui
