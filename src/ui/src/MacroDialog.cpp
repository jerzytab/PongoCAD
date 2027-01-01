#include <pongocad/ui/MacroDialog.hpp>

#include "Translated.hpp"

#include <pongocad/ui/Theme.hpp>

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

using automation::Macro;

MacroDialog::MacroDialog(Actions actions, QWidget* parent) : QDialog{parent}, actions_{std::move(actions)} {
    setWindowTitle(tl("Macros"));
    resize(840, 480);
    askUnsaved_ = [this] {
        QMessageBox box{QMessageBox::Warning, tl("Macros"), tl("Save changes to the macro?"), QMessageBox::NoButton, this};
        const auto* save = box.addButton(tl("Save"), QMessageBox::AcceptRole);
        const auto* discard = box.addButton(tl("Don't Save"), QMessageBox::DestructiveRole);
        box.addButton(tl("Cancel"), QMessageBox::RejectRole);
        box.exec();
        return box.clickedButton() == save ? Unsaved::Save : box.clickedButton() == discard ? Unsaved::Discard : Unsaved::Cancel;
    };
    askRemove_ = [this](const QString& name) {
        QMessageBox box{QMessageBox::Warning, tl("Macros"), tl("Delete the macro %1?").arg(name), QMessageBox::NoButton, this};
        const auto* yes = box.addButton(tl("Delete"), QMessageBox::DestructiveRole);
        box.setDefaultButton(box.addButton(tl("Cancel"), QMessageBox::RejectRole));
        box.exec();
        return box.clickedButton() == yes;
    };

    const auto button = [this](const char* name, const QString& text, auto action) {
        auto* out = new QPushButton{text, this};
        out->setObjectName(QLatin1String{name});
        out->setAutoDefault(false);
        connect(out, &QPushButton::clicked, this, action);
        return out;
    };
    list_ = new QListWidget{this};
    list_->setObjectName(QStringLiteral("macroList"));
    list_->setFixedWidth(190);
    connect(list_, &QListWidget::currentRowChanged, this, &MacroDialog::select);
    auto* left = new QVBoxLayout;
    left->addWidget(list_, 1);
    auto* below = new QHBoxLayout;
    below->addWidget(button("macroNew", tl("New"), [this] { add(); }));
    remove_ = button("macroRemove", tl("Delete"), [this] { removeShown(); });
    below->addWidget(remove_);
    left->addLayout(below);

    name_ = new QLineEdit{this};
    name_->setObjectName(QStringLiteral("macroName"));
    name_->setPlaceholderText(tl("The word that starts the macro"));
    title_ = new QLineEdit{this};
    title_->setObjectName(QStringLiteral("macroTitle"));
    lines_ = new QPlainTextEdit{this};
    lines_->setObjectName(QStringLiteral("macroLines"));
    lines_->setTabChangesFocus(true);
    lines_->setLineWrapMode(QPlainTextEdit::NoWrap);
    lines_->setStyleSheet(QStringLiteral("font-family: 'Consolas', 'DejaVu Sans Mono', monospace; font-size: 13px;"));
    pressed_ = new QKeySequenceEdit{this};
    pressed_->setObjectName(QStringLiteral("macroKeys"));
    pressed_->setMaximumSequenceLength(1);
    pressed_->setClearButtonEnabled(true);
    auto* hint = new QLabel{tl(
        "One command in each line, with its answers after spaces, as in the command line.\n"
        "?  waits for you to pick or type      \"\"  is Enter      \"two words\"  is one answer\n"
        "P \"\"  takes the objects selected before the macro. A command left unfinished is finished by you."
    ), this};
    hint->setTextFormat(Qt::PlainText);
    hint->setWordWrap(true);
    hint->setStyleSheet(Theme::css(QStringLiteral("color: #868a91;")));
    auto* form = new QFormLayout;
    form->addRow(tl("Name:"), name_);
    form->addRow(tl("Description:"), title_);
    form->addRow(tl("Commands:"), lines_);
    form->addRow(QString{}, hint);
    form->addRow(tl("Shortcut:"), pressed_);
    note_ = new QLabel{this};
    note_->setObjectName(QStringLiteral("macroNote"));
    note_->setTextFormat(Qt::PlainText);
    note_->setWordWrap(true);
    note_->setMinimumHeight(note_->fontMetrics().lineSpacing() * 2);
    note_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    auto* right = new QVBoxLayout;
    right->addLayout(form, 1);
    right->addWidget(note_);

    auto* top = new QHBoxLayout;
    top->addLayout(left);
    top->addLayout(right, 1);
    auto* layout = new QVBoxLayout{this};
    layout->addLayout(top, 1);

    auto* buttons = new QDialogButtonBox{this};
    program_ = button("macroProgram", tl("Open in Script Editor"), [this] {
        if (mayLeave() && !before_.isEmpty()) {
            actions_.openAsProgram(before_);
            QDialog::reject();
        }
    });
    buttons->addButton(program_, QDialogButtonBox::ActionRole);
    save_ = button("macroSave", tl("Save"), [this] { (void)save(); });
    buttons->addButton(save_, QDialogButtonBox::ActionRole);
    run_ = button("macroRun", tl("Run"), [this] {
        if (!isChanged() || save()) {
            chosen_ = before_;
            accept();
        }
    });
    buttons->addButton(run_, QDialogButtonBox::ActionRole);
    buttons->addButton(button("macroClose", tl("Close"), [this] { reject(); }), QDialogButtonBox::ActionRole);
    layout->addWidget(buttons);

    connect(name_, &QLineEdit::textChanged, this, &MacroDialog::refresh);
    connect(title_, &QLineEdit::textChanged, this, &MacroDialog::refresh);
    connect(lines_, &QPlainTextEdit::textChanged, this, &MacroDialog::refresh);
    connect(pressed_, &QKeySequenceEdit::keySequenceChanged, this, &MacroDialog::refresh);
    fill({});
}

