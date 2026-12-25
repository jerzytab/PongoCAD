#include <microcad/ui/QuickPropertiesPanel.hpp>

#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/Theme.hpp>

#include "Translated.hpp"

#include <QApplication>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace microcad::ui {

namespace {

constexpr int kGap = 14; // from the objects
constexpr int kWidth = 270;

} // namespace

QuickPropertiesPanel::QuickPropertiesPanel(QWidget* canvas) : QFrame{canvas} {
    setObjectName(QStringLiteral("quickProperties"));
    setStyleSheet(Theme::css(QStringLiteral("#quickProperties { background: %1; border: 1px solid %2; border-radius: 6px; }")
                      .arg(CadPalette::kWindowBg.name(), CadPalette::kGray5.name())));
    setCursor(Qt::ArrowCursor); // the canvas hides it
    setFocusPolicy(Qt::ClickFocus);
    setFixedWidth(kWidth);
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(10, 6, 10, 10);
    layout->setSpacing(6);
    auto* top = new QHBoxLayout;
    title_ = new QLabel{this};
    title_->setObjectName(QStringLiteral("quickPropertiesTitle"));
    title_->setStyleSheet(Theme::css(QStringLiteral("font-weight: 600;")));
    top->addWidget(title_, 1);
    auto* close = new QToolButton{this};
    close->setObjectName(QStringLiteral("quickPropertiesClose"));
    close->setAutoRaise(true);
    close->setFocusPolicy(Qt::NoFocus);
    close->setIcon(CadIcons::icon(CadIconId::PanelClose, 16));
    close->setToolTip(tl("Close until the next selection"));
    connect(close, &QToolButton::clicked, this, &QuickPropertiesPanel::close);
    top->addWidget(close);
    layout->addLayout(top);
    hide();
}

void QuickPropertiesPanel::showSheet(const core::model::Document& document, const tools::PropertySheet& sheet) {
    title_->setText(QString::fromStdString(sheet.title));
    const auto* focused = QApplication::focusWidget();
    const auto typedIn = focused != nullptr && isAncestorOf(focused) ? focused->objectName() : QString{};

    auto* old = std::exchange(rows_, new QWidget{this});
    auto* form = new QFormLayout{rows_};
    form->setContentsMargins(0, 0, 0, 0);
    form->setVerticalSpacing(4);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    for (const auto& row : sheet.rows) {
        form->addRow(new QLabel{tl(row.label), rows_}, makePropertyEditor(document, row, rows_, [this](const auto& key, const auto& value) {
                         if (onEdit_) {
                             onEdit_(key, value);
                         }
                     }));
    }
    layout()->addWidget(rows_);
    rows_->show();
    if (!typedIn.isEmpty()) { // a choice from a list is made, but Tab goes on to the next field
        auto* same = rows_->findChild<QLineEdit*>(typedIn);
        (same != nullptr ? static_cast<QWidget*>(same) : parentWidget())->setFocus();
    }
    if (old != nullptr) { // may be on the stack: an edit in it leads here
        layout()->removeWidget(old);
        old->hide();
        old->deleteLater();
    }
    adjustSize();
}

void QuickPropertiesPanel::showBeside(const QRect& objects) {
    if (isPlaced_) {
        moveInside(pos());
    } else {
        const bool fits = objects.right() + kGap + width() <= parentWidget()->width();
        moveInside({fits ? objects.right() + kGap : objects.left() - kGap - width(), objects.top()});
    }
    show();
    raise();
}

void QuickPropertiesPanel::moveInside(const QPoint& corner) {
    const auto room = parentWidget()->size() - size();
    move(std::clamp(corner.x(), 0, std::max(room.width(), 0)), std::clamp(corner.y(), 0, std::max(room.height(), 0)));
}

bool QuickPropertiesPanel::event(QEvent* event) {
    const bool done = QFrame::event(event);
    switch (event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseMove:
        case QEvent::Wheel:
        case QEvent::ContextMenu:
        case QEvent::KeyPress:
        case QEvent::KeyRelease: event->accept(); return true;
        default: return done;
    }
}

void QuickPropertiesPanel::mousePressEvent(QMouseEvent* event) {
    grabbed_ = event->position().toPoint();
}

void QuickPropertiesPanel::mouseMoveEvent(QMouseEvent* event) {
    if ((event->buttons() & Qt::LeftButton) != 0) {
        isPlaced_ = true;
        moveInside(mapToParent(event->position().toPoint() - grabbed_));
    }
}

void QuickPropertiesPanel::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        close();
    } else if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        parentWidget()->setFocus();
    }
}

void QuickPropertiesPanel::close() {
    if (auto* edit = qobject_cast<QLineEdit*>(QApplication::focusWidget()); edit != nullptr && isAncestorOf(edit)) {
        edit->setModified(false); // given up, though losing the keyboard ends the edit
    }
    parentWidget()->setFocus();
    hide();
    emit closed();
}

} // namespace microcad::ui
