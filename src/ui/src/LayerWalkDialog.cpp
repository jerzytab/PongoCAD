#include <microcad/ui/LayerWalkDialog.hpp>

#include <microcad/ui/CadIcons.hpp>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <utility>

namespace microcad::ui {

LayerWalkDialog::LayerWalkDialog(
    const core::model::Document& document, std::function<void(const Layers&)> show, QWidget* parent
)
    : QDialog{parent}, show_{std::move(show)} {
    setWindowTitle(QStringLiteral("Spacer warstwowy"));
    resize(300, 440);

    auto* layout = new QVBoxLayout{this};
    auto* hint = new QLabel{QStringLiteral("Rysunek pokazuje tylko zaznaczone warstwy.\nCtrl i Shift zaznaczają kilka naraz."), this};
    layout->addWidget(hint);
    list_ = new QListWidget{this};
    list_->setObjectName(QStringLiteral("walkLayers"));
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    for (const auto& layer : document.layers()) {
        auto* item = new QListWidgetItem{
            CadIcons::colorSwatchIcon(QColor{layer.color.r, layer.color.g, layer.color.b}),
            QString::fromStdString(layer.name), list_
        };
        item->setData(Qt::UserRole, QVariant::fromValue<qulonglong>(layer.id.value));
        const auto objects = document.entityCountOnLayer(layer.id);
        item->setToolTip(objects == 0 ? QStringLiteral("Pusta warstwa") : QStringLiteral("Obiektów: %1").arg(objects));
        item->setSelected(layer.visible && !layer.frozen);
    }
    layout->addWidget(list_, 1);
    count_ = new QLabel{this};
    layout->addWidget(count_);
    restore_ = new QCheckBox{QStringLiteral("Przywróć poprzedni widok po zamknięciu"), this};
    restore_->setObjectName(QStringLiteral("walkRestore"));
    restore_->setChecked(true);
    layout->addWidget(restore_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, this};
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("Zamknij"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    layout->addWidget(buttons);

    connect(list_, &QListWidget::itemSelectionChanged, this, &LayerWalkDialog::onSelectionChanged);
    onSelectionChanged();
}

LayerWalkDialog::Layers LayerWalkDialog::selected() const {
    Layers out;
    for (int row = 0; row < list_->count(); ++row) {
        if (const auto* item = list_->item(row); item->isSelected()) {
            out.push_back(core::model::LayerId{item->data(Qt::UserRole).value<qulonglong>()});
        }
    }
    return out;
}

bool LayerWalkDialog::restores() const {
    return restore_->isChecked();
}

void LayerWalkDialog::onSelectionChanged() {
    const auto layers = selected();
    count_->setText(QStringLiteral("Zaznaczono warstw: %1 z %2").arg(layers.size()).arg(list_->count()));
    show_(layers);
}

} // namespace microcad::ui
