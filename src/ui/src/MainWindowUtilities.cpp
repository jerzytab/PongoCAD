// MainWindow: sending a drawing with its files and looking for faults and texts in it.

#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ScriptEditorPage.hpp>

#include <pongocad/core/commands/Audit.hpp>
#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/commands/Repeats.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Units.hpp>
#include <pongocad/ui/AuditDialog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/CompareDialog.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/DrawingHistory.hpp>
#include <pongocad/ui/FindDialog.hpp>
#include <pongocad/ui/CommitPanel.hpp>
#include <pongocad/ui/HistoryPanel.hpp>
#include <pongocad/ui/TransmitDialog.hpp>

#include "MainWindowShared.hpp"
#include "CodeColors.hpp"
#include "RepeatsDialog.hpp"
#include "Translated.hpp"

#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QLocale>
#include <QFileInfo>
#include <QGuiApplication>
#include <QInputDialog>
#include <QMessageBox>
#include <QStackedWidget>

#include <algorithm>
#include <functional>
#include <cmath>
#include <memory>
#include <span>
#include <utility>

namespace pongocad::ui {

namespace {

QString nameOf(const DrawingVersion& version) {
    constexpr qsizetype kMost = 40;
    const QString name = QStringLiteral("%1 \u2013 %2").arg(programLocale().toString(version.date, QLocale::ShortFormat), version.description);
    return name.size() > kMost ? name.left(kMost) + QStringLiteral("\u2026") : name;
}

} // namespace

void MainWindow::registerUtilityCommands() {
    const auto on = [this](std::string_view name, std::function<void()> handler) {
        commandHandlers_.insert_or_assign(std::string{name}, std::move(handler));
    };
    on("ETRANSMIT", [this] { askForTransmit(); });
    on("AUDIT", [this] { auditDrawing(); });
    registerNoteCommands();
    on("REPEATS", [this] { findRepeatedShapes(); });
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

void MainWindow::findRepeatedShapes() {
    using core::commands::NamedRepeat;
    using core::commands::Repeat;
    canvasWidget_->finishTextEditing();
    canvasWidget_->cancelActiveTool();
    const auto selected = canvasWidget_->selectedEntityIds();
    repeatedSample_.assign(selected.begin(), selected.end());
    auto* dialog = findChild<RepeatsDialog*>();
    if (dialog != nullptr) {
        dialog->refresh();
    } else {
        dialog = new RepeatsDialog{
            {
                .find = [this]() -> std::vector<Repeat> {
                    if (activeDocTabIndex_ < 0) {
                        return {};
                    }
                    if (repeatedSample_.empty()) {
                        return core::commands::findRepeats(document_);
                    }
                    auto found = core::commands::findCopies(document_, repeatedSample_);
                    return found && !found->copies.empty() ? std::vector{std::move(*found)} : std::vector<Repeat>{};
                },
                .show = [this](const Repeat& repeat) {
                    auto all = repeat.sample;
                    for (const auto& copy : repeat.copies) {
                        all.insert(all.end(), copy.objects.begin(), copy.objects.end());
                    }
                    core::geometry::BoundingBox area;
                    for (const auto id : all) {
                        if (const auto* entity = document_.findEntity(id)) {
                            area.expandToInclude(entity->boundingBox());
                        }
                    }
                    showObjects(document_.currentSpace(), area, std::move(all));
                },
                .picture = [this](const Repeat& repeat, const QSize& size) {
                    std::vector<core::model::Entity> entities;
                    for (const auto id : repeat.sample) {
                        entities.push_back(*document_.findEntity(id));
                    }
                    return canvasWidget_->blockPreview(core::model::makeBlock("Shape", repeat.base, std::move(entities)), size, devicePixelRatioF());
                },
                .isNameFree = [this](const QString& name) { return document_.findBlock(name.toStdString()) == nullptr; },
                .replace = [this](std::span<const NamedRepeat> repeats) {
                    canvasWidget_->finishTextEditing();
                    canvasWidget_->cancelActiveTool();
                    auto change = core::commands::repeatsToBlocks(document_, repeats);
                    if (!change) {
                        return tl(change.error());
                    }
                    if (*change != nullptr) {
                        canvasWidget_->clearSelection();
                        undoStack_.executeAndPush(std::move(*change), document_);
                    }
                    return QString{};
                },
                .state = [this] { return std::pair{activeDocTabIndex_, document_.revision()}; },
            },
            this
        };
        placeInCorner(*dialog);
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

void MainWindow::setupHistory() {
    historyPanel_ = new HistoryPanel{
        {
            .save = [this] { askForVersion(); },
            .compare = [this](const QString& path, const DrawingVersion& version) {
                if (showDrawingFile(path)) {
                    compareWithVersion(version);
                }
            },
            .compareBoth = [this](const DrawingVersion& older, const DrawingVersion& newer) { compareVersions(older, newer); },
            .open = [this](const QString& path, const DrawingVersion& version) { isScriptFile(path) ? openScriptVersion(path, version) : openVersionOf(path, version); },
            .openFile = [this](const QString& path) {
                if (isScriptFile(path)) {
                    openScript(path);
                } else {
                    showDrawingFile(path);
                }
            },
            .remove = [this](const DrawingVersion& version) { removeVersion(version); },
            .show = [this](const QString& path, PastChange change) { showChangeOf(path, std::move(change)); },
            .hide = [this] { hidePastChange(); },
            .text = [this](const QString& path) {
                const int open = scriptEditor_->find(path);
                return open >= 0 ? std::optional{scriptEditor_->text(open)} : std::nullopt;
            },
            .saveFile = [this] { saveFileInView(); },
            .create = [this] {
                if (createRepositoryHere()) {
                    showPanel(*commitPanel_); // the first commit is made there
                }
            },
            .share = [this] { shareRepositoryHere(); },
            .help = [this] { helpWithGit(); },
        },
        this
    };
    addDockWidget(Qt::BottomDockWidgetArea, historyPanel_);
    splitDockWidget(historyPanel_, commandDock_, Qt::Vertical); // the command line stays at the very bottom
    historyPanel_->hide();
    connect(historyPanel_, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (!visible && historyPanel_->isHidden() && dockWidgetArea(historyPanel_) == Qt::BottomDockWidgetArea && !historyPanel_->isFloating()) {
            historyHeight_ = historyPanel_->height();
            keepCommandHeight(commandDock_->height());
        }
    });
    // Another program may have made a commit.
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, historyPanel_, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) {
            historyPanel_->refresh();
        }
    });
}

