#include <pongocad/ui/HyperlinkDialog.hpp>

#include "Translated.hpp"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include <utility>

namespace pongocad::ui {

HyperlinkDialog::HyperlinkDialog(const core::model::Hyperlink& link, const QStringList& places, QString folder, QWidget* parent)
    : QDialog{parent}, folder_{std::move(folder)} {
    setWindowTitle(tl("Hyperlink"));
    setMinimumWidth(480);
    auto* layout = new QVBoxLayout{this};
    auto* form = new QFormLayout;

    address_ = new QLineEdit{QString::fromStdString(link.address), this};
    address_->setObjectName(QStringLiteral("linkAddress"));
    address_->setPlaceholderText(tl("https://... or a file; empty: this drawing"));
    auto* browse = new QPushButton{tl("File..."), this};
    browse->setAutoDefault(false);
    connect(browse, &QPushButton::clicked, this, &HyperlinkDialog::chooseFile);
    auto* row = new QHBoxLayout;
    row->addWidget(address_, 1);
    row->addWidget(browse);
    form->addRow(tl("Address:"), row);

    place_ = new QComboBox{this};
    place_->setObjectName(QStringLiteral("linkPlace"));
    place_->setEditable(true);
    place_->addItem(QString{});
    place_->addItems(places);
    place_->setCurrentText(QString::fromStdString(link.place));
    place_->setToolTip(tl("A named view or a layout to show in this drawing or in the one at the address"));
    form->addRow(tl("View or layout:"), place_);

    description_ = new QLineEdit{QString::fromStdString(link.description), this};
    description_->setObjectName(QStringLiteral("linkDescription"));
    form->addRow(tl("Description:"), description_);
    layout->addLayout(form);

    auto* note = new QLabel{tl("Hold Ctrl and click the object to open the link."), this};
    note->setWordWrap(true);
    layout->addWidget(note);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    ok_ = buttons->button(QDialogButtonBox::Ok);
    ok_->setObjectName(QStringLiteral("linkOk"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    if (link.isSet()) {
        auto* remove = buttons->addButton(tl("Remove Link"), QDialogButtonBox::ResetRole);
        remove->setObjectName(QStringLiteral("linkRemove"));
        remove->setAutoDefault(false);
        connect(remove, &QPushButton::clicked, this, &HyperlinkDialog::removeLink);
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(address_, &QLineEdit::textChanged, this, &HyperlinkDialog::refresh);
    connect(place_, &QComboBox::editTextChanged, this, &HyperlinkDialog::refresh);
    refresh();
}

core::model::Hyperlink HyperlinkDialog::hyperlink() const {
    return {
        address_->text().trimmed().toStdString(), place_->currentText().trimmed().toStdString(),
        description_->text().trimmed().toStdString()
    };
}

void HyperlinkDialog::chooseFile() {
    const auto path = QFileDialog::getOpenFileName(this, tl("File to Open"), folder_);
    if (path.isEmpty()) {
        return;
    }
    const bool inside = !folder_.isEmpty() && path.startsWith(QDir{folder_}.absolutePath() + QLatin1Char{'/'}, Qt::CaseInsensitive);
    address_->setText(inside ? QDir{folder_}.relativeFilePath(path) : QDir::toNativeSeparators(path));
}

void HyperlinkDialog::removeLink() {
    address_->clear();
    place_->setEditText({});
    accept();
}

void HyperlinkDialog::refresh() {
    ok_->setEnabled(hyperlink().isSet());
}

} // namespace pongocad::ui
