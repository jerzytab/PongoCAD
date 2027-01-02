#include "NoteDialog.hpp"

#include "NoteLook.hpp"
#include "Translated.hpp"

#include <pongocad/ui/ImageStore.hpp>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include <utility>

namespace pongocad::ui {

NoteDialog::NoteDialog(core::model::Note note, QString folder, QWidget* parent)
    : QDialog{parent}, note_{std::move(note)}, folder_{std::move(folder)} {
    setObjectName(QStringLiteral("noteDialog"));
    setWindowTitle(note_.text.empty() ? tl("Note") : tl("Note %1").arg(note_.number));
    setMinimumWidth(440);
    auto* layout = new QVBoxLayout{this};
    text_ = new QPlainTextEdit{QString::fromStdString(note_.text), this};
    text_->setObjectName(QStringLiteral("noteText"));
    text_->setPlaceholderText(tl("What is wrong, or what is to be done"));
    text_->setTabChangesFocus(true);
    layout->addWidget(text_, 1);

    auto* form = new QFormLayout;
    state_ = new QComboBox{this};
    state_->setObjectName(QStringLiteral("noteState"));
    for (const auto state : {core::model::NoteState::Open, core::model::NoteState::InProgress, core::model::NoteState::Done}) {
        state_->addItem(noteStateName(state), static_cast<int>(state));
    }
    state_->setCurrentIndex(static_cast<int>(note_.state));
    form->addRow(tl("State:"), state_);
    author_ = new QLineEdit{QString::fromStdString(note_.author), this};
    author_->setObjectName(QStringLiteral("noteAuthor"));
    form->addRow(tl("Written by:"), author_);

    auto* choose = new QPushButton{tl("Choose..."), this};
    choose->setObjectName(QStringLiteral("notePhoto"));
    choose->setAutoDefault(false);
    remove_ = new QPushButton{tl("Remove"), this};
    remove_->setObjectName(QStringLiteral("notePhotoRemove"));
    remove_->setAutoDefault(false);
    auto* row = new QHBoxLayout;
    row->addWidget(choose);
    row->addWidget(remove_);
    row->addStretch(1);
    form->addRow(tl("Photo:"), row);
    layout->addLayout(form);
    photo_ = new QLabel{this};
    photo_->setAlignment(Qt::AlignCenter);
    photo_->setWordWrap(true);
    layout->addWidget(photo_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    ok_ = buttons->button(QDialogButtonBox::Ok);
    ok_->setObjectName(QStringLiteral("noteOk"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    layout->addWidget(buttons);

    connect(choose, &QPushButton::clicked, this, &NoteDialog::choosePhoto);
    connect(remove_, &QPushButton::clicked, this, [this] { setPhoto({}); });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    const auto check = [this] { ok_->setEnabled(!text_->toPlainText().trimmed().isEmpty()); };
    connect(text_, &QPlainTextEdit::textChanged, this, check);
    check();
    setPhoto(QString::fromStdString(note_.picture));
    text_->setFocus();
}

core::model::Note NoteDialog::note() const {
    auto out = note_;
    out.text = text_->toPlainText().trimmed().toStdString();
    out.state = static_cast<core::model::NoteState>(state_->currentData().toInt());
    out.author = author_->text().trimmed().toStdString();
    return out;
}

void NoteDialog::choosePhoto() {
    const auto file = QFileDialog::getOpenFileName(this, tl("Photo of the Note"), folder_, imageFilter());
    if (!file.isEmpty()) {
        setPhoto(QDir::cleanPath(QFileInfo{file}.absoluteFilePath()));
    }
}

void NoteDialog::setPhoto(const QString& file) {
    note_.picture = file.toStdString();
    remove_->setEnabled(!file.isEmpty());
    photo_->setVisible(!file.isEmpty());
    if (file.isEmpty()) {
        return;
    }
    constexpr int kLongest = 260;
    if (const auto image = photoFrom(file, kLongest); !image.isNull()) {
        photo_->setPixmap(QPixmap::fromImage(image));
    } else {
        photo_->setText(tl("The photo is missing: %1").arg(QDir::toNativeSeparators(file)));
    }
    photo_->setToolTip(QDir::toNativeSeparators(file));
}

} // namespace pongocad::ui