void MainWindow::showPastChange(PastChange change) {
    if (blockEdit_) {
        appendHistory(tl("COMPARE Close the block editor first."));
        return;
    }
    const auto& layouts = document_.layouts();
    const auto found = std::ranges::find(layouts, change.layout.toStdString(), &core::model::Layout::name);
    if (!change.layout.isEmpty() && found == layouts.end()) {
        hidePastChange();
        appendHistory(tl("The drawing does not have this layout any more: %1").arg(change.layout));
        return;
    }
    if (auto* compared = findChild<CompareDialog*>()) {
        compared->close(); // there are colours of one comparison at a time
    }
    const auto space = change.layout.isEmpty() ? core::model::SpaceId{} : found->id;
    canvasWidget_->clearSelection();
    showArea(space, change.area);
    change.look.spaceShown = space;
    canvasWidget_->setComparedLook(std::move(change.look));
    pastChangeRevision_ = document_.revision();
}

void MainWindow::hidePastChange() {
    if (canvasWidget_->showsPastChange()) {
        canvasWidget_->setComparedLook(std::nullopt);
    }
}

void MainWindow::toggleHistory() {
    if (historyPanel_->isHidden() || isBehindTab(historyPanel_)) {
        showPanel(*historyPanel_);
    } else {
        historyPanel_->hide();
        if (isScriptShown()) {
            scriptEditor_->giveKeyboard();
        } else {
            giveKeyboardToDrawing();
        }
    }
}

