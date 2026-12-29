#include <pongocad/ui/AuditDialog.hpp>

#include "Translated.hpp"

#include <QDoubleSpinBox>
#include <QEvent>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>

namespace pongocad::ui {

namespace {

using core::commands::Fault;

constexpr int kMostRows = 500; ///< of one kind
constexpr int kProblem = Qt::UserRole;
constexpr int kKind = Qt::UserRole + 1;

QString titleOf(Fault fault) {
    switch (fault) {
        case Fault::Empty: return tl("Without any size or text");
        case Fault::Double: return tl("Doubles of the same object");
        case Fault::Overlap: return tl("Lines and arcs partly covering each other");
        case Fault::Gap: return tl("Gaps in outlines");
        case Fault::Joinable: return tl("Lines and arcs that could be one");
    }
    return {};
}

QString repairOf(Fault fault) {
    switch (fault) {
        case Fault::Empty: return tl("Repair: the object is deleted.");
        case Fault::Double: return tl("Repair: the newer object is deleted.");
        case Fault::Overlap: return tl("Repair: one object stays, as long as all of them together.");
        case Fault::Gap: return tl("Repair: the ends are extended until they meet.");
        case Fault::Joinable: return tl("Repair: they become one object.");
    }
    return {};
}

} // namespace

AuditDialog::AuditDialog(Drawing drawing, QWidget* parent) : QDialog{parent, Qt::Tool}, drawing_{std::move(drawing)} {
    setObjectName(QStringLiteral("auditDialog"));
    setWindowTitle(tl("Drawing Check"));
    resize(460, 460);
    auto* layout = new QVBoxLayout{this};

    auto* form = new QFormLayout;
    gap_ = new QDoubleSpinBox{this};
    gap_->setObjectName(QStringLiteral("auditGap"));
    gap_->setDecimals(4);
    gap_->setRange(0.0, 1e6);
    gap_->setStepType(QAbstractSpinBox::AdaptiveDecimalStepType);
    gap_->setKeyboardTracking(false); // looking takes a while in large drawings
    gap_->setToolTip(tl("Ends further apart are left as they are: they are taken for intended."));
    form->addRow(tl("Largest gap to close:"), gap_);
    layout->addLayout(form);

    list_ = new QTreeWidget{this};
    list_->setObjectName(QStringLiteral("problems"));
    list_->setHeaderLabels({tl("Problem"), tl("Layer"), tl("Space")});
    list_->setUniformRowHeights(true);
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list_->header()->setStretchLastSection(false);
    list_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    list_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    list_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    layout->addWidget(list_, 1);

    summary_ = new QLabel{this};
    summary_->setObjectName(QStringLiteral("auditSummary"));
    summary_->setWordWrap(true);
    layout->addWidget(summary_);

    auto* buttons = new QHBoxLayout;
    const auto addButton = [&](const QString& text, const char* name) {
        auto* button = new QPushButton{text, this};
        button->setObjectName(QLatin1String{name});
        button->setAutoDefault(false);
        buttons->addWidget(button);
        return button;
    };
    repair_ = addButton(tl("Repair Selected"), "repairSelected");
    repairAll_ = addButton(tl("Repair All"), "repairAll");
    buttons->addStretch(1);
    auto* close = addButton(tl("Close"), "closeAudit");
    layout->addLayout(buttons);

    connect(repair_, &QPushButton::clicked, this, &AuditDialog::repairSelected);
    connect(repairAll_, &QPushButton::clicked, this, &AuditDialog::repairAll);
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    connect(gap_, &QDoubleSpinBox::valueChanged, this, &AuditDialog::refresh);
    connect(list_, &QTreeWidget::itemSelectionChanged, this, &AuditDialog::updateButtons);
    connect(list_, &QTreeWidget::currentItemChanged, this, [this](const QTreeWidgetItem* row) {
        if (const auto* problem = filling_ ? nullptr : problemOf(row)) {
            const auto shown = *problem; // the drawing may ask for a refresh
            drawing_.show(shown);
        }
    });
    refresh();
}

void AuditDialog::changeEvent(QEvent* event) {
    QDialog::changeEvent(event);
    if (event->type() == QEvent::ActivationChange && isActiveWindow() && drawing_.state() != seen_) {
        refresh();
    }
}

void AuditDialog::refresh() {
    const auto now = drawing_.state();
    if (now.first != seen_.first) { // another drawing, maybe in other units
        const QSignalBlocker quiet{gap_};
        gap_->setValue(drawing_.usualGap());
    }
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    problems_ = drawing_.find(gap_->value());
    QGuiApplication::restoreOverrideCursor();
    seen_ = now;
    fill();
    updateButtons();
}

void AuditDialog::fill() {
    filling_ = true;
    list_->clear();
    std::ranges::for_each(core::commands::kFaults, [this](Fault fault) { addKind(fault); });
    filling_ = false;

    QString text = problems_.empty() ? tl("No problems were found.") : tl("Problems found: %1. Click one to see it in the drawing.").arg(problems_.size());
    if (const QString missing = drawing_.missingFiles(); !missing.isEmpty()) {
        text += QStringLiteral("\n") + tl("Missing files: %1").arg(missing);
    }
    summary_->setText(text);
}

void AuditDialog::addKind(Fault fault) {
    const auto ofKind = std::ranges::equal_range(problems_, fault, {}, &Problem::fault);
    if (ofKind.empty()) {
        return;
    }
    auto* kind = new QTreeWidgetItem{list_, {QStringLiteral("%1 (%2)").arg(titleOf(fault)).arg(ofKind.size())}};
    kind->setData(0, kKind, static_cast<int>(fault));
    kind->setToolTip(0, repairOf(fault));
    kind->setFirstColumnSpanned(true);
    QList<QTreeWidgetItem*> rows;
    for (const auto& problem : ofKind) {
        if (rows.size() == kMostRows) {
            break;
        }
        const QString what = fault == Fault::Gap ? tl("Gap: %1").arg(drawing_.length(problem.gap)) : tl("Objects: %1").arg(problem.objects.size());
        rows << new QTreeWidgetItem{{what, drawing_.layer(problem), drawing_.nameOfSpace(problem.space)}};
        rows.back()->setData(0, kProblem, static_cast<int>(&problem - problems_.data()));
        rows.back()->setToolTip(0, repairOf(fault));
    }
    kind->addChildren(rows);
    constexpr qsizetype kFew = 20;
    kind->setExpanded(rows.size() <= kFew);
}

const AuditDialog::Problem* AuditDialog::problemOf(const QTreeWidgetItem* row) const {
    const auto at = row != nullptr ? row->data(0, kProblem) : QVariant{};
    return at.isValid() ? &problems_[static_cast<std::size_t>(at.toInt())] : nullptr;
}

void AuditDialog::repairSelected() {
    std::vector<Problem> chosen;
    std::vector<Fault> whole;
    for (const auto* row : list_->selectedItems()) {
        if (const auto* problem = problemOf(row)) {
            chosen.push_back(*problem);
        } else {
            whole.push_back(static_cast<Fault>(row->data(0, kKind).toInt()));
        }
    }
    repair(chosen, whole);
}

void AuditDialog::repairAll() {
    repair({}, core::commands::kFaults);
}

void AuditDialog::repair(std::span<const Problem> chosen, std::span<const Fault> whole) {
    if (drawing_.state() != seen_) {
        refresh(); // what was chosen may not be there any more
        return;
    }
    drawing_.repair(gap_->value(), chosen, whole);
    refresh();
    summary_->setText(tl("Repaired. UNDO takes it back.") + QStringLiteral("\n") + summary_->text());
}

void AuditDialog::updateButtons() {
    repair_->setEnabled(!list_->selectedItems().isEmpty());
    repairAll_->setEnabled(!problems_.empty());
}

} // namespace pongocad::ui
