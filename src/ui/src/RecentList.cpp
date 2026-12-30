#include "RecentList.hpp"

#include "Translated.hpp"

#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/Theme.hpp>

#include <QActionGroup>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QSettings>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>

namespace pongocad::ui {

namespace {

const QString kOrderKey = QStringLiteral("files/recentOrder");
const QString kLargeKey = QStringLiteral("files/recentLargeIcons");

constexpr int kSmall = 18;
constexpr int kLarge = 28;

QToolButton* smallButton(CadIconId icon, const QString& name, const QString& tip, QWidget* parent) {
    auto* button = new QToolButton{parent};
    button->setObjectName(name);
    button->setIcon(CadIcons::icon(icon, 16));
    button->setIconSize({16, 16});
    button->setFixedSize(24, 24);
    button->setToolTip(tip);
    button->setStyleSheet(Theme::css(QStringLiteral(
        "QToolButton { background: transparent; border: none; border-radius: 4px; } QToolButton:hover { background-color: #5a5d63; }"
    )));
    button->setFocusPolicy(Qt::NoFocus);
    button->setCursor(Qt::ArrowCursor);
    return button;
}

} // namespace

CadIconId drawingIcon(const QString& path) {
    const auto format = formatForPath(toPath(path));
    return format == FileFormat::Dxf || format == FileFormat::Dwg ? CadIconId::FileDxf : CadIconId::FileDrawing;
}

RecentRow::RecentRow(const RecentDrawing& drawing, const QString& details, const RecentDrawings& source, QWidget* parent)
    : QAbstractButton{parent}, path_{drawing.path}, details_{details}, source_{source}, exists_{QFileInfo::exists(drawing.path)},
      iconSide_{details.isEmpty() ? kSmall : kLarge} {
    setText(QFileInfo{path_}.fileName());
    setIcon(CadIcons::icon(drawingIcon(path_), iconSide_));
    setToolTip(exists_ ? QDir::toNativeSeparators(path_) : tl("the file does not exist: %1").arg(QDir::toNativeSeparators(path_)));
    setAttribute(Qt::WA_Hover);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto* across = new QHBoxLayout{this};
    across->setContentsMargins(0, 0, 6, 0);
    across->setSpacing(2);
    across->addStretch();
    if (drawing.pinned) {
        auto* pin = smallButton(CadIconId::Pin, QStringLiteral("recentPin"), tl("Unpin"), this);
        connect(pin, &QToolButton::clicked, this, [this] { source_.unpin(QString{path_}); });
        across->addWidget(pin);
        pin_ = pin;
    }
    auto* dots = smallButton(CadIconId::ThreeDots, QStringLiteral("recentDots"), tl("More options"), this);
    connect(dots, &QToolButton::clicked, this, &RecentRow::showMenu);
    across->addWidget(dots);
    dots_ = dots;
    connect(this, &QAbstractButton::clicked, this, [this] {
        if (exists_) {
            source_.open(QString{path_});
        } else {
            showMenu();
        }
    });
}

void RecentRow::showMenu() {
    auto* menu = new QMenu{this};
    menu->setObjectName(QStringLiteral("recentMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    source_.fillMenu(*menu, path_);
    menu->popup(dots_->mapToGlobal(QPoint{0, dots_->height()}));
}

QSize RecentRow::sizeHint() const {
    return {200, details_.isEmpty() ? 30 : 48};
}

void RecentRow::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter{this};
    painter.setRenderHint(QPainter::Antialiasing);
    if (hasFocus() || underMouse()) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor{hasFocus() ? CadPalette::kSelection : CadPalette::kGray4});
        painter.drawRoundedRect(rect(), 4.0, 4.0);
    }
    icon().paint(&painter, QRect{8, (height() - iconSide_) / 2, iconSide_, iconSide_}, Qt::AlignCenter, exists_ ? QIcon::Normal : QIcon::Disabled);

    const int left = iconSide_ + 16;
    const int right = (pin_ != nullptr ? pin_ : dots_)->x() - 6;
    const auto write = [&](const QString& text, const QRect& place, Shade color) {
        painter.setPen(QColor{exists_ ? color : CadPalette::kGray7});
        painter.drawText(place, Qt::AlignLeft | Qt::AlignVCenter, painter.fontMetrics().elidedText(text, Qt::ElideMiddle, place.width()));
    };
    if (details_.isEmpty()) {
        write(text(), QRect{left, 0, right - left, height()}, CadPalette::kTextPrimary);
        return;
    }
    write(text(), QRect{left, 5, right - left, height() / 2 - 5}, CadPalette::kTextPrimary);
    QFont small = font();
    small.setPixelSize(11);
    painter.setFont(small);
    write(details_, QRect{left, height() / 2, right - left, height() / 2 - 5}, CadPalette::kTextMuted);
}

