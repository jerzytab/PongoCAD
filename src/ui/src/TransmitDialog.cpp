#include <microcad/ui/TransmitDialog.hpp>

#include "Translated.hpp"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace microcad::ui {

TransmitDialog::TransmitDialog(
    const QString& drawingName, const std::vector<TransmitFile>& files, bool hasLayouts, QWidget* parent
)
    : QDialog{parent} {
    setWindowTitle(tl("Pack to Send"));
    resize(520, 420);
    auto* layout = new QVBoxLayout{this};
    auto* about = new QLabel{tl("One .zip file gets the drawing with everything attached to it, as it is now."), this};
    about->setWordWrap(true);
    layout->addWidget(about);

    auto* list = new QTreeWidget{this};
    list->setObjectName(QStringLiteral("transmitFiles"));
    list->setHeaderLabels({tl("File"), tl("Kind"), tl("Size")});
    list->setRootIsDecorated(false);
    list->header()->setStretchLastSection(false);
    list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    new QTreeWidgetItem{list, {drawingName + QStringLiteral(".mcad"), tl("This drawing")}};
    for (const auto& file : files) {
        auto* row = new QTreeWidgetItem{list, {
            file.name, file.kind == TransmitFile::Kind::Image ? tl("Image") : tl("Attached drawing"),
            file.missing ? tl("File missing") : QLocale{}.formattedDataSize(file.size, 1)
        }};
        row->setToolTip(0, QDir::toNativeSeparators(file.source));
        row->setDisabled(file.missing);
    }
    layout->addWidget(list, 1);

    if (const auto missing = std::ranges::count(files, true, &TransmitFile::missing); missing > 0) {
        auto* warning = new QLabel{tl("Missing files: %1. The package will be made without them.").arg(missing), this};
        warning->setObjectName(QStringLiteral("transmitMissing"));
        warning->setWordWrap(true);
        layout->addWidget(warning);
    }
    dxf_ = new QCheckBox{tl("Add a DXF copy, for people without MicroCAD"), this};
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
}

TransmitExtras TransmitDialog::extras() const {
    return {.dxf = dxf_->isChecked(), .pdf = pdf_->isChecked()};
}

} // namespace microcad::ui
