#include <microcad/ui/CurrentColorDialog.hpp>

#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <microcad/ui/CadIcons.hpp>

#include <QColorDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace microcad::ui {

CurrentColorDialog::CurrentColorDialog(const core::model::ColorRgb& current, QWidget* parent) : QDialog{parent} {
    setWindowTitle(tl("Current Color"));
    ask = [this](const QColor& now) { return QColorDialog::getColor(now, this, tl("Select Color")); };
    auto* layout = new QVBoxLayout{this};
    layout->addWidget(new QLabel{tl("Color of new objects:"), this});
    list_ = new QListWidget{this};
    list_->setObjectName(QStringLiteral("currentColors"));
    for (const auto& [name, swatch] : colorItems()) {
        list_->addItem(new QListWidgetItem{CadIcons::colorSwatchIcon(swatch), name});
    }
    connect(list_, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
    layout->addWidget(list_);

    auto* other = new QPushButton{tl("Other color..."), this};
    other->setObjectName(QStringLiteral("otherColor"));
    other->setAutoDefault(false);
    connect(other, &QPushButton::clicked, this, &CurrentColorDialog::askForOther);
    layout->addWidget(other);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    choose(current);
    resize(280, 340);
}

core::model::ColorRgb CurrentColorDialog::color() const {
    const int row = list_->currentRow();
    return row < kColorItems ? colorForComboIndex(row) : other_;
}

void CurrentColorDialog::choose(const core::model::ColorRgb& color) {
    if (const int listed = colorComboIndexFor(color); listed != 0 || color.byLayer) {
        list_->setCurrentRow(listed);
        return;
    }
    other_ = color;
    delete list_->takeItem(kColorItems);
    list_->addItem(new QListWidgetItem{CadIcons::colorSwatchIcon(QColor{color.r, color.g, color.b}), nameOfOtherColor(color)});
    list_->setCurrentRow(kColorItems);
}

void CurrentColorDialog::askForOther() {
    const auto now = color();
    const QColor chosen = ask(now.byLayer || now.byBlock ? QColor{Qt::white} : QColor{now.r, now.g, now.b});
    if (chosen.isValid()) {
        choose({
            static_cast<std::uint8_t>(chosen.red()), static_cast<std::uint8_t>(chosen.green()), static_cast<std::uint8_t>(chosen.blue())
        });
    }
}

} // namespace microcad::ui
