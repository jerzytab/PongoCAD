#include "MapChoiceDialog.hpp"

#include "Translated.hpp"

#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace pongocad::ui {

MapChoiceDialog::MapChoiceDialog(const QString& file, const QStringList& layers, QWidget* parent) : QDialog{parent} {
    setWindowTitle(tl("Add Layers of a Map"));
    auto* layout = new QVBoxLayout{this};
    auto* label = new QLabel{tl("Layers in the file %1:").arg(file), this};
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    layout->addWidget(label);
    list_ = new QListWidget{this};
    list_->setObjectName(QStringLiteral("mapChoice"));
    for (const auto& layer : layers) {
        auto* item = new QListWidgetItem{layer, list_};
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
    }
    layout->addWidget(list_, 1);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    auto* all = buttons->addButton(tl("Select All"), QDialogButtonBox::ActionRole);
    auto* none = buttons->addButton(tl("Clear All"), QDialogButtonBox::ActionRole);
    layout->addWidget(buttons);
    connect(all, &QPushButton::clicked, this, [this] { checkAll(Qt::Checked); });
    connect(none, &QPushButton::clicked, this, [this] { checkAll(Qt::Unchecked); });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    const auto update = [this, ok = buttons->button(QDialogButtonBox::Ok)] { ok->setEnabled(!chosen().empty()); };
    connect(list_, &QListWidget::itemChanged, this, update);
    update();
    resize(420, 360);
}

std::vector<std::size_t> MapChoiceDialog::chosen() const {
    std::vector<std::size_t> out;
    for (int i = 0; i < list_->count(); ++i) {
        if (list_->item(i)->checkState() == Qt::Checked) {
            out.push_back(static_cast<std::size_t>(i));
        }
    }
    return out;
}

void MapChoiceDialog::checkAll(Qt::CheckState state) {
    for (int i = 0; i < list_->count(); ++i) {
        list_->item(i)->setCheckState(state);
    }
}

} // namespace pongocad::ui
