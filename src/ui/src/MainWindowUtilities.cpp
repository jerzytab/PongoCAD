// MainWindow: sending a drawing with its files and looking for faults and texts in it.

#include <pongocad/ui/MainWindow.hpp>

#include <pongocad/core/commands/Audit.hpp>
#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Units.hpp>
#include <pongocad/ui/AuditDialog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CompareDialog.hpp>
#include <pongocad/ui/GitVersions.hpp>
#include <pongocad/ui/VersionsDialog.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/DrawingHistory.hpp>
#include <pongocad/ui/FindDialog.hpp>
#include <pongocad/ui/TransmitDialog.hpp>

#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QLocale>
#include <QFileInfo>
#include <QGuiApplication>
#include <QInputDialog>
#include <QMessageBox>

#include <algorithm>
#include <functional>
#include <iterator>
#include <cmath>
#include <memory>
#include <span>
#include <utility>

namespace pongocad::ui {

void MainWindow::registerUtilityCommands() {
    const auto on = [this](std::string_view name, std::function<void()> handler) {
        commandHandlers_.insert_or_assign(std::string{name}, std::move(handler));
    };
    on("ETRANSMIT", [this] { askForTransmit(); });
    on("AUDIT", [this] { auditDrawing(); });
    on("SAVEVERSION", [this] { askForVersion(); });
    on("COMPARE", [this] { askForComparison(); });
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
        placeInCorner(*dialog);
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
    showObjects(match.space, match.area, {match.entity});
}

void MainWindow::showObjects(core::model::SpaceId space, const core::geometry::BoundingBox& area, std::vector<core::model::EntityId> ids) {
    std::erase_if(ids, [this](core::model::EntityId id) { return document_.findEntity(id) == nullptr; });
    if (ids.empty()) {
        return; // erased in the meantime
    }
    std::erase_if(ids, [this](core::model::EntityId id) { // an underlay cannot be chosen in the drawing either
        const auto* layer = document_.findLayer(document_.findEntity(id)->layerId);
        return layer != nullptr && layer->locked;
    });
    showArea(space, area);
    if (!ids.empty()) {
        canvasWidget_->setSelection(ids);
        refreshPropertiesPanel();
    }
}

void MainWindow::showArea(core::model::SpaceId space, const core::geometry::BoundingBox& area) {
    canvasWidget_->cancelActiveTool();
    canvasWidget_->leaveSheetView();
    const auto& layouts = document_.layouts();
    const auto layout = std::ranges::find(layouts, space, &core::model::Layout::id);
    switchToLayoutTab(space.isModel() ? 0 : static_cast<int>(layout - layouts.begin()) + 1);
    // With some of what is around, or one would not know where it is.
    constexpr double kAround = 1.5;
    canvasWidget_->rememberView();
    if (std::isfinite(area.min.x + area.min.y + area.max.x + area.max.y)) { // a damaged object may have no place
        canvasWidget_->zoomTo(area.inflated(std::max(area.width(), area.height()) * kAround));
    }
}

void MainWindow::auditDrawing() {
    canvasWidget_->finishTextEditing();
    canvasWidget_->cancelActiveTool();
    auto* dialog = findChild<AuditDialog*>();
    if (dialog == nullptr) {
        dialog = new AuditDialog{auditedDrawing(), this};
        placeInCorner(*dialog);
    } else {
        dialog->refresh();
    }
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

AuditDialog::Drawing MainWindow::auditedDrawing() {
    using core::commands::Problem;
    return {
        .find = [this](double gap) { return activeDocTabIndex_ < 0 ? std::vector<Problem>{} : core::commands::findProblems(document_, gap); },
        .show = [this](const Problem& problem) { showObjects(problem.space, problem.area, problem.objects); },
        .repair = [this](double gap, std::span<const Problem> chosen, std::span<const core::commands::Fault> whole) {
            canvasWidget_->finishTextEditing();
            canvasWidget_->cancelActiveTool();
            if (auto change = core::commands::repairProblems(document_, gap, chosen, whole)) {
                canvasWidget_->clearSelection();
                undoStack_.executeAndPush(std::move(change), document_);
            }
        },
        .usualGap = [this] { return core::commands::usualGap(document_); },
        .length = [this](double value) { return QString::fromStdString(formatLength(document_.units(), value, core::model::Zeros::Trim)); },
        .layer = [this](const Problem& problem) {
            const auto* entity = document_.findEntity(problem.objects.front());
            const auto* layer = entity != nullptr ? document_.findLayer(entity->layerId) : nullptr;
            return layer != nullptr ? QString::fromStdString(layer->name) : QString{};
        },
        .nameOfSpace = [this](core::model::SpaceId space) { return nameOfSpace(space); },
        .missingFiles = [this] {
            QStringList missing;
            if (activeDocTabIndex_ >= 0) {
                for (const auto& file : filesToTransmit({document_, {}})) {
                    if (file.missing && file.kind != TransmitFile::Kind::Linked && file.onlyWith.empty()) {
                        missing << QDir::toNativeSeparators(file.source);
                    }
                }
            }
            return missing.join(QStringLiteral(", "));
        },
        .state = [this] { return std::pair{activeDocTabIndex_, document_.revision()}; },
    };
}

void MainWindow::askForComparison() {
    canvasWidget_->finishTextEditing();
    canvasWidget_->cancelActiveTool();
    if (blockEdit_) {
        appendHistory(tl("COMPARE Close the block editor first."));
        return;
    }
    if (!filePath_) {
        askForComparedFile();
        return;
    }
    VersionsDialog::Versions versions;
    QStringList troubles;
    const auto add = [&](std::expected<VersionsDialog::Versions, QString> some) {
        if (some) {
            std::ranges::move(*some, std::back_inserter(versions));
        } else {
            troubles << some.error();
        }
    };
    const QString path = toQString(*filePath_);
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    add(DrawingHistory{path}.versions());
    if (canHaveVersions(path)) {
        add(drawingVersions(path));
    }
    QGuiApplication::restoreOverrideCursor();
    if (versions.empty() && troubles.isEmpty()) {
        askForComparedFile();
        return;
    }
    std::ranges::stable_sort(versions, std::ranges::greater{}, &DrawingVersion::date);
    VersionsDialog dialog{std::move(versions), troubles.join(QLatin1Char{'\n'}), [this](const DrawingVersion& version) { return removeVersion(version); }, this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (const auto version = dialog.chosen()) {
        compareWithVersion(*version);
    } else {
        askForComparedFile();
    }
}

void MainWindow::askForVersion() {
    if (blockEdit_) {
        appendHistory(tl("SAVEVERSION Close the block editor first."));
        return;
    }
    if (!filePath_) {
        appendHistory(tl("SAVEVERSION Save the drawing first: its versions are kept beside its file."));
        return;
    }
    bool accepted = false;
    const auto description = QInputDialog::getText(
        this, tl("Save Version"), tl("What is in this version, for example “before moving the windows”:"), QLineEdit::Normal, {}, &accepted
    );
    if (accepted) {
        saveVersion(description.trimmed());
    }
}

bool MainWindow::saveVersion(const QString& description) {
    if (activeDocTabIndex_ < 0 || blockEdit_ || !filePath_) {
        return false;
    }
    canvasWidget_->finishTextEditing();
    canvasWidget_->cancelActiveTool();
    canvasWidget_->leaveSheetView();
    updateFields(fieldFacts(filePath_));
    keepScreenParts();
    const DrawingHistory history{toQString(*filePath_)};
    if (const auto done = history.add(document_, description); !done) {
        QMessageBox::warning(this, tl("Save Version"), done.error());
        return false;
    }
    appendHistory(tl("Version saved in %1. COMPARE shows the versions.").arg(QDir::toNativeSeparators(history.file())));
    return true;
}

bool MainWindow::removeVersion(const DrawingVersion& version) {
    const QString question = tl("Delete the version “%1” from the history of this drawing? This cannot be undone.").arg(version.description.toHtmlEscaped());
    if (QMessageBox::question(this, tl("Delete Version"), question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return false;
    }
    if (const auto done = DrawingHistory{toQString(*filePath_)}.remove(version); !done) {
        QMessageBox::warning(this, tl("Delete Version"), done.error());
        return false;
    }
    return true;
}

void MainWindow::askForComparedFile() {
    const QString path = QFileDialog::getOpenFileName(this, tl("Compare with a Drawing"), startFolder(), openFilter());
    if (!path.isEmpty()) {
        compareWith(path);
    }
}

bool MainWindow::compareWith(const QString& path) {
    if (activeDocTabIndex_ < 0 || blockEdit_) {
        return false;
    }
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    auto loaded = loadDrawing(toPath(path));
    QGuiApplication::restoreOverrideCursor();
    if (loaded) {
        rememberFolder(path);
    }
    const QFileInfo other{path};
    const bool saved = filePath_ && !isDrawingModified(activeDocTabIndex_);
    const bool newer = saved && other.lastModified() > QFileInfo{toQString(*filePath_)}.lastModified();
    return showComparison(std::move(loaded), other.fileName(), newer);
}

bool MainWindow::compareWithVersion(const DrawingVersion& version) {
    if (activeDocTabIndex_ < 0 || blockEdit_ || !filePath_) {
        return false;
    }
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const QString path = toQString(*filePath_);
    auto loaded = version.commit.isEmpty() ? DrawingHistory{path}.load(version) : loadVersion(path, version);
    QGuiApplication::restoreOverrideCursor();
    constexpr qsizetype kMost = 40;
    const QString name = QStringLiteral("%1 \u2013 %2").arg(QLocale{}.toString(version.date, QLocale::ShortFormat), version.description);
    return showComparison(std::move(loaded), name.size() > kMost ? name.left(kMost) + QStringLiteral("\u2026") : name, false);
}

bool MainWindow::showComparison(std::expected<LoadedDrawing, QString> loaded, const QString& name, bool newer) {
    if (!loaded) {
        QMessageBox::warning(this, tl("Compare Drawings"), QStringLiteral("%1\n\n%2").arg(name, loaded.error()));
        return false;
    }
    canvasWidget_->clearSelection(); // its colour would hide those of the differences
    auto& dialog = compareDialog();
    dialog.compareWith({std::move(loaded->document), name, newer});
    dialog.show();
    dialog.raise();
    dialog.activateWindow();
    return true;
}

CompareDialog& MainWindow::compareDialog() {
    if (auto* known = findChild<CompareDialog*>()) {
        return *known;
    }
    auto* dialog = new CompareDialog{
        {
            .document = [this]() -> const core::model::Document& { return document_; },
            .number = [this] { return activeDocTabIndex_; },
            .look = [this](std::optional<ComparedLook> look) { canvasWidget_->setComparedLook(std::move(look)); },
            .show = [this](const core::commands::Change& change) {
                canvasWidget_->clearSelection();
                showArea(change.space, change.area);
            },
            .takeOver = [this](const core::commands::Comparison& comparison, std::span<const core::commands::Change> chosen) {
                canvasWidget_->finishTextEditing();
                canvasWidget_->cancelActiveTool();
                if (auto change = core::commands::takeOver(document_, comparison, chosen)) {
                    canvasWidget_->clearSelection();
                    undoStack_.executeAndPush(std::move(change), document_);
                }
            },
            .length = [this](double value) { return QString::fromStdString(formatLength(document_.units(), value, core::model::Zeros::Trim)); },
            .nameOfSpace = [this](core::model::SpaceId space) { return nameOfSpace(space); },
            .chooseOther = [this] { askForComparison(); },
        },
        this
    };
    placeInCorner(*dialog);
    return *dialog;
}

void MainWindow::placeInCorner(QWidget& window) const {
    const auto corner = canvasWidget_->mapToGlobal(QPoint{canvasWidget_->width(), 0});
    constexpr int kGap = 12;
    window.move(corner + QPoint{-window.width() - kGap, kGap});
}

} // namespace pongocad::ui
