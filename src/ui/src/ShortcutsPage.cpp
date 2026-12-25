#include "ShortcutsPage.hpp"

#include "Translated.hpp"

#include <microcad/ui/Theme.hpp>

#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace microcad::ui {

namespace {

enum Column { kTitle, kCommand, kKeys };

} // namespace

ShortcutsPage::ShortcutsPage(QWidget* parent) : QWidget{parent} {
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    search_ = new QLineEdit;
    search_->setObjectName(QStringLiteral("shortcutSearch"));
    search_->setPlaceholderText(tl("Search by name, command or keys"));
    search_->setClearButtonEnabled(true);
    connect(search_, &QLineEdit::textChanged, this, &ShortcutsPage::filter);
    layout->addWidget(search_);

    list_ = new QTreeWidget;
    list_->setObjectName(QStringLiteral("shortcutList"));
    list_->setHeaderLabels({tl("Action"), tl("Command name"), tl("Keys")});
    list_->setRootIsDecorated(false);
    list_->setUniformRowHeights(true);
    list_->setMinimumHeight(320);
    list_->header()->setStretchLastSection(false);
    list_->header()->setSectionResizeMode(kTitle, QHeaderView::Stretch);
    list_->header()->setSectionResizeMode(kCommand, QHeaderView::ResizeToContents);
    list_->header()->setSectionResizeMode(kKeys, QHeaderView::ResizeToContents);
    connect(list_, &QTreeWidget::currentItemChanged, this, &ShortcutsPage::refreshEditor);
    layout->addWidget(list_, 1);

    auto* row = new QHBoxLayout;
    row->setSpacing(6);
    keyButtons_ = new QHBoxLayout;
    keyButtons_->setSpacing(6);
    row->addLayout(keyButtons_);
    pressed_ = new QKeySequenceEdit;
    pressed_->setObjectName(QStringLiteral("shortcutKeys"));
    pressed_->setMaximumSequenceLength(1);
    pressed_->setClearButtonEnabled(true);
    connect(pressed_, &QKeySequenceEdit::keySequenceChanged, this, &ShortcutsPage::checkPressed);
    row->addWidget(pressed_, 1);
    assign_ = new QPushButton{tl("Assign")};
    assign_->setObjectName(QStringLiteral("shortcutAssign"));
    connect(assign_, &QPushButton::clicked, this, &ShortcutsPage::assignPressed);
    row->addWidget(assign_);
    restore_ = new QPushButton{tl("Restore This One")};
    restore_->setObjectName(QStringLiteral("shortcutRestore"));
    connect(restore_, &QPushButton::clicked, this, [this] {
        if (const auto* action = chosen()) {
            auto now = shortcuts_;
            now.restore(action->action);
            change(now);
        }
    });
    row->addWidget(restore_);
    layout->addLayout(row);

    note_ = new QLabel;
    note_->setObjectName(QStringLiteral("shortcutNote"));
    note_->setTextFormat(Qt::PlainText);
    note_->setWordWrap(true);
    note_->setMinimumHeight(note_->fontMetrics().lineSpacing() * 2); // the list does not jump
    note_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    layout->addWidget(note_);

    restoreAll_ = new QPushButton{tl("Restore All Shortcuts")};
    restoreAll_->setObjectName(QStringLiteral("shortcutRestoreAll"));
    connect(restoreAll_, &QPushButton::clicked, this, [this] { change({}); });
    layout->addWidget(restoreAll_, 0, Qt::AlignLeft);
    refreshEditor();
}

void ShortcutsPage::setActions(std::vector<KeyActionRow> rows) {
    const auto* before = chosen();
    const QString action = before != nullptr ? before->action : QString{};
    list_->clear();
    rows_ = std::move(rows);
    for (const auto& row : rows_) {
        auto* item = new QTreeWidgetItem{list_, {row.title, row.command, {}}};
        if (row.action == action) {
            list_->setCurrentItem(item);
        }
    }
    showKeys();
    filter();
    refreshEditor();
}

void ShortcutsPage::setValue(const Shortcuts& shortcuts) {
    if (shortcuts_ != shortcuts) {
        shortcuts_ = shortcuts;
        showKeys();
        refreshEditor();
    }
}

