#include <microcad/ui/LayerCombo.hpp>

#include "LayerIcons.hpp"

#include <QAbstractItemView>
#include <QApplication>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QToolTip>
#include <algorithm>
#include <array>
#include <utility>

namespace microcad::ui {

namespace {

using core::model::Layer;
using Cell = LayerCombo::Cell;

constexpr std::array kCells{Cell::On, Cell::Freeze, Cell::ViewFreeze, Cell::Lock, Cell::Color};
constexpr int kCellWidth = 21;
constexpr int kCellsWidth = kCellWidth * static_cast<int>(kCells.size());
constexpr int kLeft = 4;
constexpr int kRowHeight = 22;

void paintCells(QPainter& painter, const QRect& area, const Layer& layer, std::optional<bool> frozenInView) {
    QRect cell{area.left(), area.top(), kCellWidth, area.height()};
    for (const QIcon& icon : {bulbIcon(layer.visible), freezeIcon(layer.frozen), viewFreezeIcon(frozenInView), lockIcon(layer.locked)}) {
        QRect square{0, 0, 16, 16};
        square.moveCenter(cell.center());
        icon.paint(&painter, square);
        cell.translate(kCellWidth, 0);
    }
    QRect swatch{0, 0, 12, 12};
    swatch.moveCenter(cell.center());
    painter.setPen(QColor{0xce, 0xd0, 0xd6});
    painter.setBrush(QColor{layer.color.r, layer.color.g, layer.color.b});
    painter.drawRect(swatch);
}

/// Draws the cells where cellRect() says they are.
class LayerDelegate final : public QStyledItemDelegate {
public:
    explicit LayerDelegate(const LayerCombo* combo, QObject* parent) : QStyledItemDelegate{parent}, combo_{combo} {}

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QStyleOptionViewItem opt{option};
        initStyleOption(&opt, index);
        const QString name = std::exchange(opt.text, QString{});
        opt.icon = {};
        const auto* style = opt.widget != nullptr ? opt.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

        painter->save();
        const auto& layer = combo_->layers()[static_cast<std::size_t>(index.row())];
        paintCells(*painter, option.rect.adjusted(kLeft, 0, 0, 0), layer, combo_->isFrozenInView(layer.id));
        painter->setPen(opt.palette.color(QPalette::Text));
        painter->setFont(opt.font);
        painter->drawText(
            option.rect.adjusted(kLeft + kCellsWidth + 4, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, name
        );
        painter->restore();
    }
    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        const int name = option.fontMetrics.horizontalAdvance(index.data().toString());
        return {kLeft + kCellsWidth + name + 16, kRowHeight};
    }

private:
    const LayerCombo* combo_;
};

QString tipFor(Cell cell) {
    switch (cell) {
        case Cell::On: return QStringLiteral("Włącza lub wyłącza warstwę");
        case Cell::Freeze: return QStringLiteral("Zamraża lub rozmraża warstwę");
        case Cell::ViewFreeze: return QStringLiteral("Zamraża lub rozmraża warstwę tylko w bieżącej rzutni");
        case Cell::Lock: return QStringLiteral("Blokuje lub odblokowuje warstwę");
        case Cell::Color: return QStringLiteral("Zmienia kolor warstwy");
    }
    return {};
}

} // namespace

LayerCombo::LayerCombo(QWidget* parent) : QComboBox{parent} {
    setObjectName(QStringLiteral("layerCombo"));
    setIconSize(QSize{kCellsWidth, 16});
    setMaxVisibleItems(30);
    setItemDelegate(new LayerDelegate{this, this});
    // After those of QComboBox, so asked before them.
    view()->viewport()->installEventFilter(this);
    view()->parentWidget()->installEventFilter(this); // the window of the list
}

void LayerCombo::setLayers(
    std::vector<Layer> layers, core::model::LayerId active, std::optional<LayerIds> frozenInView
) {
    clear();
    state_ = {std::move(layers), std::move(frozenInView)};
    active_ = active;
    given_ = state_;
    pressed_.reset();
    for (std::size_t i = 0; i < state_.layers.size(); ++i) {
        addItem(QString::fromStdString(state_.layers[i].name), QVariant::fromValue<qulonglong>(state_.layers[i].id.value));
        refreshIcon(static_cast<int>(i));
        if (state_.layers[i].id == active) {
            setCurrentIndex(static_cast<int>(i));
        }
    }
}

void LayerCombo::setFrozenInView(std::optional<LayerIds> layers) {
    if (layers == given_.frozenInView) {
        return;
    }
    state_.frozenInView = given_.frozenInView = std::move(layers);
    for (int row = 0; row < count(); ++row) {
        refreshIcon(row);
    }
}

