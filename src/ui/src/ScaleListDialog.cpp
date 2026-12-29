#include <pongocad/ui/ScaleListDialog.hpp>

#include <pongocad/core/geometry/Annotation.hpp>
#include <pongocad/core/model/Layout.hpp>

#include "AskScale.hpp"
#include "Translated.hpp"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>

namespace pongocad::ui {

ScaleListDialog::ScaleListDialog(std::vector<double> scales, QWidget* parent) : QDialog{parent}, scales_{std::move(scales)} {
    setWindowTitle(tl("Scale List"));
    resize(340, 420);
    ask = [this] { return askScale(this); };
    auto* layout = new QVBoxLayout{this};
    auto* about = new QLabel{tl("Scales to choose from in viewports, annotations and printing:"), this};
    about->setWordWrap(true);
    layout->addWidget(about);

    auto* row = new QHBoxLayout;
    list_ = new QListWidget{this};
    list_->setObjectName(QStringLiteral("scaleList"));
    row->addWidget(list_, 1);
    auto* side = new QVBoxLayout;
    const auto button = [&](const char* name, const QString& text, auto action) {
        auto* made = new QPushButton{text, this};
        made->setObjectName(QLatin1String{name});
        made->setAutoDefault(false);
        connect(made, &QPushButton::clicked, this, action);
        side->addWidget(made);
        return made;
    };
    button("scaleAdd", tl("Add..."), &ScaleListDialog::add);
    remove_ = button("scaleRemove", tl("Delete"), &ScaleListDialog::remove);
    button("scaleReset", tl("Reset"), [this] {
        const auto standard = core::model::standardScales();
        scales_.assign(standard.begin(), standard.end());
        fill(1.0);
    })->setToolTip(tl("Brings back the scales every new drawing has"));
    side->addStretch();
    row->addLayout(side);
    layout->addLayout(row, 1);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    fill(1.0);
}

void ScaleListDialog::fill(double selected) {
    list_->clear();
    for (const double scale : scales_) {
        list_->addItem(QString::fromStdString(core::model::scaleText(scale)));
    }
    const auto at = std::ranges::find_if(scales_, [&](double s) { return core::geometry::isSameScale(s, selected); });
    list_->setCurrentRow(at != scales_.end() ? static_cast<int>(at - scales_.begin()) : 0);
    remove_->setEnabled(scales_.size() > 1); // a list without scales would be of no use
}

void ScaleListDialog::add() {
    const auto scale = ask();
    if (!scale) {
        return;
    }
    if (std::ranges::none_of(scales_, [&](double s) { return core::geometry::isSameScale(s, *scale); })) {
        scales_.push_back(*scale);
        std::ranges::sort(scales_, std::greater{});
    }
    fill(*scale);
}

void ScaleListDialog::remove() {
    if (const int row = list_->currentRow(); row >= 0 && scales_.size() > 1) {
        scales_.erase(scales_.begin() + row);
        fill(scales_[std::min(static_cast<std::size_t>(row), scales_.size() - 1)]);
    }
}

} // namespace pongocad::ui
