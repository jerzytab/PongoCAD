#include "TitleBar.hpp"

#include "Translated.hpp"
#include "WindowFrame.hpp"

#include <pongocad/ui/Theme.hpp>

#include <QAbstractButton>
#include <QEvent>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMainWindow>
#include <QPainter>

#include <algorithm>

namespace pongocad::ui {

namespace {

constexpr int kHeight = 34;
constexpr int kButtonWidth = 46;
constexpr int kGap = 12; ///< around the title
constexpr Shade kBack{0xff2b2d30};
constexpr Shade kHovered{0xff3d3f44};
constexpr QColor kClose{0xc4, 0x2b, 0x1c};
constexpr Shade kText{0xffdfe1e5};
constexpr Shade kInactive{0xff868a91};

/// Minimize, maximize or close, drawn as Windows does.
class WindowButton final : public QAbstractButton {
public:
    enum class Kind { Minimize, Maximize, Close };

    WindowButton(Kind kind, const QString& tip, QWidget* parent) : QAbstractButton{parent}, kind_{kind} {
        setToolTip(tip);
        setAccessibleName(tip);
        setFixedSize(kButtonWidth, kHeight);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover);
    }

protected:
    void paintEvent(QPaintEvent* /*event*/) override {
        QPainter painter{this};
        if (underMouse()) {
            painter.fillRect(rect(), kind_ == Kind::Close ? kClose : kHovered);
        }
        painter.setPen(QPen{QColor{window()->isActiveWindow() || underMouse() ? kText : kInactive}, 1.0});
        QRect box{0, 0, 9, 9};
        box.moveCenter(rect().center());
        switch (kind_) {
            case Kind::Minimize:
                painter.drawLine(box.left(), box.center().y(), box.right() + 1, box.center().y());
                break;
            case Kind::Maximize:
                if (window()->isMaximized()) {
                    painter.drawRect(box.adjusted(0, 2, -2, 0));
                    painter.drawPolyline(QPolygon{{box.left() + 2, box.top() + 2}, {box.left() + 2, box.top()}, {box.right() + 1, box.top()},
                                                  {box.right() + 1, box.bottom() - 1}, {box.right() - 1, box.bottom() - 1}});
                } else {
                    painter.drawRect(box);
                }
                break;
            case Kind::Close:
                painter.setRenderHint(QPainter::Antialiasing);
                painter.drawLine(box.topLeft(), box.bottomRight() + QPoint{1, 1});
                painter.drawLine(box.topRight() + QPoint{1, 0}, box.bottomLeft() + QPoint{0, 1});
                break;
        }
    }

private:
    Kind kind_;
};

} // namespace

TitleBar::TitleBar(QMainWindow& window, QWidget* tools, QWidget* search)
    : QWidget{&window}, window_{window}, tools_{tools}, search_{search} {
    setObjectName(QStringLiteral("titleBar"));
    setFixedHeight(kHeight);
    auto* layout = new QHBoxLayout{this};
    layout->setContentsMargins(4, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(tools);
    layout->addStretch(1);
    layout->addWidget(search);
    if (hasOwnFrame()) {
        addWindowButtons();
    }
    window.installEventFilter(this);
}

void TitleBar::addWindowButtons() {
    using Kind = WindowButton::Kind;
    const auto add = [this](Kind kind, const QString& tip) {
        auto* button = new WindowButton{kind, tip, this};
        layout()->addWidget(button);
        return button;
    };
    connect(add(Kind::Minimize, tl("Minimize")), &QAbstractButton::clicked, &window_, &QWidget::showMinimized);
    maximize_ = add(Kind::Maximize, tl("Maximize"));
    connect(maximize_, &QAbstractButton::clicked, &window_, [this] {
        if (window_.isMaximized()) {
            window_.showNormal();
        } else {
            window_.showMaximized();
        }
    });
    connect(add(Kind::Close, tl("Close")), &QAbstractButton::clicked, &window_, &QWidget::close);
}

QString TitleBar::title() const {
    auto out = window_.windowTitle();
    out.replace(QStringLiteral("[*]"), window_.isWindowModified() ? QStringLiteral("*") : QString{});
    if (const auto dash = out.indexOf(QStringLiteral(" - ")); dash >= 0) {
        out.replace(dash, 3, QStringLiteral("    "));
    }
    return out;
}

bool TitleBar::isCaption(const QPoint& point) const {
    if (!rect().contains(point)) {
        return false;
    }
    const auto* at = childAt(point);
    return qobject_cast<const QAbstractButton*>(at) == nullptr && qobject_cast<const QLineEdit*>(at) == nullptr;
}

std::optional<qintptr> TitleBar::frameAnswer(void* message) const {
    if (!hasOwnFrame()) {
        return std::nullopt;
    }
    return ui::frameAnswer(window_, message, [this](const QPoint& point) { return isCaption(mapFrom(&window_, point)); });
}

void TitleBar::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter{this};
    painter.fillRect(rect(), kBack);
    if (!hasOwnFrame()) {
        return; // the system shows the title
    }
    const int left = tools_->geometry().right() + kGap;
    const int right = search_->geometry().left() - kGap;
    if (right <= left) {
        return;
    }
    const auto text = painter.fontMetrics().elidedText(title(), Qt::ElideMiddle, right - left);
    const int width = painter.fontMetrics().horizontalAdvance(text);
    // In the middle of the window, unless something is there.
    const int x = std::clamp((this->width() - width) / 2, left, std::max(left, right - width));
    painter.setPen(window_.isActiveWindow() ? kText : kInactive);
    painter.drawText(QRect{x, 0, width + 1, height()}, Qt::AlignVCenter | Qt::AlignLeft, text);
}

bool TitleBar::eventFilter(QObject* watched, QEvent* event) {
    if (watched == &window_) {
        switch (event->type()) {
            case QEvent::Show:
                if (hasOwnFrame()) {
                    refreshFrame(window_);
                }
                break;
            case QEvent::WindowStateChange:
                if (maximize_ != nullptr) {
                    maximize_->setToolTip(window_.isMaximized() ? tl("Restore Down") : tl("Maximize"));
                }
                [[fallthrough]];
            case QEvent::WindowTitleChange:
            case QEvent::ModifiedChange:
            case QEvent::ActivationChange:
                update();
                break;
            default:
                break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace pongocad::ui
