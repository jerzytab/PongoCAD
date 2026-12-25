// MainWindow: sending a drawing with its files and looking for faults and texts in it.

#include <microcad/ui/MainWindow.hpp>

#include <microcad/core/commands/Audit.hpp>
#include <microcad/core/commands/Command.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/DocumentFile.hpp>
#include <microcad/ui/FindDialog.hpp>
#include <microcad/ui/TransmitDialog.hpp>

#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMessageBox>
#include <QPushButton>

#include <algorithm>
#include <memory>
#include <span>
#include <utility>

namespace microcad::ui {

void MainWindow::registerUtilityCommands() {
    const auto on = [this](std::string_view name, std::function<void()> handler) {
        commandHandlers_.insert_or_assign(std::string{name}, std::move(handler));
    };
    on("ETRANSMIT", [this] { askForTransmit(); });
    on("AUDIT", [this] { auditDrawing(); });
    on("FIND", [this] { openFind(); });
}

void MainWindow::askForTransmit() {
    canvasWidget_->finishTextEditing();
    if (blockEdit_) {
        appendHistory(tl("ETRANSMIT Close the block editor first."));
        return;
    }
    canvasWidget_->cancelActiveTool();
    canvasWidget_->leaveSheetView();
    updateFields(fieldFacts(filePath_));
    keepScreenParts();
    const QString name = QFileInfo{documentDisplayName()}.completeBaseName();
    const TransmitDrawing drawing{document_, name, filePath_ ? toQString(*filePath_) : QString{}};
    TransmitDialog dialog{drawing, filesToTransmit(drawing), this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QString path = QFileDialog::getSaveFileName(
        this, tl("Save Package"), QDir{startFolder()}.filePath(name + QStringLiteral(".zip")), tl("Compressed folder (*.zip)")
    );
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo{path}.suffix().compare(QStringLiteral("zip"), Qt::CaseInsensitive) != 0) {
        path += QStringLiteral(".zip");
    }
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const auto done = writeTransmitPackage(path, drawing, dialog.files(), dialog.extras());
    QGuiApplication::restoreOverrideCursor();
    if (!done) {
        QMessageBox::warning(this, tl("Pack to Send"), done.error());
        return;
    }
    rememberFolder(path);
    appendHistory(tl("Saved: %1").arg(QDir::toNativeSeparators(path)));
}

void MainWindow::openFind() {
    canvasWidget_->finishTextEditing();
    auto* dialog = findChild<FindDialog*>();
    if (dialog == nullptr) {
        dialog = new FindDialog{
            {
                .find = [this](const core::commands::TextQuery& query) {
                    return activeDocTabIndex_ < 0 ? std::vector<core::commands::TextMatch>{} : core::commands::findTexts(document_, query);
                },
                .show = [this](const core::commands::TextMatch& match) { showFound(match); },
                .replace = [this](std::span<const core::commands::TextMatch> matches, const std::string& with) {
                    canvasWidget_->finishTextEditing();
                    canvasWidget_->cancelActiveTool();
                    if (auto change = core::commands::replaceTexts(document_, matches, with)) {
                        undoStack_.executeAndPush(std::move(change), document_);
                    }
                },
                .nameOfSpace = [this](core::model::SpaceId space) { return nameOfSpace(space); },
                .state = [this] { return std::pair{activeDocTabIndex_, document_.revision()}; },
            },
            this
        };
        connect(canvasWidget_, &CanvasWidget::selectionChanged, dialog, [this, dialog] {
            if (dialog->isVisible()) {
                dialog->setSelected(canvasWidget_->selectedEntityIds());
            }
        });
        // In the corner, where it covers the least of the drawing.
        const auto corner = canvasWidget_->mapToGlobal(QPoint{canvasWidget_->width(), 0});
        constexpr int kGap = 12;
        dialog->move(corner + QPoint{-dialog->width() - kGap, kGap});
    } else {
        dialog->refresh();
    }
    dialog->setSelected(canvasWidget_->selectedEntityIds());
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
    dialog->startTyping();
}

void MainWindow::showFound(const core::commands::TextMatch& match) {
    const auto* entity = document_.findEntity(match.entity);
    if (entity == nullptr) {
        return; // erased in the meantime
    }
    const auto id = entity->id;
    const auto* layer = document_.findLayer(entity->layerId);
    const bool locked = layer != nullptr && layer->locked;
    canvasWidget_->cancelActiveTool();
    canvasWidget_->leaveSheetView();
    const auto& layouts = document_.layouts();
    const auto layout = std::ranges::find(layouts, match.space, &core::model::Layout::id);
    switchToLayoutTab(match.space.isModel() ? 0 : static_cast<int>(layout - layouts.begin()) + 1);
    // With some of what is around, or one would not know where it is.
    constexpr double kAround = 1.5;
    canvasWidget_->rememberView();
    canvasWidget_->zoomTo(match.area.inflated(std::max(match.area.width(), match.area.height()) * kAround));
    if (!locked) { // an underlay cannot be chosen in the drawing either
        canvasWidget_->setSelection(std::span{&id, 1});
        refreshPropertiesPanel();
    }
}

void MainWindow::auditDrawing() {
    canvasWidget_->finishTextEditing();
    canvasWidget_->cancelActiveTool();
    auto found = core::commands::findFaults(document_);
    QStringList lines;
    if (!found.empty.empty()) {
        lines << tl("Objects without any size or text: %1").arg(found.empty.size());
    }
    if (!found.doubles.empty()) {
        lines << tl("Doubles lying exactly on the same object: %1").arg(found.doubles.size());
    }
    QStringList missing;
    for (const auto& file : filesToTransmit({document_, {}})) {
        if (file.missing && file.kind != TransmitFile::Kind::Linked && file.onlyWith.empty()) {
            missing << QDir::toNativeSeparators(file.source);
        }
    }
    if (!missing.empty()) {
        appendHistory(tl("AUDIT Missing files, to be found in {EXTERNALREFERENCES}: %1")
                          .replace(QLatin1String{"{EXTERNALREFERENCES}"}, shownCommand(QStringLiteral("EXTERNALREFERENCES")))
                          .arg(missing.join(QStringLiteral(", "))));
    }
    if (found.count() == 0) {
        if (missing.empty()) {
            appendHistory(tl("AUDIT No faults found."));
        }
        return;
    }
    QMessageBox question{QMessageBox::Question, tl("Drawing Check"), lines.join(u'\n'), QMessageBox::NoButton, this};
    question.setInformativeText(tl("Delete them? UNDO brings them back."));
    auto* remove = question.addButton(tl("Delete"), QMessageBox::AcceptRole);
    remove->setProperty("audit", true);
    question.addButton(tl("Leave"), QMessageBox::RejectRole);
    question.exec();
    if (question.clickedButton() != remove) {
        appendHistory(tl("AUDIT Found: %1. Nothing was changed.").arg(found.count()));
        return;
    }
    const auto count = found.count();
    auto going = std::move(found.empty);
    going.insert(going.end(), found.doubles.begin(), found.doubles.end());
    canvasWidget_->clearSelection();
    undoStack_.executeAndPush(std::make_unique<core::commands::RemoveEntitiesCommand>(std::move(going), "AUDIT"), document_);
    appendHistory(tl("AUDIT Deleted objects: %1. UNDO brings them back.").arg(count));
}

} // namespace microcad::ui
