#include <pongocad/ui/TransmitDialog.hpp>

#include "FontFiles.hpp"
#include "Translated.hpp"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

TransmitDialog::TransmitDialog(const TransmitDrawing& drawing, std::vector<TransmitFile> files, QWidget* parent)
    : QDialog{parent}, files_{std::move(files)} {
    setWindowTitle(tl("Pack to Send"));
    resize(620, 460);
    auto* layout = new QVBoxLayout{this};
    auto* about = new QLabel{tl("One .zip file gets the drawing with everything attached to it, as it is now."), this};
    about->setWordWrap(true);
    layout->addWidget(about);
    addRows(drawing.name);
    layout->addWidget(list_, 1);
    if (std::ranges::contains(files_, TransmitFile::Kind::Linked, &TransmitFile::kind)) {
        auto* linked = new QLabel{tl("Hyperlinks lead to the linked files. Tick those that the other person is to get."), this};
        linked->setWordWrap(true);
        layout->addWidget(linked);
    }
    missing_ = new QLabel{this};
    missing_->setObjectName(QStringLiteral("transmitMissing"));
    missing_->setWordWrap(true);
    layout->addWidget(missing_);
    addFonts(drawing.document);
    const bool hasLayouts = !drawing.document.layouts().empty();
    dxf_ = new QCheckBox{tl("Add a DXF copy, for people without PongoCAD"), this};
    dxf_->setObjectName(QStringLiteral("transmitDxf"));
    layout->addWidget(dxf_);
    pdf_ = new QCheckBox{hasLayouts ? tl("Add a PDF with all layouts") : tl("Add a PDF with all layouts (this drawing has none)"), this};
    pdf_->setObjectName(QStringLiteral("transmitPdf"));
    pdf_->setEnabled(hasLayouts);
    layout->addWidget(pdf_);

    auto* buttons = new QDialogButtonBox{this};
    buttons->addButton(tl("Save Package..."), QDialogButtonBox::AcceptRole)->setObjectName(QStringLiteral("transmit"));
    buttons->addButton(tl("Cancel"), QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    showChosen();
    connect(list_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* row) {
        const int place = list_->indexOfTopLevelItem(row) - 1; // after the drawing itself
        if (place < 0) {
            return;
        }
        auto& file = files_[static_cast<std::size_t>(place)];
        const bool chosen = row->checkState(0) == Qt::Checked;
        if (file.kind == TransmitFile::Kind::Linked && file.chosen != chosen) {
            file.chosen = chosen;
            showChosen();
        }
    });
}

void TransmitDialog::addRows(const QString& drawingName) {
    list_ = new QTreeWidget{this};
    list_->setObjectName(QStringLiteral("transmitFiles"));
    list_->setHeaderLabels({tl("File"), tl("Kind"), tl("Size")});
    list_->setRootIsDecorated(false);
    list_->header()->setStretchLastSection(false);
    list_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    list_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    list_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    const auto kindOf = [](TransmitFile::Kind kind) {
        switch (kind) {
            case TransmitFile::Kind::Drawing: return tl("Attached drawing");
            case TransmitFile::Kind::Image: return tl("Image");
            case TransmitFile::Kind::Map: return tl("Map");
            case TransmitFile::Kind::Linked: break;
        }
        return tl("Linked file");
    };
    new QTreeWidgetItem{list_, {drawingName + QStringLiteral(".pongo"), tl("This drawing")}};
    for (const auto& file : files_) {
        auto* row = new QTreeWidgetItem{list_, {
            file.name, kindOf(file.kind),
            file.missing ? tl("File missing") : file.network ? tl("On another computer") : QLocale{}.formattedDataSize(file.size, 1)
        }};
        row->setToolTip(0, QDir::toNativeSeparators(file.source));
        if (file.kind == TransmitFile::Kind::Linked && !file.missing) {
            row->setCheckState(0, file.chosen ? Qt::Checked : Qt::Unchecked);
        }
    }
}

/// Fonts are named also when their files stay here: without them texts look
/// different on the other computer.
void TransmitDialog::addFonts(const core::model::Document& document) {
    QStringList here;
    QStringList away;
    bool anyFile = false;
    for (const auto& font : fontsToTransmit(document)) {
        const auto file = fontFile(font.family, font.bold, font.italic);
        anyFile = anyFile || !file.contents.isEmpty();
        auto& names = file.installed ? here : away;
        if (!names.contains(font.family)) {
            names << font.family;
        }
    }
    if (!away.isEmpty()) {
        auto* none = new QLabel{tl("Fonts missing on this computer: %1").arg(away.join(QStringLiteral(", "))), this};
        none->setObjectName(QStringLiteral("transmitFontsMissing"));
        none->setWordWrap(true);
        layout()->addWidget(none);
    }
    fonts_ = new QCheckBox{here.isEmpty() ? tl("Add font files") : tl("Add font files: %1").arg(here.join(QStringLiteral(", "))), this};
    fonts_->setObjectName(QStringLiteral("transmitFonts"));
    fonts_->setToolTip(tl("The other person has to install them. Check whether the licence of the font lets you pass it on."));
    fonts_->setEnabled(anyFile);
    layout()->addWidget(fonts_);
}

void TransmitDialog::showChosen() {
    const QSignalBlocker quiet{list_};
    int row = 1;
    for (const auto& file : files_) {
        const bool stays = file.missing || (file.kind != TransmitFile::Kind::Linked && !goesIntoPackage(files_, file));
        list_->topLevelItem(row++)->setDisabled(stays);
    }
    const auto missing = std::ranges::count(files_, true, &TransmitFile::missing);
    missing_->setText(tl("Missing files: %1. The package will be made without them.").arg(missing));
    missing_->setVisible(missing > 0);
}

TransmitExtras TransmitDialog::extras() const {
    return {.dxf = dxf_->isChecked(), .pdf = pdf_->isChecked(), .fonts = fonts_->isChecked()};
}

} // namespace pongocad::ui