const KeyActionRow* ShortcutsPage::chosen() const {
    const int index = list_->indexOfTopLevelItem(list_->currentItem());
    return index >= 0 ? &rows_[static_cast<std::size_t>(index)] : nullptr;
}

void ShortcutsPage::showKeys() {
    for (int i = 0; i < list_->topLevelItemCount(); ++i) {
        const auto& action = rows_[static_cast<std::size_t>(i)].action;
        auto* item = list_->topLevelItem(i);
        item->setText(kKeys, shortcuts_.text(action));
        item->setData(kKeys, Qt::ForegroundRole, shortcuts_.isChanged(action) ? QVariant{QColor{Shade{0xff7ba7ff}}} : QVariant{});
    }
    restoreAll_->setEnabled(shortcuts_.isChanged());
}

void ShortcutsPage::filter() {
    const QString text = search_->text().trimmed();
    for (int i = 0; i < list_->topLevelItemCount(); ++i) {
        auto* item = list_->topLevelItem(i);
        const bool found = std::ranges::any_of(
            std::initializer_list<int>{kTitle, kCommand, kKeys},
            [&](int column) { return item->text(column).contains(text, Qt::CaseInsensitive); }
        );
        item->setHidden(!found);
    }
}

void ShortcutsPage::refreshEditor() {
    while (auto* old = keyButtons_->takeAt(0)) {
        if (auto* widget = old->widget()) {
            widget->hide();
            widget->deleteLater(); // it may be the one clicked
        }
        delete old;
    }
    pressed_->clear();
    const auto* action = chosen();
    pressed_->setEnabled(action != nullptr);
    restore_->setEnabled(action != nullptr && shortcuts_.isChanged(action->action));
    if (action != nullptr) {
        const auto keys = shortcuts_.of(action->action);
        for (const auto& one : keys) {
            auto* button = new QPushButton{one.toString(QKeySequence::NativeText) + QStringLiteral("  ×")};
            button->setObjectName(QStringLiteral("shortcutRemove"));
            button->setToolTip(tl("Remove this shortcut"));
            connect(button, &QPushButton::clicked, this, [this, id = action->action, one] {
                auto left = shortcuts_.of(id);
                left.removeAll(one);
                auto now = shortcuts_;
                now.set(id, left);
                change(now);
            });
            keyButtons_->addWidget(button);
        }
        if (keys.isEmpty()) {
            keyButtons_->addWidget(new QLabel{tl("No shortcut")});
        }
    }
    checkPressed();
}

void ShortcutsPage::checkPressed() {
    if (auto* field = pressed_->findChild<QLineEdit*>()) {
        field->setPlaceholderText(tl("Press the new keys")); // Qt brings its own back
    }
    const auto keys = pressed_->keySequence();
    const auto* action = chosen();
    if (keys.isEmpty() || action == nullptr) {
        assign_->setEnabled(false);
        note_->clear();
        return;
    }
    const QString shown = keys.toString(QKeySequence::NativeText);
    const QString refusal = Shortcuts::refusal(keys);
    const QString taken = shortcuts_.actionWith(keys);
    assign_->setEnabled(refusal.isEmpty() && taken != action->action);
    if (!refusal.isEmpty()) {
        note_->setText(refusal);
    } else if (taken.isEmpty()) {
        note_->setText(tl("%1 is free.").arg(shown));
    } else if (taken == action->action) {
        note_->setText(tl("%1 already belongs to this action.").arg(shown));
    } else {
        const auto row = std::ranges::find(rows_, taken, &KeyActionRow::action);
        note_->setText(tl("%1 now starts “%2”. After Assign it will be taken from there.")
                           .arg(shown, row != rows_.end() ? row->title : taken)); // a script that is gone
    }
}

void ShortcutsPage::assignPressed() {
    if (const auto* action = chosen()) {
        auto now = shortcuts_;
        now.set(action->action, now.of(action->action) << pressed_->keySequence());
        change(now);
    }
}

void ShortcutsPage::change(const Shortcuts& shortcuts) {
    setValue(shortcuts);
    emit edited(shortcuts_);
}

} // namespace microcad::ui