RecentList::RecentList(RecentDrawings source, QWidget* parent) : QWidget{parent}, source_{std::move(source)} {
    // What is changed in the menu of a drawing is seen in the list at once.
    source_.unpin = [this, unpin = source_.unpin](const QString& path) {
        unpin(path);
        fill();
    };
    source_.fillMenu = [this, fillMenu = source_.fillMenu](QMenu& menu, const QString& path) {
        fillMenu(menu, path);
        connect(&menu, &QMenu::triggered, this, &RecentList::fill, Qt::QueuedConnection);
    };
    const QSettings settings;
    order_ = static_cast<Order>(std::clamp(settings.value(kOrderKey).toInt(), 0, static_cast<int>(Order::ByType)));
    large_ = settings.value(kLargeKey).toBool();

    auto* down = new QVBoxLayout{this};
    down->setContentsMargins(8, 10, 8, 8);
    down->setSpacing(6);
    auto* top = new QHBoxLayout{};
    top->setContentsMargins(8, 0, 8, 0);
    top->setSpacing(8);
    auto* picture = new QLabel{this};
    picture->setPixmap(CadIcons::icon(CadIconId::RecentDocuments, 20).pixmap(20, 20));
    top->addWidget(picture);
    auto* heading = new QLabel{tl("Recent Documents"), this};
    heading->setStyleSheet(Theme::css(QStringLiteral("color: %1; font-weight: bold;").arg(CadPalette::kTextPrimary.name())));
    top->addWidget(heading, 1);
    down->addLayout(top);
    down->addWidget(choices());
    rows_ = new QVBoxLayout{};
    rows_->setSpacing(1);
    down->addLayout(rows_);
    down->addStretch();
    fill();
}

QWidget* RecentList::choices() {
    auto* bar = new QWidget{this};
    auto* across = new QHBoxLayout{bar};
    across->setContentsMargins(4, 0, 4, 0);
    across->setSpacing(6);
    const auto button = [&](const char* name) {
        auto* out = new QToolButton{bar};
        out->setObjectName(QLatin1String{name});
        out->setPopupMode(QToolButton::InstantPopup);
        out->setFocusPolicy(Qt::NoFocus);
        out->setMenu(new QMenu{out});
        out->setStyleSheet(QStringLiteral(
            "QToolButton { padding: 4px 18px 4px 4px; } QToolButton::menu-indicator { subcontrol-origin: border; subcontrol-position: center right; right: 5px; }"
        ));
        across->addWidget(out);
        return out;
    };
    const auto choice = [this](const QToolButton& of, QActionGroup& group, const QString& text, bool chosen, auto choose) {
        auto* action = of.menu()->addAction(text);
        action->setCheckable(true);
        action->setChecked(chosen);
        group.addAction(action);
        connect(action, &QAction::triggered, this, [this, choose] {
            choose();
            fill();
        });
    };

    auto* order = button("recentOrder");
    auto* orders = new QActionGroup{order};
    for (const auto& [value, text] : {
             std::pair{Order::AsListed, tl("By Ordered List")}, std::pair{Order::ByName, tl("By Name")},
             std::pair{Order::ByDate, tl("By Date Changed")}, std::pair{Order::BySize, tl("By Size")}, std::pair{Order::ByType, tl("By Type")},
         }) {
        if (value == order_) {
            order->setText(text);
        }
        choice(*order, *orders, text, value == order_, [this, order, value, text] {
            order_ = value;
            order->setText(text);
            QSettings{}.setValue(kOrderKey, static_cast<int>(value));
        });
    }
    auto* look = button("recentLook");
    look->setIcon(CadIcons::icon(CadIconId::ViewAsList, 16));
    look->setToolTip(tl("Size of the icons"));
    auto* looks = new QActionGroup{look};
    for (const auto& [large, text] : {std::pair{false, tl("Small Icons")}, std::pair{true, tl("Large Icons with the Folder")}}) {
        choice(*look, *looks, text, large == large_, [this, large] {
            large_ = large;
            QSettings{}.setValue(kLargeKey, large);
        });
    }
    across->addStretch();
    return bar;
}

std::vector<RecentDrawing> RecentList::ordered(std::vector<RecentDrawing> drawings, Order order) {
    const auto name = [](const RecentDrawing& d) { return QFileInfo{d.path}.fileName().toLower(); };
    const auto type = [](const RecentDrawing& d) { return QFileInfo{d.path}.suffix().toLower(); };
    switch (order) {
        case Order::AsListed: break;
        case Order::ByName: std::ranges::stable_sort(drawings, {}, name); break;
        case Order::ByDate: std::ranges::stable_sort(drawings, std::ranges::greater{}, [](const RecentDrawing& d) { return QFileInfo{d.path}.lastModified(); }); break;
        case Order::BySize: std::ranges::stable_sort(drawings, std::ranges::greater{}, [](const RecentDrawing& d) { return QFileInfo{d.path}.size(); }); break;
        case Order::ByType: std::ranges::stable_sort(drawings, {}, type); break;
    }
    // Pinned drawings stay at the top in every order.
    std::ranges::stable_partition(drawings, &RecentDrawing::pinned);
    return drawings;
}

void RecentList::fill() {
    for (auto* row : std::exchange(shown_, {})) {
        rows_->removeWidget(row);
        row->hide();
        row->deleteLater(); // may be the one clicked
    }
    for (const auto& drawing : ordered(source_.items(), order_)) {
        const auto folder = QDir::toNativeSeparators(QFileInfo{drawing.path}.absolutePath());
        auto* row = new RecentRow{drawing, large_ ? folder : QString{}, source_, this};
        rows_->addWidget(row);
        shown_.push_back(row);
    }
    if (shown_.empty()) {
        auto* nothing = new QLabel{tl("Drawings that you open or save will be listed here."), this};
        nothing->setWordWrap(true);
        nothing->setStyleSheet(Theme::css(QStringLiteral("color: %1; padding: 8px;").arg(CadPalette::kTextMuted.name())));
        rows_->addWidget(nothing);
        shown_.push_back(nothing);
    }
}

} // namespace pongocad::ui
