#include <opencad2d/ui/InsertBlockDialog.hpp>

#include <opencad2d/core/geometry/Tolerance.hpp>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace opencad2d::ui {

InsertBlockDialog::InsertBlockDialog(
    std::span<const core::model::BlockPtr> blocks,
    const tools::ToolSettings& settings,
    const Preview& preview,
    QWidget* parent
)
    : QDialog{parent}, settings_{settings} {
    setWindowTitle(QStringLiteral("Wstaw blok"));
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
        if (block->name.starts_with('*')) {
            continue;
        }
        const auto name = QString::fromStdString(block->name);
        auto* item = new QListWidgetItem{QIcon{preview(block, kPicture)}, name, blocks_};
        item->setData(Qt::UserRole, name);
        item->setToolTip(QStringLiteral("%1\nObiektów: %2").arg(name).arg(block->entities.size()));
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
    const auto makeScale = [&](const char* name, double value) {
        auto* box = new QDoubleSpinBox{this};
        box->setObjectName(QString::fromLatin1(name));
        box->setDecimals(4);
        box->setRange(-1'000'000.0, 1'000'000.0);
        box->setValue(value);
        box->setToolTip(QStringLiteral("Wartość ujemna odbija blok"));
        return box;
    };
    scaleX_ = makeScale("insertScaleX", settings.insertScaleX);
    scaleY_ = makeScale("insertScaleY", settings.insertScaleY);
    form->addRow(QStringLiteral("Skala X:"), scaleX_);
    form->addRow(QStringLiteral("Skala Y:"), scaleY_);
    uniform_ = new QCheckBox{QStringLiteral("Jednolita skala"), this};
    uniform_->setObjectName(QStringLiteral("insertUniform"));
    uniform_->setChecked(core::geometry::isClose(settings.insertScaleX, settings.insertScaleY));
    scaleY_->setEnabled(!uniform_->isChecked());
    form->addRow(QString{}, uniform_);
    rotation_ = new QDoubleSpinBox{this};
    rotation_->setObjectName(QStringLiteral("insertRotation"));
    rotation_->setDecimals(2);
    rotation_->setRange(-360.0, 360.0);
    rotation_->setSuffix(QStringLiteral("°"));
    rotation_->setValue(settings.insertRotation);
    form->addRow(QStringLiteral("Obrót:"), rotation_);
    layout->addLayout(form);
    layout->addWidget(new QLabel{QStringLiteral("Po zatwierdzeniu wskaż punkt wstawienia."), this});

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    auto* insert = buttons->button(QDialogButtonBox::Ok);
    insert->setText(QStringLiteral("Wstaw"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Anuluj"));
    const auto refresh = [this, insert] {
        if (uniform_->isChecked()) {
            scaleY_->setValue(scaleX_->value());
        }
        scaleY_->setEnabled(!uniform_->isChecked());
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
    result.insertScaleX = scaleX_->value();
    result.insertScaleY = scaleY_->value();
    result.insertRotation = rotation_->value();
    return result;
}

} // namespace opencad2d::ui
