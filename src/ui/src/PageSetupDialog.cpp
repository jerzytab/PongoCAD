#include <opencad2d/ui/PageSetupDialog.hpp>

#include <opencad2d/core/geometry/Tolerance.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace opencad2d::ui {

SheetEditor::SheetEditor(const core::model::Layout& layout, QWidget* parent) : QWidget{parent}, layout_{layout} {
    auto* form = new QFormLayout{this};
    form->setContentsMargins(0, 0, 0, 0);

    paper_ = new QComboBox{this};
    paper_->setObjectName(QStringLiteral("sheetPaper"));
    const double shorter = std::min(layout.width, layout.height);
    const double longer = std::max(layout.width, layout.height);
    for (const auto& size : core::model::paperSizes()) {
        paper_->addItem(
            QStringLiteral("%1 (%2 × %3 mm)")
                .arg(QString::fromUtf8(size.name.data(), static_cast<qsizetype>(size.name.size())))
                .arg(size.width)
                .arg(size.height),
            QSizeF{size.width, size.height}
        );
        if (core::geometry::isClose(size.width, shorter, 0.5) && core::geometry::isClose(size.height, longer, 0.5)) {
            paper_->setCurrentIndex(paper_->count() - 1);
        }
    }
    paper_->addItem(QStringLiteral("Własny"));
    const auto standard = paper_->currentData().toSizeF();
    if (!core::geometry::isClose(standard.width(), shorter, 0.5)
        || !core::geometry::isClose(standard.height(), longer, 0.5)) {
        paper_->setCurrentIndex(paper_->count() - 1);
    }
    form->addRow(QStringLiteral("Papier:"), paper_);

    orientation_ = new QComboBox{this};
    orientation_->setObjectName(QStringLiteral("sheetOrientation"));
    orientation_->addItems({QStringLiteral("Pozioma"), QStringLiteral("Pionowa")});
    orientation_->setCurrentIndex(layout.width >= layout.height ? 0 : 1);
    form->addRow(QStringLiteral("Orientacja:"), orientation_);

    const auto makeSize = [&](const char* name, double value, double least, double most) {
        auto* box = new QDoubleSpinBox{this};
        box->setObjectName(QString::fromLatin1(name));
        box->setDecimals(1);
        box->setRange(least, most);
        box->setSuffix(QStringLiteral(" mm"));
        box->setValue(value);
        connect(box, &QDoubleSpinBox::valueChanged, this, &SheetEditor::changed);
        return box;
    };
    constexpr double kLargest = 5000.0;
    width_ = makeSize("sheetWidth", layout.width, 10.0, kLargest);
    height_ = makeSize("sheetHeight", layout.height, 10.0, kLargest);
    margin_ = makeSize("sheetMargin", layout.margin, 0.0, kLargest);
    form->addRow(QStringLiteral("Szerokość:"), width_);
    form->addRow(QStringLiteral("Wysokość:"), height_);
    form->addRow(QStringLiteral("Margines:"), margin_);
    monochrome_ = new QCheckBox{QStringLiteral("Drukuj wszystko na czarno"), this};
    monochrome_->setObjectName(QStringLiteral("sheetMonochrome"));
    monochrome_->setChecked(layout.monochrome);
    form->addRow(QString{}, monochrome_);

    const bool custom = !paper_->currentData().isValid();
    width_->setEnabled(custom);
    height_->setEnabled(custom);
    orientation_->setEnabled(!custom);
    connect(paper_, &QComboBox::currentIndexChanged, this, &SheetEditor::applyPaper);
    connect(orientation_, &QComboBox::currentIndexChanged, this, &SheetEditor::applyPaper);
    connect(monochrome_, &QCheckBox::toggled, this, &SheetEditor::changed);
}

void SheetEditor::applyPaper() {
    const bool custom = !paper_->currentData().isValid();
    width_->setEnabled(custom);
    height_->setEnabled(custom);
    orientation_->setEnabled(!custom);
    if (!custom) {
        auto size = paper_->currentData().toSizeF();
        if (orientation_->currentIndex() == 0) {
            size.transpose();
        }
        const QSignalBlocker quietWidth{width_};
        const QSignalBlocker quietHeight{height_};
        width_->setValue(size.width());
        height_->setValue(size.height());
    }
    emit changed();
}

core::model::Layout SheetEditor::layout() const {
    auto result = layout_;
    result.width = width_->value();
    result.height = height_->value();
    result.margin = margin_->value();
    result.monochrome = monochrome_->isChecked();
    return result;
}

bool SheetEditor::isValid() const {
    return 2.0 * margin_->value() < std::min(width_->value(), height_->value());
}

PageSetupDialog::PageSetupDialog(const core::model::Layout& layout, QStringList others, QWidget* parent)
    : QDialog{parent}, others_{std::move(others)} {
    setWindowTitle(QStringLiteral("Ustawienia strony"));
    auto* column = new QVBoxLayout{this};
    auto* form = new QFormLayout;
    name_ = new QLineEdit{QString::fromStdString(layout.name), this};
    name_->setObjectName(QStringLiteral("layoutName"));
    name_->setMaxLength(255);
    form->addRow(QStringLiteral("Nazwa układu:"), name_);
    column->addLayout(form);
    sheet_ = new SheetEditor{layout, this};
    column->addWidget(sheet_);
    problem_ = new QLabel{this};
    problem_->setObjectName(QStringLiteral("layoutProblem"));
    column->addWidget(problem_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    accept_ = buttons->button(QDialogButtonBox::Ok);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Anuluj"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    column->addWidget(buttons);

    connect(name_, &QLineEdit::textChanged, this, &PageSetupDialog::validate);
    connect(sheet_, &SheetEditor::changed, this, &PageSetupDialog::validate);
    validate();
}

void PageSetupDialog::validate() {
    const auto name = name_->text().trimmed();
    QString problem;
    if (name.isEmpty()) {
        problem = QStringLiteral("Układ musi mieć nazwę.");
    } else if (name.contains(QRegularExpression{QStringLiteral(R"([<>/\\":;?*|,=`])")})) {
        problem = QStringLiteral("Nazwa nie może zawierać znaków < > / \\ \" : ; ? * | , = `");
    } else if (name.compare(QStringLiteral("Model"), Qt::CaseInsensitive) == 0
               || others_.contains(name, Qt::CaseInsensitive)) {
        problem = QStringLiteral("Układ o tej nazwie już istnieje.");
    } else if (!sheet_->isValid()) {
        problem = QStringLiteral("Marginesy zajmują cały arkusz.");
    }
    problem_->setText(problem);
    accept_->setEnabled(problem.isEmpty());
}

core::model::Layout PageSetupDialog::layout() const {
    auto result = sheet_->layout();
    result.name = name_->text().trimmed().toStdString();
    return result;
}

} // namespace opencad2d::ui
