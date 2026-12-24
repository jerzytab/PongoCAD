// MainWindow: sending a drawing with its files and looking for faults in it.

#include <microcad/ui/MainWindow.hpp>

#include <microcad/core/commands/Audit.hpp>
#include <microcad/core/commands/Command.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/DocumentFile.hpp>
#include <microcad/ui/TransmitDialog.hpp>

#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMessageBox>
#include <QPushButton>

#include <memory>
#include <utility>

namespace microcad::ui {

void MainWindow::registerUtilityCommands() {
    const auto on = [this](std::string_view name, std::function<void()> handler) {
        commandHandlers_.insert_or_assign(std::string{name}, std::move(handler));
    };
    on("ETRANSMIT", [this] { askForTransmit(); });
    on("AUDIT", [this] { auditDrawing(); });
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
    const QString name = QFileInfo{documentDisplayName()}.completeBaseName();
    const auto files = filesToTransmit(document_, name);
    TransmitDialog dialog{name, files, !document_.layouts().empty(), this};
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
    const auto done = writeTransmitPackage(path, document_, name, files, dialog.extras());
    QGuiApplication::restoreOverrideCursor();
    if (!done) {
        QMessageBox::warning(this, tl("Pack to Send"), done.error());
        return;
    }
    rememberFolder(path);
    appendHistory(tl("Saved: %1").arg(QDir::toNativeSeparators(path)));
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
    for (const auto& file : filesToTransmit(document_, {})) {
        if (file.missing) {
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
