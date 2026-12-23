#include "PatternChooser.hpp"

#include "Translated.hpp"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace microcad::ui {

PatternChooser::PatternChooser(
    const QString& title, const std::vector<Item>& items, const QSize& iconSize, bool inches, QWidget* parent
) : QDialog{parent} {
    setObjectName(QStringLiteral("patternChooser"));
    setWindowTitle(title);
    resize(640, 560);
    auto* layout = new QVBoxLayout{this};
    layout->addWidget(new QLabel{tl("Choose what to load. Hold Ctrl or Shift to choose more.")});
    auto* search = new QLineEdit;
    search->setObjectName(QStringLiteral("patternSearch"));
    search->setPlaceholderText(tl("Search by name or description"));
    search->setClearButtonEnabled(true);
    connect(search, &QLineEdit::textChanged, this, &PatternChooser::filter);
    layout->addWidget(search);

    list_ = new QTreeWidget;
    list_->setObjectName(QStringLiteral("patternList"));
    list_->setHeaderLabels({tl("Name"), tl("Description")});
    list_->setRootIsDecorated(false);
    list_->setUniformRowHeights(true);
    list_->setIconSize(iconSize);
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    for (const auto& item : items) {
        auto* row = new QTreeWidgetItem{list_, {item.name, item.description}};
        row->setIcon(0, item.icon);
        if (!item.note.isEmpty()) {
            row->setText(1, item.description.isEmpty() ? item.note : QStringLiteral("%1 — %2").arg(item.description, item.note));
        }
        row->setToolTip(1, row->text(1));
    }
    list_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    connect(list_, &QTreeWidget::itemSelectionChanged, this, &PatternChooser::refreshButton);
    layout->addWidget(list_, 1);

    auto* row = new QHBoxLayout;
    auto* all = new QPushButton{tl("Select All")};
    all->setObjectName(QStringLiteral("patternAll"));
    all->setAutoDefault(false);
    connect(all, &QPushButton::clicked, this, &PatternChooser::chooseAll);
    row->addWidget(all);
    row->addStretch(1);
    row->addWidget(new QLabel{tl("Sizes in the file:")});
    units_ = new QComboBox;
    units_->setObjectName(QStringLiteral("patternUnits"));
    units_->addItem(tl("Millimeters (as in acadiso)"));
    units_->addItem(tl("Inches (as in acad)"));
    units_->setCurrentIndex(inches ? 1 : 0);
    row->addWidget(units_);
    layout->addLayout(row);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    load_ = buttons->button(QDialogButtonBox::Ok);
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    refreshButton();
}

std::vector<std::size_t> PatternChooser::chosen() const {
    std::vector<std::size_t> out;
    for (int i = 0; i < list_->topLevelItemCount(); ++i) {
        const auto* item = list_->topLevelItem(i);
        if (item->isSelected() && !item->isHidden()) {
            out.push_back(static_cast<std::size_t>(i));
        }
    }
    return out;
}

bool PatternChooser::inInches() const {
    return units_->currentIndex() == 1;
}

void PatternChooser::chooseAll() {
    list_->selectAll(); // of those that can be seen
}

void PatternChooser::filter(const QString& text) {
    for (int i = 0; i < list_->topLevelItemCount(); ++i) {
        auto* item = list_->topLevelItem(i);
        const QString words = text.trimmed();
        item->setHidden(!item->text(0).contains(words, Qt::CaseInsensitive) && !item->text(1).contains(words, Qt::CaseInsensitive));
    }
    refreshButton();
}

void PatternChooser::refreshButton() {
    const auto count = chosen().size();
    load_->setEnabled(count > 0);
    load_->setText(count > 0 ? tl("Load (%1)").arg(count) : tl("Load"));
}

} // namespace microcad::ui
