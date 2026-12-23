// MainWindow: pictures under the drawing (DOŁĄCZOBRAZ, DOPASUJOBRAZ, PRZYTNIJOBRAZ).

#include <microcad/ui/MainWindow.hpp>

#include "MainWindowShared.hpp"

#include <microcad/core/commands/Images.hpp>
#include <microcad/ui/AttachImageDialog.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/ImageStore.hpp>
#include <microcad/ui/ReferencesDialog.hpp>
#include <microcad/ui/WorldFile.hpp>

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>

#include <cmath>
#include <utility>

namespace microcad::ui {

namespace {

/// 1, 2 or 5 and zeros, not more than `value`.
double rounded(double value) {
    const double power = std::pow(10.0, std::floor(std::log10(value)));
    const double digit = value / power;
    return power * (digit >= 5.0 ? 5.0 : digit >= 2.0 ? 2.0 : 1.0);
}

} // namespace

void MainWindow::registerImageCommands() {
    commandHandlers_.insert_or_assign("DOŁĄCZOBRAZ", [this] { askForImage(); });
    commandHandlers_.insert_or_assign("DOPASUJOBRAZ", [this] { canvasWidget_->startDrawTool(tools::ToolKind::AlignImage); });
    commandHandlers_.insert_or_assign("PRZYTNIJOBRAZ", [this] { canvasWidget_->startDrawTool(tools::ToolKind::ClipImage); });
}

void MainWindow::askForImage() {
    canvasWidget_->cancelActiveTool();
    const QString chosen = QFileDialog::getOpenFileName(this, QStringLiteral("Dołącz obraz"), startFolder(), imageFilter());
    if (chosen.isEmpty()) {
        return;
    }
    const QString file = QDir::cleanPath(QFileInfo{chosen}.absoluteFilePath());
    const auto pixels = pictureSize(file);
    if (!pixels) {
        QMessageBox::warning(this, QStringLiteral("Dołącz obraz"), pixels.error());
        return;
    }
    const auto seen = canvasWidget_->viewport().visibleWorldBounds();
    const double width = seen.width() > 0.0 ? rounded(seen.width() / 2.0) : 100.0;
    AttachImageDialog dialog{file, *pixels, placeOfPicture(file, *pixels), width, document_.units(), this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (dialog.pickPosition()) {
        auto& settings = canvasWidget_->toolSettings();
        settings.pickedPoint.reset();
        settings.pickPrompt = "DOŁĄCZOBRAZ Wskaż miejsce lewego dolnego narożnika:";
        imageDraft_ = ImageDraft{dialog.image(), dialog.locked()};
        canvasWidget_->startDrawTool(tools::ToolKind::PickPoint);
    } else {
        attachImage(dialog.image(), dialog.locked());
    }
}

void MainWindow::imagePickEnded(tools::ToolKind kind) {
    if (!imageDraft_ || kind != tools::ToolKind::PickPoint) {
        return;
    }
    auto draft = *std::exchange(imageDraft_, std::nullopt);
    const auto point = canvasWidget_->toolSettings().pickedPoint;
    if (!point) {
        appendHistory(QStringLiteral("DOŁĄCZOBRAZ Przerwano, nic nie dołączono."));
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
    if (wasEmpty || !canvasWidget_->viewport().visibleWorldBounds().intersects(image.boundingBox())) {
        canvasWidget_->zoomExtents(); // maps lie far from 0,0
    }
    appendHistory(QStringLiteral("DOŁĄCZOBRAZ Dołączono „%1”. Dopasowanie dwoma punktami: DOPASUJOBRAZ, lista: ODNOŚNIKI (XR).%2")
                      .arg(name, locked ? QStringLiteral(" Aby go przesunąć, odblokuj warstwę „Podkład”.") : QString{}));
}

} // namespace microcad::ui