std::optional<bool> LayerCombo::isFrozenInView(core::model::LayerId layer) const {
    if (!state_.frozenInView) {
        return std::nullopt;
    }
    return std::ranges::contains(*state_.frozenInView, layer);
}

std::optional<LayerCombo::State> LayerCombo::takeChanges() {
    if (state_ == given_) {
        return std::nullopt;
    }
    given_ = state_;
    return state_;
}

void LayerCombo::refreshIcon(int row) {
    constexpr int kScale = 3; // enough for a scaled screen
    QPixmap pixmap{kCellsWidth * kScale, 16 * kScale};
    pixmap.setDevicePixelRatio(kScale);
    pixmap.fill(Qt::transparent);
    {
        QPainter painter{&pixmap};
        const auto& layer = state_.layers[static_cast<std::size_t>(row)];
        paintCells(painter, QRect{0, 0, kCellsWidth, 16}, layer, isFrozenInView(layer.id));
    }
    setItemIcon(row, QIcon{pixmap});
}

QRect LayerCombo::cellRect(int row, Cell cell) const {
    const QRect item = view()->visualRect(model()->index(row, 0));
    return {item.left() + kLeft + kCellWidth * static_cast<int>(cell), item.top(), kCellWidth, item.height()};
}

std::optional<LayerCombo::Hit> LayerCombo::hitAt(const QPoint& position) const {
    const auto index = view()->indexAt(position);
    if (index.isValid()) {
        for (const auto cell : kCells) {
            if (cellRect(index.row(), cell).contains(position)) {
                return Hit{index.row(), cell};
            }
        }
    }
    return std::nullopt;
}

void LayerCombo::showPopup() {
    const int bar = view()->verticalScrollBar()->sizeHint().width();
    view()->setMinimumWidth(std::max(width(), view()->sizeHintForColumn(0) + bar + 12));
    QComboBox::showPopup();
}

void LayerCombo::click(const Hit& hit) {
    auto& layer = state_.layers[static_cast<std::size_t>(hit.row)];
    switch (hit.cell) {
        case Cell::On:
            layer.visible = !layer.visible;
            break;
        case Cell::Freeze:
            if (layer.id == active_ && !layer.frozen) {
                emit messageRequested(QStringLiteral("Nie można zamrozić bieżącej warstwy „%1”.").arg(itemText(hit.row)));
                return;
            }
            layer.frozen = !layer.frozen;
            break;
        case Cell::ViewFreeze: {
            if (!state_.frozenInView) {
                emit messageRequested(QStringLiteral(
                    "Ta ikona działa w rzutni na arkuszu. Zaznacz rzutnię albo kliknij ją dwukrotnie."
                ));
                return;
            }
            auto& frozen = *state_.frozenInView;
            const auto place = std::ranges::lower_bound(frozen, layer.id.value, {}, &core::model::LayerId::value);
            if (place != frozen.end() && *place == layer.id) {
                frozen.erase(place);
            } else {
                frozen.insert(place, layer.id);
            }
            break;
        }
        case Cell::Lock:
            layer.locked = !layer.locked;
            break;
        case Cell::Color:
            hidePopup();
            emit colorRequested(layer.id.value);
            return;
    }
    refreshIcon(hit.row);
    view()->viewport()->update();
}

bool LayerCombo::eventFilter(QObject* watched, QEvent* event) {
    if (watched != view()->viewport()) {
        if (event->type() == QEvent::Hide && state_ != given_) {
            // Later: a layer chosen by the same click joins the changes.
            QMetaObject::invokeMethod(this, [this] {
                if (state_ != given_) {
                    emit changesReady();
                }
            }, Qt::QueuedConnection);
        }
        return QComboBox::eventFilter(watched, event);
    }
    switch (event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick: { // the second of two quick clicks
            pressed_ = hitAt(static_cast<QMouseEvent*>(event)->position().toPoint());
            if (pressed_) {
                return true;
            }
            break;
        }
        case QEvent::MouseButtonRelease: {
            const auto* mouse = static_cast<QMouseEvent*>(event);
            const auto pressed = std::exchange(pressed_, std::nullopt);
            if (const auto hit = hitAt(mouse->position().toPoint())) {
                if (hit == pressed && mouse->button() == Qt::LeftButton) {
                    click(*hit);
                }
                return true; // the list stays open
            }
            break;
        }
        case QEvent::ToolTip: {
            const auto* help = static_cast<QHelpEvent*>(event);
            if (const auto hit = hitAt(help->pos())) {
                QToolTip::showText(help->globalPos(), tipFor(hit->cell), view()->viewport());
            } else {
                QToolTip::hideText();
            }
            return true;
        }
        default:
            break;
    }
    return QComboBox::eventFilter(watched, event);
}

} // namespace microcad::ui
