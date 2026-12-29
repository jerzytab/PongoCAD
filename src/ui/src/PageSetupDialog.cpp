#include <pongocad/ui/PageSetupDialog.hpp>

#include "Translated.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>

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

namespace pongocad::ui {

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
    paper_->addItem(tl("Custom"));
    const auto standard = paper_->currentData().toSizeF();
    if (!core::geometry::isClose(standard.width(), shorter, 0.5)
        || !core::geometry::isClose(standard.height(), longer, 0.5)) {
        paper_->setCurrentIndex(paper_->count() - 1);
    }
    form->addRow(tl("Paper:"), paper_);

    orientation_ = new QComboBox{this};
    orientation_->setObjectName(QStringLiteral("sheetOrientation"));
    orientation_->addItems({tl("Landscape"), tl("Portrait")});
    orientation_->setCurrentIndex(layout.width >= layout.height ? 0 : 1);
    form->addRow(tl("Orientation:"), orientation_);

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
    form->addRow(tl("Width:"), width_);
    form->addRow(tl("Height:"), height_);
    form->addRow(tl("Margin:"), margin_);
    monochrome_ = new QCheckBox{tl("Plot everything in black"), this};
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
    : PageSetupDialog{std::vector{layout}, std::move(others), parent} {}

PageSetupDialog::PageSetupDialog(std::vector<core::model::Layout> layouts, QStringList others, QWidget* parent)
    : QDialog{parent}, layouts_{std::move(layouts)}, others_{std::move(others)} {
    setWindowTitle(tl("Page setup"));
    auto* column = new QVBoxLayout{this};
    if (layouts_.size() == 1) {
        addName(*column);
    }
    sheet_ = new SheetEditor{layouts_.front(), this};
    column->addWidget(sheet_);
    if (layouts_.size() > 1) {
        addShared(*column);
    }
    problem_ = new QLabel{this};
    problem_->setObjectName(QStringLiteral("layoutProblem"));
    column->addWidget(problem_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    accept_ = buttons->button(QDialogButtonBox::Ok);
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    column->addWidget(buttons);

    connect(sheet_, &SheetEditor::changed, this, &PageSetupDialog::sheetChanged);
    validate();
}

void PageSetupDialog::addName(QVBoxLayout& column) {
    auto* form = new QFormLayout;
    name_ = new QLineEdit{QString::fromStdString(layouts_.front().name), this};
    name_->setObjectName(QStringLiteral("layoutName"));
    name_->setMaxLength(255);
    form->addRow(tl("Layout name:"), name_);
    column.addLayout(form);
    connect(name_, &QLineEdit::textChanged, this, &PageSetupDialog::validate);
}

void PageSetupDialog::addShared(QVBoxLayout& column) {
    column.addSpacing(8);
    column.addWidget(new QLabel{tl("Set in the selected layouts (%1):").arg(layouts_.size()), this});
    const auto addBox = [&](const QString& text, const char* name, auto isSame) {
        const bool same = std::ranges::all_of(layouts_, [&](const auto& layout) { return isSame(layout, layouts_.front()); });
        auto* box = new QCheckBox{same ? text : tl("%1 (now different)").arg(text), this};
        box->setObjectName(QLatin1String{name});
        box->setChecked(same);
        connect(box, &QCheckBox::toggled, this, &PageSetupDialog::validate);
        column.addWidget(box);
        return box;
    };
    using core::model::Layout;
    setPaper_ = addBox(tl("Paper and orientation"), "setPaper", [](const Layout& a, const Layout& b) {
        return a.width == b.width && a.height == b.height;
    });
    setMargin_ = addBox(tl("Margins"), "setMargin", [](const Layout& a, const Layout& b) { return a.margin == b.margin; });
    setColours_ = addBox(tl("Plotting in black"), "setColours", [](const Layout& a, const Layout& b) {
        return a.monochrome == b.monochrome;
    });
}

/// What is changed is meant to be set.
void PageSetupDialog::sheetChanged() {
    if (layouts_.size() > 1) {
        const auto now = sheet_->layout();
        const auto& before = layouts_.front();
        const auto tick = [](QCheckBox* box, bool changed) {
            if (changed) {
                box->setChecked(true);
            }
        };
        tick(setPaper_, now.width != before.width || now.height != before.height);
        tick(setMargin_, now.margin != before.margin);
        tick(setColours_, now.monochrome != before.monochrome);
    }
    validate();
}

QString PageSetupDialog::problemOfName() const {
    if (name_ == nullptr) {
        return {};
    }
    const auto name = name_->text().trimmed();
    if (name.isEmpty()) {
        return tl("A layout needs a name.");
    }
    if (name.contains(QRegularExpression{QStringLiteral(R"([<>/\\":;?*|,=`])")})) {
        return tl("The name cannot contain the characters < > / \\ \" : ; ? * | , = `");
    }
    if (name.compare(QStringLiteral("Model"), Qt::CaseInsensitive) == 0 || others_.contains(name, Qt::CaseInsensitive)) {
        return tl("A layout with this name already exists.");
    }
    return {};
}

void PageSetupDialog::validate() {
    QString problem = problemOfName();
    if (problem.isEmpty()) {
        const auto after = layouts();
        const auto bad = std::ranges::find_if(after, [](const auto& layout) {
            return 2.0 * layout.margin >= std::min(layout.width, layout.height);
        });
        if (bad != after.end()) {
            problem = after.size() == 1 ? tl("The margins take up the whole sheet.")
                                        : tl("The margins take up the whole sheet of %1.").arg(QString::fromStdString(bad->name));
        }
    }
    problem_->setText(problem);
    accept_->setEnabled(problem.isEmpty());
}

std::vector<core::model::Layout> PageSetupDialog::layouts() const {
    const auto sheet = sheet_->layout();
    if (layouts_.size() == 1) {
        auto only = sheet;
        only.name = name_->text().trimmed().toStdString();
        return {std::move(only)};
    }
    auto out = layouts_;
    for (auto& layout : out) {
        if (setPaper_->isChecked()) {
            layout.width = sheet.width;
            layout.height = sheet.height;
        }
        if (setMargin_->isChecked()) {
            layout.margin = sheet.margin;
        }
        if (setColours_->isChecked()) {
            layout.monochrome = sheet.monochrome;
        }
    }
    return out;
}

} // namespace pongocad::ui
