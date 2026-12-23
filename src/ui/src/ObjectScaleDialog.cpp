#include <microcad/ui/ObjectScaleDialog.hpp>

#include <microcad/core/geometry/Annotation.hpp>
#include <microcad/core/model/Layout.hpp>

#include "AskScale.hpp"
#include "Translated.hpp"

#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

namespace microcad::ui {

ObjectScaleDialog::ObjectScaleDialog(const std::vector<double>& chosen, double current, QWidget* parent) : QDialog{parent} {
    setWindowTitle(tl("Scales of Annotative Objects"));
    auto* layout = new QVBoxLayout{this};
    layout->addWidget(new QLabel{tl("The objects are shown in viewports of the checked scales:"), this});
    list_ = new QListWidget{this};
    list_->setObjectName(QStringLiteral("objectScales"));
    layout->addWidget(list_);

    std::vector<double> offered{std::from_range, core::model::standardScales()};
    for (const double scale : chosen) {
        if (std::ranges::none_of(offered, [&](double s) { return core::geometry::isSameScale(s, scale); })) {
            offered.push_back(scale);
        }
    }
    if (std::ranges::none_of(offered, [&](double s) { return core::geometry::isSameScale(s, current); })) {
        offered.push_back(current);
    }
    std::ranges::sort(offered, std::greater{});
    for (const double scale : offered) {
        addScale(scale, std::ranges::any_of(chosen, [&](double s) { return core::geometry::isSameScale(s, scale); }));
    }

    auto* other = new QPushButton{tl("Another Scale..."), this};
    other->setObjectName(QStringLiteral("otherScale"));
    connect(other, &QPushButton::clicked, this, &ObjectScaleDialog::askForScale);
    layout->addWidget(other);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    // Without any scale the objects would be nowhere.
    const auto check = [this, ok = buttons->button(QDialogButtonBox::Ok)] { ok->setEnabled(!scales().empty()); };
    connect(list_, &QListWidget::itemChanged, this, check);
    check();
    resize(320, 420);
}

std::vector<double> ObjectScaleDialog::scales() const {
    std::vector<double> out;
    for (int i = 0; i < list_->count(); ++i) {
        if (list_->item(i)->checkState() == Qt::Checked) {
            out.push_back(list_->item(i)->data(Qt::UserRole).toDouble());
        }
    }
    return out;
}

void ObjectScaleDialog::addScale(double scale, bool chosen) {
    auto* item = new QListWidgetItem{QString::fromStdString(core::model::scaleText(scale)), list_};
    item->setData(Qt::UserRole, scale);
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
    item->setCheckState(chosen ? Qt::Checked : Qt::Unchecked);
}

void ObjectScaleDialog::askForScale() {
    const auto scale = askScale(this);
    if (!scale) {
        return;
    }
    for (int i = 0; i < list_->count(); ++i) {
        if (core::geometry::isSameScale(list_->item(i)->data(Qt::UserRole).toDouble(), *scale)) {
            list_->item(i)->setCheckState(Qt::Checked);
            list_->scrollToItem(list_->item(i));
            return;
        }
    }
    addScale(*scale, true);
    list_->scrollToBottom();
}

} // namespace microcad::ui
