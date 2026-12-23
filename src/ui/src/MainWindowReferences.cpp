// MainWindow: drawings attached to this one (ODNOŚNIKI, DOŁĄCZODNOŚNIK).

#include <microcad/ui/MainWindow.hpp>

#include "MainWindowShared.hpp"

#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/DocumentFile.hpp>
#include <microcad/ui/ReferencesDialog.hpp>

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>

#include <algorithm>
#include <utility>

namespace microcad::ui {

void MainWindow::registerReferenceCommands() {
    commandHandlers_.insert_or_assign("ODNOŚNIKI", [this] { openReferences(); });
    commandHandlers_.insert_or_assign("DOŁĄCZODNOŚNIK", [this] { askForReference(); });
    commandHandlers_.insert_or_assign("PRZYTNIJODNOŚNIK", [this] { canvasWidget_->startDrawTool(tools::ToolKind::ClipInsert); });
}

void MainWindow::openReferences() {
    if (blockEdit_) {
        appendHistory(QStringLiteral("ODNOŚNIKI Najpierw zamknij edytor bloku."));
        return;
    }
    canvasWidget_->cancelActiveTool();
    ReferencesDialog dialog{
        document_,
        [this](const QString& file) -> std::expected<ReferencesDialog::Source, QString> {
            auto loaded = loadUnderlay(toPath(file), filePath_.value_or(std::filesystem::path{}));
            if (!loaded) {
                return std::unexpected{loaded.error()};
            }
            return std::make_shared<const core::model::Document>(std::move(loaded->document));
        },
        [this](std::unique_ptr<core::commands::Command> change) { undoStack_.executeAndPush(std::move(change), document_); },
        this
    };
    dialog.exec();
    if (dialog.next() == ReferencesDialog::Next::Attach) {
        askForReference();
    } else if (dialog.next() == ReferencesDialog::Next::Open) {
        openDrawingFile(dialog.chosenFile());
    } else if (dialog.next() == ReferencesDialog::Next::AttachImage) {
        askForImage();
    } else if (dialog.next() == ReferencesDialog::Next::Clip) {
        canvasWidget_->toolSettings().clipReference = dialog.chosen();
        canvasWidget_->startDrawTool(dialog.isImageChosen() ? tools::ToolKind::ClipImage : tools::ToolKind::ClipInsert);
    }
}

void MainWindow::askForReference() {
    if (blockEdit_) {
        appendHistory(QStringLiteral("DOŁĄCZODNOŚNIK Najpierw zamknij edytor bloku."));
        return;
    }
    canvasWidget_->cancelActiveTool();
    const QString file = QFileDialog::getOpenFileName(
        this, QStringLiteral("Dołącz odnośnik"), startFolder(), QStringLiteral("Rysunki (*.mcad *.dxf)")
    );
    if (file.isEmpty()) {
        return;
    }
    const auto source = loadUnderlay(toPath(file), filePath_.value_or(std::filesystem::path{}));
    if (!source) {
        QMessageBox::warning(this, QStringLiteral("Dołącz odnośnik"), source.error());
        return;
    }
    AttachReferenceDialog dialog{file, source->document, document_.units(), this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (dialog.pickPosition()) {
        auto& settings = canvasWidget_->toolSettings();
        settings.pickedPoint.reset();
        settings.pickPrompt = "DOŁĄCZODNOŚNIK Określ punkt wstawienia:";
        referenceDraft_ = ReferenceDraft{file, dialog.place()};
        canvasWidget_->startDrawTool(tools::ToolKind::PickPoint);
    } else {
        attachReference(file, dialog.place());
    }
}

void MainWindow::referencePickEnded(tools::ToolKind kind) {
    if (!referenceDraft_ || kind != tools::ToolKind::PickPoint) {
        return;
    }
    auto draft = *std::exchange(referenceDraft_, std::nullopt);
    const auto point = canvasWidget_->toolSettings().pickedPoint;
    if (!point) {
        appendHistory(QStringLiteral("DOŁĄCZODNOŚNIK Przerwano, nic nie dołączono."));
        return;
    }
    draft.place.position = *point;
    // Not from within the click that ended the tool.
    QMetaObject::invokeMethod(this, [this, draft] { attachReference(draft.file, draft.place); }, Qt::QueuedConnection);
}

bool MainWindow::attachReference(const QString& file, const core::commands::ReferencePlace& place) {
    const QString path = QDir::cleanPath(QFileInfo{file}.absoluteFilePath());
    auto loaded = loadUnderlay(toPath(path), filePath_.value_or(std::filesystem::path{}));
    if (!loaded) {
        appendHistory(QStringLiteral("DOŁĄCZODNOŚNIK %1").arg(loaded.error()));
        return false;
    }
    const bool wasEmpty = document_.entityCount() == 0;
    const QString skipped = loaded->importReport ? describeSkipped(*loaded->importReport) : QString{};
    // The same file again is one more insert of the same reference.
    const auto stored = path.toStdString();
    const auto same = std::ranges::find(document_.blocks(), stored, [](const auto& block) { return block->traits.file; });
    const auto name = same != document_.blocks().end()
        ? (*same)->name
        : core::commands::freeReferenceName(document_, QFileInfo{path}.completeBaseName().toStdString());
    const auto objects = loaded->document.entityCount();
    undoStack_.executeAndPush(
        std::make_unique<core::commands::AttachReferenceCommand>(
            name, stored, std::make_shared<const core::model::Document>(std::move(loaded->document)), place
        ),
        document_
    );
    if (!document_.findBlock(name)) {
        appendHistory(QStringLiteral("DOŁĄCZODNOŚNIK Ten rysunek ma za dużo obiektów."));
        return false;
    }
    if (wasEmpty) {
        canvasWidget_->zoomExtents(); // maps lie far from 0,0
    }
    appendHistory(QStringLiteral("DOŁĄCZODNOŚNIK Dołączono „%1” (obiektów: %2). Lista podkładów: ODNOŚNIKI (XR).%3")
                      .arg(QString::fromStdString(name))
                      .arg(objects)
                      .arg(place.locked ? QStringLiteral(" Aby go przesunąć, odblokuj warstwę „Podkład”.") : QString{}));
    if (!skipped.isEmpty()) {
        appendHistory(skipped);
    }
    for (const auto& missing : loaded->missingReferences) {
        appendHistory(QStringLiteral("Podkład w podkładzie: %1").arg(missing));
    }
    return true;
}

void MainWindow::showMissingReferences(const QStringList& missing) {
    if (missing.isEmpty()) {
        return;
    }
    for (const auto& one : missing) {
        appendHistory(QStringLiteral("Nie wczytano podkładu %1").arg(one));
    }
    QMessageBox box{
        QMessageBox::Warning, QStringLiteral("Odnośniki"),
        QStringLiteral("Nie wczytano podkładów:\n\n%1\n\nNowe położenie pliku wskażesz w oknie Odnośniki w menu Wstaw.")
            .arg(missing.join(u'\n')),
        QMessageBox::Ok, this
    };
    box.setTextFormat(Qt::PlainText);
    box.exec();
}

} // namespace microcad::ui