void MacroDialog::fill(const QString& selected) {
    macros_ = actions_.macros();
    int row = macros_.empty() ? -1 : 0;
    {
        const QSignalBlocker quiet{list_};
        list_->clear();
        for (std::size_t i = 0; i < macros_.size(); ++i) {
            auto* item = new QListWidgetItem{macros_[i].name, list_};
            item->setToolTip(macros_[i].title);
            row = macros_[i].name == selected ? static_cast<int>(i) : row;
        }
        list_->setCurrentRow(row);
    }
    if (row >= 0) {
        show(macros_[static_cast<std::size_t>(row)], macros_[static_cast<std::size_t>(row)].name);
    } else {
        show({}, {});
    }
}

void MacroDialog::show(const Macro& macro, const QString& before) {
    shown_ = macro;
    before_ = before;
    keys_ = before.isEmpty() ? QKeySequence{} : actions_.shortcuts().of(before).value(0);
    {
        const QSignalBlocker one{name_};
        const QSignalBlocker two{title_};
        const QSignalBlocker three{lines_};
        const QSignalBlocker four{pressed_};
        name_->setText(macro.name);
        title_->setText(macro.title);
        lines_->setPlainText(macro.lines.join(QLatin1Char{'\n'}));
        pressed_->setKeySequence(keys_);
    }
    refresh();
}

void MacroDialog::select(int row) {
    if (row < 0 || row >= static_cast<int>(macros_.size())) {
        return;
    }
    const auto wanted = macros_[static_cast<std::size_t>(row)].name;
    if (!mayLeave()) {
        const auto now = std::ranges::find(macros_, before_, &Macro::name);
        const QSignalBlocker quiet{list_};
        list_->setCurrentRow(now == macros_.end() ? -1 : static_cast<int>(now - macros_.begin()));
        return;
    }
    fill(wanted); // saving may have changed the list
}

void MacroDialog::add() {
    if (!mayLeave()) {
        return;
    }
    fill(before_);
    {
        const QSignalBlocker quiet{list_};
        list_->setCurrentRow(-1);
        list_->clearSelection();
    }
    show({}, {});
    name_->setFocus();
}

void MacroDialog::removeShown() {
    if (!before_.isEmpty() && askRemove_(before_)) {
        actions_.remove(before_);
        fill({});
    }
}

Macro MacroDialog::typed() const {
    auto lines = lines_->toPlainText().split(QLatin1Char{'\n'});
    while (!lines.isEmpty() && lines.constLast().trimmed().isEmpty()) {
        lines.removeLast();
    }
    return {name_->text().trimmed().toUpper(), title_->text().simplified(), lines};
}

bool MacroDialog::isChanged() const { return typed() != shown_ || pressed_->keySequence() != keys_; }

bool MacroDialog::save() {
    const auto macro = typed();
    if (const auto why = actions_.save(macro, before_, pressed_->keySequence()); !why.isEmpty()) {
        tell(why, true);
        return false;
    }
    fill(macro.name);
    tell(tl("Saved. %1 typed in the command line starts the macro.").arg(macro.name), false);
    return true;
}

bool MacroDialog::mayLeave() {
    if (!isChanged()) {
        return true;
    }
    const auto answer = askUnsaved_();
    return answer == Unsaved::Discard || (answer == Unsaved::Save && save());
}

void MacroDialog::reject() {
    if (mayLeave()) {
        QDialog::reject();
    }
}

void MacroDialog::tell(const QString& text, bool wrong) {
    note_->setStyleSheet(wrong ? Theme::css(QStringLiteral("color: #db5c5c;")) : QString{});
    note_->setText(text);
}

void MacroDialog::refresh() {
    const auto keys = pressed_->keySequence();
    const auto refusal = keys.isEmpty() ? QString{} : Shortcuts::refusal(keys);
    const auto taken = keys.isEmpty() || keys == keys_ ? QString{} : actions_.shortcuts().actionWith(keys);
    if (!refusal.isEmpty()) {
        tell(refusal, true);
    } else if (!taken.isEmpty()) {
        tell(tl("%1 now starts “%2”. After Save it will be taken from there.").arg(keys.toString(QKeySequence::NativeText), actions_.titleOf(taken)), false);
    } else {
        tell({}, false);
    }
    const auto macro = typed();
    const bool ready = refusal.isEmpty() && !macro.name.isEmpty() && !macro.lines.isEmpty();
    save_->setEnabled(ready && isChanged());
    run_->setEnabled(ready);
    remove_->setEnabled(!before_.isEmpty());
    program_->setEnabled(!before_.isEmpty());
}

} // namespace pongocad::ui