void MainWindow::askForComparison() {
    canvasWidget_->finishTextEditing();
    canvasWidget_->cancelActiveTool();
    if (blockEdit_) {
        appendHistory(tl("COMPARE Close the block editor first."));
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, tl("Compare with a Drawing"), startFolder(), openFilter());
    if (!path.isEmpty()) {
        compareWith(path);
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
    historyPanel_->refresh();
    appendHistory(tl("Version saved in %1. HISTORY shows the versions of this file.").arg(QDir::toNativeSeparators(history.file())));
    return true;
}

void MainWindow::removeVersion(const DrawingVersion& version) {
    const QString question = tl("Delete the version “%1” from the history of this drawing? This cannot be undone.").arg(version.description.toHtmlEscaped());
    if (QMessageBox::question(this, tl("Delete Version"), question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    if (const auto done = DrawingHistory{toQString(*filePath_)}.remove(version); !done) {
        QMessageBox::warning(this, tl("Delete Version"), done.error());
        return;
    }
    historyPanel_->refresh();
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

std::expected<LoadedDrawing, QString> MainWindow::loadedVersion(const QString& path, const DrawingVersion& version) const {
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    auto loaded = loadAnyVersion(path, version);
    QGuiApplication::restoreOverrideCursor();
    return loaded;
}

bool MainWindow::compareWithVersion(const DrawingVersion& version) {
    if (activeDocTabIndex_ < 0 || !filePath_) {
        return false;
    }
    if (blockEdit_) {
        appendHistory(tl("COMPARE Close the block editor first."));
        return false;
    }
    return showComparison(loadedVersion(toQString(*filePath_), version), nameOf(version), false);
}

bool MainWindow::compareVersions(const DrawingVersion& older, const DrawingVersion& newer) {
    if (activeDocTabIndex_ < 0 || !filePath_) {
        return false;
    }
    const QString path = toQString(*filePath_);
    auto before = loadedVersion(path, older);
    auto after = loadedVersion(path, newer);
    if (!before || !after) {
        const auto& failed = before ? newer : older;
        return showComparison(std::unexpected{before ? after.error() : before.error()}, nameOf(failed), false);
    }
    addVersion(std::move(*after), path, newer);
    return showComparison(std::move(before), nameOf(older), false);
}

bool MainWindow::openVersion(const DrawingVersion& version) {
    return activeDocTabIndex_ >= 0 && filePath_ && openVersionOf(toQString(*filePath_), version);
}

bool MainWindow::showDrawingFile(const QString& path) {
    const int open = findOpenDrawing(toPath(path));
    if (open < 0) {
        return openDrawingFile(path);
    }
    if (open != activeDocTabIndex_ || centralStack_->currentWidget() != drawingPageWidget_) {
        switchToDrawingTab(open);
    }
    return true;
}

void MainWindow::showChangeOf(const QString& path, PastChange change) {
    if (QFileInfo::exists(path) && showDrawingFile(path)) {
        showPastChange(std::move(change));
    }
}

bool MainWindow::openVersionOf(const QString& path, const DrawingVersion& version) {
    auto loaded = loadedVersion(path, version);
    if (!loaded) {
        QMessageBox::warning(this, tl("The drawing cannot be opened"), QStringLiteral("%1\n\n%2").arg(nameOf(version), loaded.error()));
        return false;
    }
    addVersion(std::move(*loaded), path, version);
    return true;
}

void MainWindow::addVersion(LoadedDrawing loaded, const QString& path, const DrawingVersion& version) {
    // Without its file: saving must not write an old version over the drawing.
    const QString name = QStringLiteral("%1 (%2)").arg(
        QFileInfo{path}.completeBaseName(), programLocale().toString(version.date, QLocale::ShortFormat)
    );
    addDrawing(std::move(loaded.document), std::nullopt, name);
    showMissingReferences(loaded.missingReferences);
}

bool MainWindow::showComparison(std::expected<LoadedDrawing, QString> loaded, const QString& name, bool newer) {
    if (!loaded) {
        QMessageBox::warning(this, tl("Compare Drawings"), QStringLiteral("%1\n\n%2").arg(name, loaded.error()));
        return false;
    }
    canvasWidget_->clearSelection(); // its colour would hide those of the differences
    forgetPastChange();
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
