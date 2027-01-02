#include "GesturesPage.hpp"

#include "Translated.hpp"

#include <QComboBox>
#include <QCompleter>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

namespace pongocad::ui {

GesturesPage::GesturesPage(QWidget* parent) : QWidget{parent} {
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    auto* form = new QFormLayout;
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(10);
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    layout->addLayout(form);
    for (int side = 0; side < MouseGestures::kCount; ++side) {
        auto* list = new QComboBox;
        list->setObjectName(QStringLiteral("gesture%1").arg(side));
        list->setFixedWidth(340);
        list->setEditable(true);
        list->setInsertPolicy(QComboBox::NoInsert);
        list->setMaxVisibleItems(16);
        list->completer()->setCompletionMode(QCompleter::PopupCompletion);
        list->completer()->setFilterMode(Qt::MatchContains);
        connect(list, &QComboBox::activated, this, [this, list, side](int index) { choose(side, list->itemData(index).toString()); });
        connect(list->lineEdit(), &QLineEdit::editingFinished, this, [this, list, side] {
            const int index = list->findText(list->currentText().trimmed(), Qt::MatchFixedString);
            index >= 0 ? choose(side, list->itemData(index).toString()) : showChosen();
        });
        form->addRow(tl(MouseGestures::nameOf(side)) + QLatin1Char{':'}, list);
        lists_[static_cast<std::size_t>(side)] = list;
    }
    restore_ = new QPushButton{tl("Restore Gestures")};
    restore_->setObjectName(QStringLiteral("gesturesRestore"));
    connect(restore_, &QPushButton::clicked, this, [this] {
        gestures_ = {};
        showChosen();
        emit edited(gestures_);
    });
    layout->addWidget(restore_, 0, Qt::AlignLeft);
}

void GesturesPage::setActions(std::vector<KeyActionRow> rows) {
    std::ranges::sort(rows, [](const auto& a, const auto& b) { return a.title.localeAwareCompare(b.title) < 0; });
    for (auto* list : lists_) {
        list->clear();
        list->addItem(tl("None"), QString{});
        for (const auto& row : rows) {
            const bool plain = row.command.isEmpty() || row.command == row.title;
            list->addItem(plain ? row.title : QStringLiteral("%1 (%2)").arg(row.title, row.command), row.action);
        }
    }
    showChosen();
}

void GesturesPage::setValue(const MouseGestures& gestures) {
    gestures_ = gestures;
    showChosen();
}

void GesturesPage::choose(int side, const QString& action) {
    if (gestures_.at(side) != action) {
        gestures_.set(side, action);
        emit edited(gestures_);
    }
    showChosen();
}

void GesturesPage::showChosen() {
    for (int side = 0; side < MouseGestures::kCount; ++side) {
        auto* list = lists_[static_cast<std::size_t>(side)];
        const auto& action = gestures_.at(side);
        if (list->count() > 0 && list->findData(action) < 0) { // of a script that is not there now
            list->addItem(action, action);
        }
        list->setCurrentIndex(list->findData(action));
        if (list->currentIndex() >= 0) {
            list->setEditText(list->currentText());
            list->lineEdit()->setText(list->itemText(list->currentIndex()));
            list->lineEdit()->setCursorPosition(0);
        }
    }
    restore_->setEnabled(gestures_ != MouseGestures{});
}

} // namespace pongocad::ui
