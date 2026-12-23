#include <microcad/ui/InsertBlockDialog.hpp>

#include <microcad/core/model/References.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

#include "AngleSpinBox.hpp"
#include "Translated.hpp"

namespace microcad::ui {

namespace {

constexpr int kUniform = Qt::UserRole + 1; ///< the block keeps X and Y scales alike
constexpr int kLooks = Qt::UserRole + 2;   ///< the names of its looks

} // namespace

InsertBlockDialog::InsertBlockDialog(
    std::span<const core::model::BlockPtr> blocks,
    const tools::ToolSettings& settings,
    const Preview& preview,
    QWidget* parent,
    const core::model::DrawingUnits& units
)
    : QDialog{parent}, settings_{settings} {
    setWindowTitle(tl("Insert Block"));
    auto* layout = new QVBoxLayout{this};

    constexpr QSize kPicture{128, 96};
    blocks_ = new QListWidget{this};
    blocks_->setObjectName(QStringLiteral("insertBlocks"));
    blocks_->setViewMode(QListView::IconMode);
    blocks_->setMovement(QListView::Static);
    blocks_->setResizeMode(QListView::Adjust);
    blocks_->setIconSize(kPicture);
    blocks_->setGridSize(kPicture + QSize{20, 34});
    blocks_->setMinimumSize(480, 290);
    for (const auto& block : blocks) {
        if (block->name.starts_with('*') || core::model::isReference(*block)) {
            continue;
        }
        const auto name = QString::fromStdString(block->name);
        auto* item = new QListWidgetItem{QIcon{preview(block, kPicture)}, name, blocks_};
        item->setData(Qt::UserRole, name);
        item->setData(kUniform, block->traits.uniformScale);
        QStringList looks;
        for (const auto& look : block->traits.behavior.looks.all) {
            looks << QString::fromStdString(look.name);
        }
        item->setData(kLooks, looks);
        auto about = tl("%1\nObjects: %2").arg(name).arg(block->entities.size());
        if (!block->traits.description.empty()) {
            about += u'\n' + QString::fromStdString(block->traits.description);
        }
        item->setToolTip(about);
        if (block->name == settings.insertBlock) {
            blocks_->setCurrentItem(item);
        }
    }
    blocks_->sortItems();
    if (blocks_->currentItem() == nullptr) {
        blocks_->setCurrentRow(0);
    }
    layout->addWidget(blocks_, 1);

    auto* form = new QFormLayout;
    look_ = new QComboBox{this};
    look_->setObjectName(QStringLiteral("insertLook"));
    form->addRow(tl("Look:"), look_);
    const auto offerLooks = [this, form] {
        const auto* item = blocks_->currentItem();
        const auto looks = item != nullptr ? item->data(kLooks).toStringList() : QStringList{};
        look_->clear();
        look_->addItems(looks);
        look_->setCurrentIndex(std::max(look_->findText(QString::fromStdString(settings_.insertLook), Qt::MatchExactly), looks.isEmpty() ? -1 : 0));
        form->setRowVisible(look_, !looks.isEmpty());
    };
    connect(blocks_, &QListWidget::currentItemChanged, this, offerLooks);
    offerLooks();
    const auto makeScale = [&](const char* name, double value) {
        auto* box = new QDoubleSpinBox{this};
        box->setObjectName(QString::fromLatin1(name));
        box->setDecimals(4);
        box->setRange(-1'000'000.0, 1'000'000.0);
        box->setValue(value);
        box->setToolTip(tl("A negative value mirrors the block"));
        return box;
    };
    scaleX_ = makeScale("insertScaleX", settings.insertScaleX);
    scaleY_ = makeScale("insertScaleY", settings.insertScaleY);
    form->addRow(tl("Scale X:"), scaleX_);
    form->addRow(tl("Scale Y:"), scaleY_);
    uniform_ = new QCheckBox{tl("Uniform scale"), this};
    uniform_->setObjectName(QStringLiteral("insertUniform"));
    uniform_->setChecked(core::geometry::isClose(settings.insertScaleX, settings.insertScaleY));
    scaleY_->setEnabled(!uniform_->isChecked());
    form->addRow(QString{}, uniform_);
    rotation_ = new AngleSpinBox{units, AngleSpinBox::Kind::Turn, this};
    rotation_->setObjectName(QStringLiteral("insertRotation"));
    rotation_->setValue(settings.insertRotation);
    form->addRow(tl("Rotation:"), rotation_);
    layout->addLayout(form);
    layout->addWidget(new QLabel{tl("After confirming, pick the insertion point."), this});

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    auto* insert = buttons->button(QDialogButtonBox::Ok);
    insert->setText(tl("Insert"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    const auto refresh = [this, insert] {
        const auto* item = blocks_->currentItem();
        const bool forced = item != nullptr && item->data(kUniform).toBool();
        const bool uniform = forced || uniform_->isChecked();
        uniform_->setEnabled(!forced);
        uniform_->setToolTip(forced ? tl("This block can only be scaled uniformly") : QString{});
        if (uniform) {
            scaleY_->setValue(scaleX_->value());
        }
        scaleY_->setEnabled(!uniform);
        insert->setEnabled(
            blocks_->currentItem() != nullptr && !core::geometry::isZero(scaleX_->value())
            && !core::geometry::isZero(scaleY_->value())
        );
    };
    connect(scaleX_, &QDoubleSpinBox::valueChanged, this, refresh);
    connect(scaleY_, &QDoubleSpinBox::valueChanged, this, refresh);
    connect(uniform_, &QCheckBox::toggled, this, refresh);
    connect(blocks_, &QListWidget::currentItemChanged, this, refresh);
    connect(blocks_, &QListWidget::itemDoubleClicked, insert, &QPushButton::click);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    refresh();
}

tools::ToolSettings InsertBlockDialog::settings() const {
    auto result = settings_;
    if (const auto* item = blocks_->currentItem()) {
        result.insertBlock = item->data(Qt::UserRole).toString().toStdString();
    }
    result.insertLook = look_->currentText().toStdString();
    result.insertScaleX = scaleX_->value();
    result.insertScaleY = scaleY_->value();
    result.insertRotation = rotation_->value();
    return result;
}

} // namespace microcad::ui
