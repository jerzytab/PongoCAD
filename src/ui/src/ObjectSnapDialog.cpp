#include <pongocad/ui/ObjectSnapDialog.hpp>

#include "OsnapModes.hpp"
#include "Translated.hpp"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>

namespace pongocad::ui {

ObjectSnapDialog::ObjectSnapDialog(const core::snap::SnapSettings& settings, QWidget* parent) : QDialog{parent}, settings_{settings} {
    setWindowTitle(tl("Object Snap Settings"));
    auto* layout = new QVBoxLayout{this};
    layout->setSpacing(12);
    on_ = new QCheckBox{tl("Snap to objects"), this};
    on_->setObjectName(QStringLiteral("osnapOn"));
    on_->setChecked(settings.osnapEnabled);
    layout->addWidget(on_);

    auto* points = new QWidget{this};
    auto* grid = new QGridLayout{points};
    grid->setContentsMargins(20, 0, 0, 0);
    grid->setHorizontalSpacing(28);
    grid->setVerticalSpacing(8);
    const int rows = static_cast<int>(kOsnapModes.size() + 1) / 2;
    for (int i = 0; i < static_cast<int>(kOsnapModes.size()); ++i) {
        const auto& mode = kOsnapModes[static_cast<std::size_t>(i)];
        auto* check = new QCheckBox{tl(mode.label), points};
        check->setObjectName(QStringLiteral("osnapPoint%1").arg(i));
        check->setIcon(CadIcons::icon(mode.icon, 16));
        check->setChecked(settings.*mode.flag);
        grid->addWidget(check, i % rows, i / rows);
        modes_.push_back(check);
    }
    layout->addWidget(points);

    pages_ = new QCheckBox{tl("Also to the lines of PDF pages and maps"), this};
    pages_->setObjectName(QStringLiteral("osnapPages"));
    pages_->setChecked(settings.pageLines);
    layout->addWidget(pages_);

    auto* row = new QHBoxLayout;
    auto* all = new QPushButton{tl("Select All"), this};
    all->setObjectName(QStringLiteral("osnapAll"));
    auto* none = new QPushButton{tl("Clear All"), this};
    none->setObjectName(QStringLiteral("osnapNone"));
    connect(all, &QPushButton::clicked, this, [this] { checkAll(true); });
    connect(none, &QPushButton::clicked, this, [this] { checkAll(false); });
    row->addWidget(all);
    row->addWidget(none);
    row->addStretch(1);
    layout->addLayout(row);

    const auto enable = [this, points, all, none] {
        for (QWidget* each : {points, static_cast<QWidget*>(all), static_cast<QWidget*>(none), static_cast<QWidget*>(pages_)}) {
            each->setEnabled(on_->isChecked());
        }
    };
    connect(on_, &QCheckBox::toggled, this, enable);
    enable();

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

core::snap::SnapSettings ObjectSnapDialog::settings() const {
    auto out = settings_;
    out.osnapEnabled = on_->isChecked();
    out.pageLines = pages_->isChecked();
    for (std::size_t i = 0; i < modes_.size(); ++i) {
        out.*kOsnapModes[i].flag = modes_[i]->isChecked();
    }
    return out;
}

void ObjectSnapDialog::checkAll(bool checked) {
    for (auto* mode : modes_) {
        mode->setChecked(checked);
    }
}

} // namespace pongocad::ui
