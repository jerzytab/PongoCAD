#include "NotesDialog.hpp"

#include "NoteLook.hpp"
#include "Translated.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

using core::model::Note;
using core::model::NoteState;

NotesDialog::NotesDialog(Drawing drawing, QWidget* parent) : QDialog{parent, Qt::Tool}, drawing_{std::move(drawing)} {
    setObjectName(QStringLiteral("notesDialog"));
    setWindowTitle(tl("Notes"));
    resize(520, 420);
    auto* layout = new QVBoxLayout{this};

    auto* top = new QHBoxLayout;
    top->addWidget(new QLabel{tl("Show:"), this});
    states_ = new QComboBox{this};
    states_->setObjectName(QStringLiteral("noteStates"));
    states_->addItem(tl("All notes"), -1);
    for (const auto state : {NoteState::Open, NoteState::InProgress, NoteState::Done}) {
        states_->addItem(noteStateName(state), static_cast<int>(state));
    }
    top->addWidget(states_);
    top->addStretch(1);
    pins_ = new QCheckBox{tl("Pins on the drawing"), this};
    pins_->setObjectName(QStringLiteral("notePins"));
    top->addWidget(pins_);
    layout->addLayout(top);

    list_ = new QTreeWidget{this};
    list_->setObjectName(QStringLiteral("notes"));
    list_->setHeaderLabels({QStringLiteral("#"), tl("Note"), tl("State"), tl("Written")});
    list_->setRootIsDecorated(false);
    list_->setUniformRowHeights(true);
    list_->header()->setStretchLastSection(false);
    list_->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    list_->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    layout->addWidget(list_, 1);
    summary_ = new QLabel{this};
    summary_->setObjectName(QStringLiteral("notesSummary"));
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
    edit_ = addButton(tl("Edit..."), "editNote");
    remove_ = addButton(tl("Delete"), "removeNote");
    buttons->addStretch(1);
    report_ = addButton(tl("PDF Report..."), "notesReport");
    auto* close = addButton(tl("Close"), "closeNotes");
    layout->addLayout(buttons);

    connect(states_, &QComboBox::currentIndexChanged, this, &NotesDialog::fill);
    connect(pins_, &QCheckBox::toggled, this, [this](bool on) {
        if (!filling_) {
            drawing_.showPins(on);
        }
    });
    connect(list_, &QTreeWidget::currentItemChanged, this, [this] {
        updateButtons();
        if (const auto note = filling_ ? std::nullopt : current()) {
            drawing_.show(*note);
        }
    });
    const auto edit = [this] {
        if (const auto note = current()) {
            drawing_.edit(*note);
            follow();
        }
    };
    connect(list_, &QTreeWidget::itemDoubleClicked, this, edit);
    connect(edit_, &QPushButton::clicked, this, edit);
    connect(remove_, &QPushButton::clicked, this, [this] {
        if (const auto note = current()) {
            drawing_.remove(note->number);
            follow();
        }
    });
    connect(report_, &QPushButton::clicked, this, [this] { drawing_.report(listed_); });
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    follow();
}

void NotesDialog::follow() {
    if (drawing_.state() != seen_) {
        seen_ = drawing_.state();
        fill();
    }
}

void NotesDialog::select(std::uint64_t number) {
    follow();
    const auto find = [&] { return std::ranges::find(listed_, number, &Note::number); };
    if (find() == listed_.end()) {
        states_->setCurrentIndex(0);
    }
    if (const auto note = find(); note != listed_.end()) {
        list_->setCurrentItem(list_->topLevelItem(static_cast<int>(note - listed_.begin())));
    }
}

void NotesDialog::fill() {
    const auto chosen = current();
    filling_ = true;
    pins_->setChecked(drawing_.arePinsShown());
    list_->clear();
    listed_ = drawing_.notes();
    const auto all = listed_.size();
    const auto count = [&](NoteState state) { return std::ranges::count(listed_, state, &Note::state); };
    summary_->setText(
        listed_.empty() ? tl("There are no notes. Select objects and choose Insert > Note about Objects.")
                        : tl("Notes: %1. To do: %2, in progress: %3, done: %4.").arg(all).arg(count(NoteState::Open)).arg(count(NoteState::InProgress)).arg(count(NoteState::Done))
    );
    if (const int wanted = states_->currentData().toInt(); wanted >= 0) {
        std::erase_if(listed_, [&](const Note& note) { return static_cast<int>(note.state) != wanted; });
    }
    for (const auto& note : listed_) {
        const auto text = QString::fromStdString(note.text);
        auto* row = new QTreeWidgetItem{list_, {QString::number(note.number), text.section(QLatin1Char{'\n'}, 0, 0), noteStateName(note.state), noteOrigin(note)}};
        row->setForeground(2, noteColor(note.state).lighter(130));
        row->setToolTip(1, drawing_.hasObjects(note) ? text : text + QStringLiteral("\n\n") + tl("Its objects were erased."));
        if (chosen && chosen->number == note.number) {
            list_->setCurrentItem(row);
        }
    }
    filling_ = false;
    updateButtons();
}

std::optional<Note> NotesDialog::current() const {
    const int row = list_->indexOfTopLevelItem(list_->currentItem());
    return row >= 0 && static_cast<std::size_t>(row) < listed_.size() ? std::optional{listed_[static_cast<std::size_t>(row)]} : std::nullopt;
}

void NotesDialog::updateButtons() {
    const bool any = list_->currentItem() != nullptr;
    edit_->setEnabled(any);
    remove_->setEnabled(any);
    report_->setEnabled(!listed_.empty());
}

} // namespace pongocad::ui
