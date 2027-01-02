// MainWindow: drawings attached to this one (EXTERNALREFERENCES, XATTACH).

#include <pongocad/ui/MainWindow.hpp>

#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <pongocad/core/commands/References.hpp>
#include <pongocad/core/model/References.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/ReferencesDialog.hpp>

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

void MainWindow::registerReferenceCommands() {
    commandHandlers_.insert_or_assign("EXTERNALREFERENCES", [this] { openReferences(); });
    commandHandlers_.insert_or_assign("XATTACH", [this] { askForReference(); });
    commandHandlers_.insert_or_assign("XBIND", [this] { withSelected([this] { bindReferences(); }); });
    commandHandlers_.insert_or_assign("XCLIP", [this] { canvasWidget_->startDrawTool(tools::ToolKind::ClipInsert); });
}

void MainWindow::bindReferences() {
    std::vector<std::string> names;
    for (const auto& entity : selectedOf<core::model::Insert>(tl("XBIND There are no underlays among the selected objects."))) {
        const auto& block = *std::get<core::model::Insert>(entity.geometry).block;
        if (core::model::isReference(block) && !std::ranges::contains(names, block.name)) {
            names.push_back(block.name);
        }
    }
    for (const auto& name : names) {
        const auto shown = QString::fromStdString(name);
        if (auto change = core::commands::bindReference(document_, name)) {
            undoStack_.executeAndPush(std::move(change), document_);
            appendHistory(tl("XBIND “%1” is now a block of this drawing.").arg(shown));
        } else {
            appendHistory(tl("XBIND “%1” cannot be bound, because its file is missing.").arg(shown));
        }
    }
}

void MainWindow::openReferences() {
    if (blockEdit_) {
        appendHistory(tl("EXTERNALREFERENCES Close the block editor first."));
        return;
    }
    canvasWidget_->cancelActiveTool();
    ReferencesDialog dialog{
        document_,
        [this](const QString& file) -> std::expected<ReferencesDialog::Source, QString> {
            auto loaded = readPatiently(toPath(file), true);
            if (!loaded) {
                return std::unexpected{loaded.error().isNull() ? tl("Cancelled.") : loaded.error()};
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
    } else if (dialog.next() == ReferencesDialog::Next::AttachPdf) {
        askForPdf();
    } else if (dialog.next() == ReferencesDialog::Next::Clip) {
        canvasWidget_->toolSettings().clipReference = dialog.chosen();
        canvasWidget_->startDrawTool(dialog.isImageChosen() ? tools::ToolKind::ClipImage : tools::ToolKind::ClipInsert);
    }
}

void MainWindow::askForReference() {
    if (blockEdit_) {
        appendHistory(tl("XATTACH Close the block editor first."));
        return;
    }
    canvasWidget_->cancelActiveTool();
    const QString file = QFileDialog::getOpenFileName(
        this, tl("Attach Reference"), startFolder(), tl("Drawings (*.pongo *.mcad *.dxf *.dwg)")
    );
    if (file.isEmpty()) {
        return;
    }
    const auto source = readPatiently(toPath(file), true);
    if (!source && source.error().isNull()) {
        return;
    }
    if (!source) {
        QMessageBox::warning(this, tl("Attach Reference"), source.error());
        return;
    }
    AttachReferenceDialog dialog{file, source->document, document_.units(), this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (dialog.pickPosition()) {
        auto& settings = canvasWidget_->toolSettings();
        settings.pickedPoint.reset();
        settings.pickPrompt = "XATTACH Specify the insertion point:";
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
        appendHistory(tl("XATTACH Canceled, nothing was attached."));
        return;
    }
    draft.place.position = *point;
    // Not from within the click that ended the tool.
    QMetaObject::invokeMethod(this, [this, draft] { attachReference(draft.file, draft.place); }, Qt::QueuedConnection);
}

bool MainWindow::attachReference(const QString& file, const core::commands::ReferencePlace& place) {
    const QString path = QDir::cleanPath(QFileInfo{file}.absoluteFilePath());
    auto loaded = readPatiently(toPath(path), true);
    if (!loaded) {
        appendHistory(loaded.error().isNull() ? tl("XATTACH Canceled, nothing was attached.") : tl("XATTACH %1").arg(loaded.error()));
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
        appendHistory(tl("XATTACH This drawing has too many objects."));
        return false;
    }
    if (wasEmpty) {
        canvasWidget_->zoomExtents(); // maps lie far from 0,0
    }
    appendHistory(tl("XATTACH “%1” attached (objects: %2). List of underlays: EXTERNALREFERENCES (XR).%3")
                      .arg(QString::fromStdString(name))
                      .arg(objects)
                      .arg(place.locked ? tl(" To move it, unlock the layer “Podkład”.") : QString{}));
    if (!skipped.isEmpty()) {
        appendHistory(skipped);
    }
    for (const auto& missing : loaded->missingReferences) {
        appendHistory(tl("Underlay inside an underlay: %1").arg(missing));
    }
    return true;
}

void MainWindow::showMissingReferences(const QStringList& missing) {
    if (missing.isEmpty()) {
        return;
    }
    for (const auto& one : missing) {
        appendHistory(tl("Underlay not loaded: %1").arg(one));
    }
    QMessageBox box{
        QMessageBox::Warning, tl("External References"),
        tl("Underlays not loaded:\n\n%1\n\nPoint to the new location of a file in the External References window in the Insert menu.")
            .arg(missing.join(u'\n')),
        QMessageBox::Ok, this
    };
    box.setTextFormat(Qt::PlainText);
    box.exec();
}

} // namespace pongocad::ui
