// MainWindow: pictures under the drawing (IMAGEATTACH, PDFATTACH, FITIMAGE, IMAGECLIP).

#include <pongocad/ui/MainWindow.hpp>

#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <pongocad/core/commands/Images.hpp>
#include <pongocad/ui/AttachImageDialog.hpp>
#include <pongocad/ui/AttachPdfDialog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/ImageStore.hpp>
#include <pongocad/ui/ReadPdf.hpp>
#include <pongocad/ui/ReferencesDialog.hpp>
#include <pongocad/ui/WorldFile.hpp>

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>

#include <cmath>
#include <utility>

namespace pongocad::ui {

namespace {

/// 1, 2 or 5 and zeros, not more than `value`.
double rounded(double value) {
    const double power = std::pow(10.0, std::floor(std::log10(value)));
    const double digit = value / power;
    return power * (digit >= 5.0 ? 5.0 : digit >= 2.0 ? 2.0 : 1.0);
}

} // namespace

void MainWindow::registerImageCommands() {
    commandHandlers_.insert_or_assign("IMAGEATTACH", [this] { askForImage(); });
    commandHandlers_.insert_or_assign("PDFATTACH", [this] { askForPdf(); });
    commandHandlers_.insert_or_assign("FITIMAGE", [this] { canvasWidget_->startDrawTool(tools::ToolKind::AlignImage); });
    commandHandlers_.insert_or_assign("IMAGECLIP", [this] { canvasWidget_->startDrawTool(tools::ToolKind::ClipImage); });
    commandHandlers_.insert_or_assign("IMAGEFRAME", [this] { canvasWidget_->startDrawTool(tools::ToolKind::ImageFrames); });
    commandHandlers_.insert_or_assign("IMAGEQUALITY", [this] { canvasWidget_->startDrawTool(tools::ToolKind::ImageQuality); });
    commandHandlers_.insert_or_assign("TRANSPARENCY", [this] { canvasWidget_->startDrawTool(tools::ToolKind::ImageTransparency); });
}

void MainWindow::askForImage() {
    canvasWidget_->cancelActiveTool();
    const QString chosen = QFileDialog::getOpenFileName(this, tl("Attach Image"), startFolder(), imageFilter());
    if (chosen.isEmpty()) {
        return;
    }
    const QString file = QDir::cleanPath(QFileInfo{chosen}.absoluteFilePath());
    const auto pixels = pictureSize(file);
    if (!pixels) {
        QMessageBox::warning(this, tl("Attach Image"), pixels.error());
        return;
    }
    const auto seen = canvasWidget_->viewport().visibleWorldBounds();
    const double width = seen.width() > 0.0 ? rounded(seen.width() / 2.0) : 100.0;
    AttachImageDialog dialog{file, *pixels, placeOfPicture(file, *pixels), width, document_.units(), this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (dialog.pickPosition()) {
        pickImagePlace(dialog.image(), dialog.locked());
    } else {
        attachImage(dialog.image(), dialog.locked());
    }
}

void MainWindow::askForPdf() {
    canvasWidget_->cancelActiveTool();
    if (!canReadPdf()) {
        appendHistory(tl("PDFATTACH This version of PongoCAD was built without reading PDF files."));
        return;
    }
    const QString chosen = QFileDialog::getOpenFileName(this, tl("Attach PDF"), startFolder(), pdfFilter());
    if (chosen.isEmpty()) {
        return;
    }
    const QString file = QDir::cleanPath(QFileInfo{chosen}.absoluteFilePath());
    const auto pages = pdfPages(file);
    if (!pages) {
        QMessageBox::warning(this, tl("Attach PDF"), pages.error());
        return;
    }
    // Sheets are in millimetres, whatever the unit of the model.
    const bool onSheet = document_.currentSpace() != core::model::SpaceId{};
    AttachPdfDialog dialog{file, *pages, onSheet ? core::model::DrawingUnits{} : document_.units(), onSheet ? 0.0 : canvasWidget_->viewport().visibleWorldBounds().width(), this};
    if (!onSheet && !document_.mapContents().layers.empty()) {
        dialog.proposeFade(0); // on a map the lines are hard enough to see
    }
    if (dialog.exec() == QDialog::Accepted) {
        pickImagePlace(dialog.image(), dialog.locked());
    }
}

void MainWindow::pickImagePlace(const core::model::RasterImage& image, bool locked) {
    auto& settings = canvasWidget_->toolSettings();
    settings.pickedPoint.reset();
    settings.pickPrompt = image.page > 0 ? "PDFATTACH Specify the lower left corner:" : "IMAGEATTACH Specify the lower left corner:";
    settings.pickImage = image;
    imageDraft_ = ImageDraft{image, locked};
    canvasWidget_->startDrawTool(tools::ToolKind::PickPoint);
}

void MainWindow::imagePickEnded(tools::ToolKind kind) {
    if (!imageDraft_ || kind != tools::ToolKind::PickPoint) {
        return;
    }
    auto draft = *std::exchange(imageDraft_, std::nullopt);
    const auto point = canvasWidget_->toolSettings().pickedPoint;
    if (!point) {
        appendHistory(tl(draft.image.page > 0 ? "PDFATTACH Canceled, nothing was attached." : "IMAGEATTACH Canceled, nothing was attached."));
        return;
    }
    draft.image.position = *point;
    // Not from within the click that ended the tool.
    QMetaObject::invokeMethod(this, [this, draft] { attachImage(draft.image, draft.locked); }, Qt::QueuedConnection);
}

void MainWindow::attachImage(const core::model::RasterImage& image, bool locked) {
    const bool wasEmpty = document_.entityCount() == 0;
    const auto name = QString::fromStdString(image.fileName());
    undoStack_.executeAndPush(core::commands::attachImage(document_, image, locked), document_);
    if ((wasEmpty && document_.mapContents().layers.empty()) || !canvasWidget_->viewport().visibleWorldBounds().intersects(image.boundingBox())) {
        canvasWidget_->zoomExtents(); // maps lie far from 0,0
    }
    appendHistory(tl(image.page > 0 ? "PDFATTACH “%1” attached. Fit it with two points: FITIMAGE, list: EXTERNALREFERENCES (XR).%2"
                                    : "IMAGEATTACH “%1” attached. Fit it with two points: FITIMAGE, list: EXTERNALREFERENCES (XR).%2")
                      .arg(name, locked ? tl(" To move it, unlock the layer “Podkład”.") : QString{}));
}

} // namespace pongocad::ui
