// MainWindow: new / open / save, unsaved-changes prompt, recent files and
// autosave. Reading and writing files is in DocumentFile.cpp.

#include <pongocad/ui/DifferencePage.hpp>
#include "LongWork.hpp"
#include "MergePage.hpp"
#include <pongocad/ui/CommitPanel.hpp>
#include <pongocad/ui/HistoryPanel.hpp>
#include <pongocad/io/dxf/IDxfWriter.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ScriptEditorPage.hpp>
#include <pongocad/ui/MapPanel.hpp>

#include <pongocad/core/commands/Paste.hpp>
#include <pongocad/core/model/References.hpp>
#include <pongocad/core/model/Units.hpp>

#include <pongocad/io/dxf/ReferencePath.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>

#include <pongocad/ui/DrawingDraft.hpp>
#include "DwgCopy.hpp"
#include "MainWindowShared.hpp"
#include "RecentList.hpp"
#include "ModelPanes.hpp"
#include "Translated.hpp"

#include <QCheckBox>
#include <QCloseEvent>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QInputDialog>
#include <QLayout>
#include <QLockFile>
#include <QScopedValueRollback>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QToolButton>
#include <QUuid>

#include <algorithm>
#include <chrono>
#include <system_error>
#include <utility>
#include <vector>

namespace pongocad::ui {

namespace {

const QString kRecentFilesKey = QStringLiteral("files/recent");
const QString kPinnedFilesKey = QStringLiteral("files/pinned");
const QString kLastFolderKey = QStringLiteral("files/lastFolder");
const QString kDwgWarningOffKey = QStringLiteral("files/dwgWarningOff");

/// Tells that a DWG may have been read with differences. Always shown when
/// something was left out, otherwise until the user switches it off.
void warnAboutDwg(QWidget* parent, const QString& skipped, const QString& saving) {
    if (skipped.isEmpty() && QSettings{}.value(kDwgWarningOffKey, false).toBool()) {
        return;
    }
    QMessageBox box{QMessageBox::Warning, tl("DWG Import"),
        tl("DWG is a closed format, so parts of this drawing may look different than in AutoCAD or be missing. Check it before you rely on it."),
        QMessageBox::Ok, parent};
    box.setObjectName(QStringLiteral("dwgWarning"));
    box.setInformativeText(skipped.isEmpty() ? saving : QStringLiteral("%1.\n\n%2").arg(skipped, saving));
    if (skipped.isEmpty()) {
        box.setCheckBox(new QCheckBox{tl("Do not show this again"), &box});
    }
    box.exec();
    if (box.checkBox() != nullptr && box.checkBox()->isChecked()) {
        QSettings{}.setValue(kDwgWarningOffKey, true);
    }
}

QString dwgFilter() {
    return tl("AutoCAD 2004 DWG (*.dwg)");
}

QString filterOf(FileFormat format) {
    return format == FileFormat::Dwg ? dwgFilter() : format == FileFormat::Dxf ? dxfFilter() : nativeFilter();
}

QString extensionOf(const QString& filter) {
    return filter == dwgFilter() ? QStringLiteral(".dwg") : filter == dxfFilter() ? QStringLiteral(".dxf") : QStringLiteral(".pongo");
}

} // namespace

QString nativeFilter() {
    return tl("PongoCAD drawing (*.pongo)");
}

QString dxfFilter() {
    return tl("AutoCAD 2007 DXF (*.dxf)");
}

QString openFilter() {
    return tl("Drawings (*.pongo *.mcad *.dxf *.dwg);;PongoCAD drawing (*.pongo);;AutoCAD DXF (*.dxf);;AutoCAD DWG (*.dwg)");
}

QString startFolder() {
    const QString last = QSettings{}.value(kLastFolderKey).toString();
    if (!last.isEmpty() && QDir{last}.exists()) {
        return last;
    }
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
}


void rememberFolder(const QString& filePath) {
    QSettings{}.setValue(kLastFolderKey, QFileInfo{filePath}.absolutePath());
}

void MainWindow::registerFileCommands() {
    const auto on = [this](std::string_view name, std::function<void()> handler) {
        commandHandlers_.insert_or_assign(std::string{name}, std::move(handler));
    };
    on("NEW", [this] { newDrawing(); });
    on("OPEN", [this] { openDrawing(); });
    on("QSAVE", [this] { isScriptShown() ? scriptEditor_->save(scriptEditor_->current(), false) : saveDrawing(); });
    on("SAVEAS", [this] { isScriptShown() ? scriptEditor_->save(scriptEditor_->current(), true) : saveDrawingAs(); });
    on("CLOSE", [this] {
        if (isSettingsShown()) {
            closeSettings();
        } else if (isDifferenceShown()) {
            closeDifference();
        } else if (isMergeShown()) {
            (void)closeMerge();
        } else if (isScriptShown()) {
            scriptEditor_->closeFile(scriptEditor_->current());
        } else {
            (void)closeDrawing(activeDocTabIndex_);
        }
    });
    on("QUIT", [this] { close(); });
    on("IMPORT", [this] { askForImport(); });
    on("EXPORT", [this] { askForExport(); });
    on("EXPORTDXF", [this] { askForDxfExport(); });
    on("EXPORTDWG", [this] { askForDwgExport(); });
    on("DRAWINGRECOVERY", [this] { recoverDrawings(); });
    on("CLOSEALL", [this] { closeDrawingsExcept(-1); });
    on("TILEVERTICAL", [this] { toggleTiling(Qt::Horizontal); });
    on("TILEHORIZONTAL", [this] { toggleTiling(Qt::Vertical); });

    recentFiles_ = RecentFiles{QSettings{}.value(kRecentFilesKey).toStringList(), QSettings{}.value(kPinnedFilesKey).toStringList()};
    savedRevision_ = drawing().revision();
    autosavedRevision_ = savedRevision_;

    autosaveTimer_ = new QTimer{this};
    connect(autosaveTimer_, &QTimer::timeout, this, &MainWindow::autosave);
    startAutosave();

    updateDocumentTitle();
}

// ---------------------------------------------------------------------------
// Document state
// ---------------------------------------------------------------------------

bool MainWindow::isDocumentModified() const noexcept {
    return isDrawingModified(activeDocTabIndex_);
}

QString MainWindow::documentDisplayName() const {
    return drawingName(activeDocTabIndex_);
}

void MainWindow::updateDocumentTitle() {
    followRepository();
    if (mapPanel_ != nullptr) {
        mapPanel_->setDrawing(activeDocTabIndex_ >= 0 ? &document_ : nullptr);
        if (std::ranges::contains(document_.mapContents().layers, false, &core::model::MapLayer::isFile)) {
            QMetaObject::invokeMethod(this, &MainWindow::askAboutServers, Qt::QueuedConnection);
        }
    }
    if (historyPanel_ != nullptr) {
        historyPanel_->setFile(fileInView());
    }
    if (isScriptShown() && scriptEditor_->current() >= 0) {
        setWindowTitle(QStringLiteral("PongoCAD - %1[*]").arg(scriptEditor_->name(scriptEditor_->current())));
        setWindowModified(scriptEditor_->isModified(scriptEditor_->current()));
        refreshDrawingTabs();
        return;
    }
    if (isDifferenceShown() || isMergeShown()) {
        const auto shown = isMergeShown() ? tl("Merge: %1").arg(mergePage_->other()) : tl("Changes: %1").arg(differencePage_->name());
        setWindowTitle(QStringLiteral("PongoCAD - %1[*]").arg(shown));
        setWindowModified(false);
        refreshDrawingTabs();
        return;
    }
    if (activeDocTabIndex_ < 0) {
        setWindowTitle(QStringLiteral("PongoCAD"));
        setWindowModified(false);
        refreshDrawingTabs();
        return;
    }
    QString name = documentDisplayName();
    if (blockEdit_) {
        name += tl(" · block %1").arg(QString::fromStdString(blockEdit_->name));
    }
    // "[*]" is where Qt shows the modified marker.
    setWindowTitle(QStringLiteral("PongoCAD - %1[*]").arg(name));
    setWindowModified(isDocumentModified());
    refreshDrawingTabs();
}

void MainWindow::replaceDocument(
    core::model::Document document, std::optional<std::filesystem::path> path, const QString& name
) {
    blockEdit_.reset();
    showBlockEditBar();
    chatDraft_->restore(nullptr);
    document_ = std::move(document);
    undoStack_.clear();
    undoStack_.setChangeListener([this] { onDocumentChanged(); });
    filePath_ = std::move(path);
    untitledName_ = name;
    savedRevision_ = drawing().revision();
    autosavedRevision_ = savedRevision_;
    switchToDrawingTab(activeDocTabIndex_);
    if (auto* arranged = layout()) {
        arranged->activate(); // the view is fitted to the size the canvas has with the toolbars shown
    }
    if (canvasWidget_) {
        modelPanes_->set({});
        canvasWidget_->setDocumentAndUndoStack(&document_, &undoStack_);
        canvasWidget_->toolSettings().layerIsolation = {};
        canvasWidget_->toolSettings().insertBlock.clear();
        refreshPropertiesPanel();
        canvasWidget_->restoreViewRotation();
        canvasWidget_->zoomExtents();
        modelPanes_->show(document_.screenParts());
    }
    layerHistory_.clear();
    onDocumentChanged();
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

void MainWindow::newDrawing() {
    addDrawing(core::model::Document{}, std::nullopt, tl("Drawing%1").arg(++lastUntitled_));
    appendHistory(tl("New drawing created: %1").arg(documentDisplayName()));
}

void MainWindow::openDrawing() {
    const QStringList paths =
        QFileDialog::getOpenFileNames(this, tl("Open Drawing"), startFolder(), openFilter());
    for (const QString& path : paths) {
        openDrawingFile(path);
    }
}

void MainWindow::reloadDrawing(int docIndex) {
    const auto path = *drawingPath(docIndex);
    const QString shownPath = QDir::toNativeSeparators(toQString(path));
    auto loaded = loadDrawing(path);
    if (!loaded) {
        appendHistory(QStringLiteral("%1: %2").arg(shownPath, loaded.error()));
        return;
    }
    fillFields(loaded->document, path);
    const QString skipped = loaded->importReport ? describeSkipped(*loaded->importReport) : QString{};
    const bool keepPath = skipped.isEmpty() || formatForPath(path) == FileFormat::Dwg;
    switchToDrawingTab(docIndex);
    auto views = canvasWidget_->views();
    discardAutosave();
    parkDrawing(); // ends what is under way
    detachSideDrawing();
    drawings_[static_cast<std::size_t>(docIndex)] = {};
    activeDocTabIndex_ = docIndex;
    replaceDocument(std::move(loaded->document), keepPath ? std::optional{path} : std::nullopt, QFileInfo{toQString(path)}.completeBaseName());
    canvasWidget_->setViews(std::move(views));
    showSideDrawing();
    appendHistory(tl("Read again, because the file has changed: %1").arg(shownPath));
    if (!skipped.isEmpty()) {
        appendHistory(skipped);
    }
}

std::expected<LoadedDrawing, QString> MainWindow::readPatiently(const std::filesystem::path& path, bool asUnderlay) {
    const auto load = [path, asUnderlay, drawing = filePath_.value_or(std::filesystem::path{})](LongWork* work) {
        return asUnderlay ? loadUnderlay(path, drawing, work) : loadDrawing(path, {}, work);
    };
    constexpr qint64 kLarge = 20'000'000;
    const QFileInfo file{toQString(path)};
    if (formatForPath(path) != FileFormat::Dwg && file.size() < kLarge) {
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        auto loaded = load(nullptr);
        QGuiApplication::restoreOverrideCursor();
        return loaded;
    }
    const QScopedValueRollback waiting{isWaiting_, true};
    auto loaded = inBackground<std::expected<LoadedDrawing, QString>>(this, file.fileName(), [load](LongWork& work) { return load(&work); });
    if (!loaded) {
        appendHistory(tl("Opening was cancelled: %1").arg(file.fileName()));
        return std::unexpected{QString{}};
    }
    return std::move(*loaded);
}

bool MainWindow::openDrawingFile(const QString& path) {
    if (const int open = findOpenDrawing(toPath(path)); open >= 0) {
        switchToDrawingTab(open);
        appendHistory(tl("This drawing is already open: %1").arg(QDir::toNativeSeparators(path)));
        return true;
    }
    auto loaded = readPatiently(toPath(path), false);
    if (!loaded && loaded.error().isNull()) {
        return false;
    }
    if (!loaded) {
        QMessageBox::warning(
            this,
            tl("The drawing cannot be opened"),
            QStringLiteral("%1\n\n%2").arg(QDir::toNativeSeparators(path), loaded.error())
        );
        forgetRecentFile(path);
        return false;
    }

    rememberFolder(path);
    rememberRecentFile(path);
    const QStringList missing = loaded->missingReferences;
    const QString skipped = loaded->importReport ? describeSkipped(*loaded->importReport) : QString{};
    // Saving over a DXF would drop what PongoCAD could not read, so such a
    // drawing is not tied to its file: the next save asks for a new name.
    // A DWG is: the file with all that was in it is kept beside.
    const bool fromDwg = formatForPath(toPath(path)) == FileFormat::Dwg;
    const bool keepPath = skipped.isEmpty() || fromDwg;
    fillFields(loaded->document, toPath(path));
    addDrawing(
        std::move(loaded->document), keepPath ? std::optional{toPath(path)} : std::nullopt, QFileInfo{path}.completeBaseName()
    );

    appendHistory(tl("Opened: %1 (%2 objects)")
                      .arg(QDir::toNativeSeparators(path))
                      .arg(document_.entityCount()));
    const bool foreignDwg = fromDwg && !isOwnDwg(toPath(path));
    const QString saving = tl("Saving writes to this file in the format of AutoCAD 2004. The file as it is now will be kept beside it, with “ - original” in its name.");
    if (foreignDwg) {
        appendHistory(saving);
    }
    if (!skipped.isEmpty()) {
        appendHistory(skipped);
    }
    if (foreignDwg || (fromDwg && !skipped.isEmpty())) {
        warnAboutDwg(this, skipped, saving);
    } else if (!skipped.isEmpty()) {
        QMessageBox::information(
            this,
            tl("DXF Import"),
            tl(
                "%1.\n\nTo keep these objects in the original file, the drawing will be saved under a new name.")
                .arg(skipped)
        );
    }
    showMissingReferences(missing);
    return true;
}

bool MainWindow::saveDrawing() {
    canvasWidget_->finishTextEditing();
    if (!filePath_) {
        return saveDrawingAs();
    }
    if (!applyBlockEdit()) {
        return false;
    }
    return saveDrawingTo(*filePath_);
}

bool MainWindow::saveDrawingAs(std::optional<FileFormat> only) {
    canvasWidget_->finishTextEditing();
    if (!applyBlockEdit()) { // the file holds the drawing with the block as it is now
        return false;
    }
    const auto now = filePath_ ? formatForPath(*filePath_) : std::nullopt;
    const auto wanted = only.value_or(now.value_or(program_.saveAsDxf ? FileFormat::Dxf : FileFormat::Native));
    QString selectedFilter = filterOf(wanted);
    QString suggested = QDir{startFolder()}.filePath(documentDisplayName());
    if (const auto format = formatForPath(toPath(suggested)); format && format != wanted) {
        const QFileInfo file{suggested};
        suggested = file.dir().filePath(file.completeBaseName());
    }
    if (!formatForPath(toPath(suggested))) {
        suggested += extensionOf(selectedFilter);
    }
    QString path = QFileDialog::getSaveFileName(
        this,
        tl("Save Drawing As"),
        suggested,
        only ? selectedFilter : QStringList{nativeFilter(), dxfFilter(), dwgFilter()}.join(QStringLiteral(";;")),
        &selectedFilter
    );
    if (path.isEmpty()) {
        return false;
    }
    if (!formatForPath(toPath(path))) {
        path += extensionOf(selectedFilter);
    }
    return saveDrawingTo(toPath(path));
}

bool MainWindow::saveDrawingTo(const std::filesystem::path& path) {
    if (const int open = findOpenDrawing(path); open >= 0 && open != activeDocTabIndex_) {
        QMessageBox::warning(
            this, tl("The drawing cannot be saved"),
            tl("%1\n\nThis file is open in another tab.").arg(QDir::toNativeSeparators(toQString(path)))
        );
        return false;
    }
    if (canvasWidget_) {
        canvasWidget_->leaveSheetView();
    }
    auto facts = fieldFacts(path);
    facts.saving = true;
    updateFields(facts);
    keepScreenParts();
    const bool asDwg = formatForPath(path) == FileFormat::Dwg;
    std::optional<SavedDwg> dwg;
    const auto revision = drawing().revision(); // a script may change it while a DWG is being written
    if (asDwg) {
        dwg = writeDwg(path, tl("The drawing cannot be saved"));
        if (!dwg) {
            return false;
        }
    } else if (auto saved = ui::saveDrawing(drawing(), path); !saved) {
        QMessageBox::warning(
            this,
            tl("The drawing cannot be saved"),
            QStringLiteral("%1\n\n%2").arg(QDir::toNativeSeparators(toQString(path)), saved.error())
        );
        return false;
    }
    filePath_ = path;
    savedRevision_ = revision;
    autosavedRevision_ = savedRevision_;
    const QString pathText = toQString(path);
    rememberFolder(pathText);
    rememberRecentFile(pathText);
    discardAutosave();
    updateDocumentTitle();
    historyPanel_->refresh();
    commitPanel_->refresh();
    appendHistory(tl("Saved: %1").arg(QDir::toNativeSeparators(pathText)));
    if (formatForPath(path) == FileFormat::Dxf) {
        tellWhatIsLost(QStringLiteral("DXF"));
    }
    if (dwg) {
        tellAboutDwg(*dwg, tl("Save Drawing As"));
    }
    return true;
}

std::optional<SavedDwg> MainWindow::writeDwg(const std::filesystem::path& path, const QString& title) {
    const auto real = QFileInfo{toQString(path)}.canonicalFilePath(); // empty for a new file
    const bool isAttached = !real.isEmpty() && std::ranges::any_of(drawing().blocks(), [&](const auto& block) {
        return core::model::isReference(*block) && QFileInfo{QString::fromStdString(block->traits.file)}.canonicalFilePath() == real;
    });
    using Saved = std::expected<SavedDwg, QString>;
    Saved saved = std::unexpected{tl("This DWG file is attached to the drawing. Choose another name.")};
    if (!isAttached) {
        const QScopedValueRollback waiting{isWaiting_, true};
        const auto copy = std::make_shared<const core::model::Document>(drawing());
        auto done = inBackground<Saved>(this, title, [copy, path](LongWork& work) { return saveDwg(*copy, path, &work); });
        if (!done) {
            appendHistory(tl("Saving was cancelled. The file is as it was: %1").arg(QDir::toNativeSeparators(toQString(path))));
            return std::nullopt;
        }
        saved = std::move(*done);
    }
    if (!saved) {
        QMessageBox::warning(this, title, QStringLiteral("%1\n\n%2").arg(QDir::toNativeSeparators(toQString(path)), saved.error()));
        return std::nullopt;
    }
    return std::move(*saved);
}

void MainWindow::tellAboutDwg(const SavedDwg& saved, const QString& title) {
    if (!saved.original.isEmpty()) {
        appendHistory(tl("The file that was there before is kept as: %1").arg(QDir::toNativeSeparators(saved.original)));
    }
    tellWhatIsLost(QStringLiteral("DWG"));
    if (!drawing().ties().empty() || std::ranges::any_of(drawing().blocks(), [](const auto& block) { return !block->traits.behavior.empty(); })) {
        appendHistory(tl("In a DWG file dynamic blocks are saved as plain blocks that look as they do now, and constraints are left out."));
    }
    const auto list = saved.lacks.isEmpty() ? QString{} : tl("The DWG file differs from the drawing. It has:\n%1").arg(saved.lacks.join(QLatin1Char{'\n'}));
    if (!list.isEmpty()) {
        appendHistory(list);
        if (list != toldOfDwg_) {
            QMessageBox::warning(this, title, list);
        }
    }
    toldOfDwg_ = list;
}

void MainWindow::tellWhatIsLost(const QString& format) {
    if (std::ranges::any_of(drawing().blocks(), [](const auto& block) {
            return core::model::isReference(*block) && !io::dxf::isDwg(toPath(QString::fromStdString(block->traits.file)));
        })) {
        appendHistory(tl("In a %1 file .pongo and .dxf underlays are saved as plain blocks, without a link to the files.").arg(format));
    }
    if (std::ranges::any_of(drawing().entities(), core::model::hasFields, &core::model::Entity::geometry)) {
        appendHistory(tl("In a %1 file fields are saved as plain text. A .pongo file keeps them.").arg(format));
    }
    if (!drawing().notes().empty()) {
        appendHistory(tl("A %1 file does not keep the notes of objects. A .pongo file does.").arg(format));
    }
    if (const auto count = io::dxf::objectsWithTooMuchData(drawing()); count > 0) {
        appendHistory(tl("A %1 file takes about 15 kB of data of one object. Objects that have more, so a part was left out: %2. A .pongo file keeps all.").arg(format).arg(count));
    }
    if (drawing().project() != core::model::ProjectSettings{}) {
        appendHistory(tl("A %1 file does not keep project properties such as the background color. A .pongo file does.").arg(format));
    }
}

void MainWindow::askForExport() {
    const QStringList formats{QStringLiteral("PDF"), QStringLiteral("DXF"), QStringLiteral("DWG")};
    bool accepted = false;
    const auto format = QInputDialog::getItem(this, tl("Export to Another Format"), tl("Format:"), formats, 0, false, &accepted);
    if (accepted) {
        commandHandlers_.at("EXPORT" + format.toStdString())();
    }
}

void MainWindow::askForDxfExport() {
    canvasWidget_->finishTextEditing();
    const QString name = QFileInfo{documentDisplayName()}.completeBaseName();
    QString path = QFileDialog::getSaveFileName(this, tl("Export to DXF"), QDir{startFolder()}.filePath(name + QStringLiteral(".dxf")), dxfFilter());
    if (path.isEmpty()) {
        return;
    }
    if (formatForPath(toPath(path)) != FileFormat::Dxf) {
        path += QStringLiteral(".dxf");
    }
    exportDxf(path);
}

bool MainWindow::prepareForExport() {
    canvasWidget_->finishTextEditing();
    if (!applyBlockEdit()) {
        return false;
    }
    canvasWidget_->leaveSheetView();
    updateFields(fieldFacts(filePath_));
    keepScreenParts();
    return true;
}

bool MainWindow::exportDxf(const QString& path) {
    if (!prepareForExport()) {
        return false;
    }
    const auto saved = findOpenDrawing(toPath(path)) >= 0
        ? std::unexpected{tl("This file is open in PongoCAD. Choose another name or use Save.")}
        : ui::saveDrawing(drawing(), toPath(path));
    if (!saved) {
        QMessageBox::warning(this, tl("Export to DXF"), QStringLiteral("%1\n\n%2").arg(QDir::toNativeSeparators(path), saved.error()));
        return false;
    }
    rememberFolder(path);
    appendHistory(tl("Saved: %1").arg(QDir::toNativeSeparators(path)));
    tellWhatIsLost(QStringLiteral("DXF"));
    return true;
}

void MainWindow::askForDwgExport() {
    canvasWidget_->finishTextEditing();
    const QString name = QFileInfo{documentDisplayName()}.completeBaseName() + tl(" - copy");
    QString path = QFileDialog::getSaveFileName(
        this, tl("Export to DWG"), QDir{startFolder()}.filePath(name + QStringLiteral(".dwg")), dwgFilter()
    );
    if (path.isEmpty()) {
        return;
    }
    if (formatForPath(toPath(path)) != FileFormat::Dwg) {
        path += QStringLiteral(".dwg");
    }
    exportDwg(path);
}

bool MainWindow::exportDwg(const QString& path) {
    if (!prepareForExport()) {
        return false;
    }
    if (findOpenDrawing(toPath(path)) >= 0) {
        QMessageBox::warning(
            this, tl("Export to DWG"),
            QStringLiteral("%1\n\n%2").arg(QDir::toNativeSeparators(path), tl("This file is open in PongoCAD. Choose another name or use Save."))
        );
        return false;
    }
    const auto saved = writeDwg(toPath(path), tl("Export to DWG"));
    if (!saved) {
        return false;
    }
    rememberFolder(path);
    appendHistory(tl("Saved: %1").arg(QDir::toNativeSeparators(path)));
    tellAboutDwg(*saved, tl("Export to DWG"));
    return true;
}

void MainWindow::askForImport() {
    canvasWidget_->cancelActiveTool();
    const QString path = QFileDialog::getOpenFileName(this, tl("Import Objects of a Drawing"), startFolder(), openFilter());
    if (!path.isEmpty()) {
        importFile(path);
    }
}

bool MainWindow::importFile(const QString& path) {
    canvasWidget_->finishTextEditing();
    // Refuses a file that would bring this drawing into itself.
    const auto loaded = readPatiently(toPath(path), true);
    if (!loaded && loaded.error().isNull()) {
        return false;
    }
    if (!loaded) {
        QMessageBox::warning(this, tl("Import"), QStringLiteral("%1\n\n%2").arg(QDir::toNativeSeparators(path), loaded.error()));
        return false;
    }
    rememberFolder(path);
    std::vector<core::model::EntityId> ids;
    for (const auto& entity : loaded->document.entities()) {
        if (entity.space == core::model::SpaceId{}) {
            ids.push_back(entity.id);
        }
    }
    if (ids.empty()) {
        appendHistory(tl("IMPORT There are no objects in the model of this file."));
        return false;
    }
    auto objects = core::commands::copyOfObjects(loaded->document, ids);
    if (const double scale = core::model::insertScale(loaded->document.units(), document_.units()); scale != 1.0) {
        objects = core::commands::scaledObjects(objects, scale);
    }
    const bool wasEmpty = document_.entityCount() == 0;
    undoStack_.executeAndPush(
        std::make_unique<core::commands::PasteCommand>(
            std::make_shared<const core::model::Document>(std::move(objects)), core::geometry::Vec2{}, "IMPORT"
        ),
        document_
    );
    if (wasEmpty) {
        canvasWidget_->zoomExtents();
    }
    appendHistory(tl("Imported: %1 (%2 objects)").arg(QDir::toNativeSeparators(path)).arg(ids.size()));
    if (const QString skipped = loaded->importReport ? describeSkipped(*loaded->importReport) : QString{}; !skipped.isEmpty()) {
        appendHistory(skipped);
    }
    showMissingReferences(loaded->missingReferences);
    return true;
}

bool MainWindow::confirmDiscardChanges() {
    canvasWidget_->finishTextEditing();
    if (!closeBlockEditor()) {
        return false;
    }
    if (canvasWidget_) {
        canvasWidget_->leaveSheetView(); // may be a change
    }
    if (!isDocumentModified()) {
        return true;
    }
    QMessageBox box{this};
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle(QStringLiteral("PongoCAD"));
    box.setText(tl("Save changes to drawing %1?").arg(documentDisplayName()));
    auto* save = box.addButton(tl("Save"), QMessageBox::AcceptRole);
    auto* discard = box.addButton(tl("Don't Save"), QMessageBox::DestructiveRole);
    box.addButton(tl("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(save);
    box.exec();

    if (box.clickedButton() == save) {
        return saveDrawing();
    }
    return box.clickedButton() == discard;
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (isWaiting_) {
        event->ignore();
        return;
    }
    canvasWidget_->finishTextEditing(); // may be a change
    for (int i = 0; i < static_cast<int>(drawings_.size()); ++i) {
        if (!isDrawingModified(i)) {
            continue;
        }
        switchToDrawingTab(i); // to see what the question is about
        if (!confirmDiscardChanges()) {
            event->ignore();
            return;
        }
    }
    if (!scriptEditor_->mayClose() || !mayDropMerge()) {
        event->ignore();
        return;
    }
    saveArrangement();
    discardAutosave();
    for (const auto& parked : drawings_) {
        std::error_code ignored;
        std::filesystem::remove(parked.autosaveFile, ignored);
    }
    scriptEditor_->dropCopies();
    event->accept();
}

// ---------------------------------------------------------------------------
// Recent files
// ---------------------------------------------------------------------------

void MainWindow::rememberRecentFile(const QString& path) {
    recentFiles_.add(QDir::cleanPath(path));
    recentFilesChanged();
}

void MainWindow::forgetRecentFile(const QString& path) {
    recentFiles_.remove(path);
    recentFilesChanged();
}

void MainWindow::pinRecentFile(const QString& path, bool pinned) {
    recentFiles_.setPinned(path, pinned);
    recentFilesChanged();
}

void MainWindow::recentFilesChanged() {
    QSettings settings;
    settings.setValue(kRecentFilesKey, recentFiles_.paths());
    settings.setValue(kPinnedFilesKey, recentFiles_.pinned());
    refreshStartPage();
}

RecentDrawings MainWindow::recentDrawings() {
    return {
        .items = [this] {
            std::vector<RecentDrawing> out;
            for (const auto& path : recentFiles_.paths()) {
                out.push_back({path, recentFiles_.isPinned(path)});
            }
            return out;
        },
        .open = [this](const QString& path) { openDrawingFile(path); },
        .unpin = [this](const QString& path) { pinRecentFile(path, false); },
        .fillMenu = [this](QMenu& menu, const QString& path) {
            menu.setStyleSheet(popupMenuStyleSheet());
            const bool pinned = recentFiles_.isPinned(path);
            connect(menu.addAction(CadIcons::icon(CadIconId::Pin, 16), pinned ? tl("Unpin") : tl("Pin to the Top")), &QAction::triggered, this, [this, path, pinned] {
                pinRecentFile(path, !pinned);
            });
            connect(menu.addAction(tl("Remove from List")), &QAction::triggered, this, [this, path] { forgetRecentFile(path); });
        },
    };
}

void MainWindow::populateRecentFilesMenu(QMenu* menu) {
    menu->clear();
    if (recentFiles_.paths().isEmpty()) {
        menu->addAction(tl("(no recent drawings)"))->setEnabled(false);
        return;
    }
    int number = 1;
    for (const QString& path : recentFiles_.paths()) {
        const QString label = QStringLiteral("&%1 %2").arg(number++).arg(QFileInfo{path}.fileName());
        auto* action = menu->addAction(CadIcons::icon(CadIconId::OpenFile, 16), label);
        action->setToolTip(QDir::toNativeSeparators(path));
        action->setStatusTip(QDir::toNativeSeparators(path));
        connect(action, &QAction::triggered, this, [this, path] { openDrawingFile(path); });
    }
    menu->addSeparator();
    connect(menu->addAction(tl("Clear List")), &QAction::triggered, this, [this] {
        recentFiles_.clear();
        recentFilesChanged();
    });
}

// ---------------------------------------------------------------------------
// Autosave: a copy in the app data folder, removed after a normal save or
// close, offered for recovery when it is still there at the next start.
//
// The name of a copy begins with the session of its window, which holds the
// file <session>.lock as long as it lives. So copies of another PongoCAD that
// is running are told from those left after a failure.
// ---------------------------------------------------------------------------

std::filesystem::path MainWindow::autosaveFolder() {
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return toPath(QDir{folder}.filePath(QStringLiteral("autosave")));
}

namespace {

QString shown(const std::filesystem::path& path) {
    return QString::fromStdU16String(path.u16string());
}

QString lockOf(const std::filesystem::path& folder, const QString& session) {
    return shown(folder / toPath(session + QStringLiteral(".lock")));
}

const QString kDrawingCopy = QStringLiteral("pongo");

bool isScriptCopy(const std::filesystem::path& copy) { return shown(copy.extension()) == QLatin1Char{'.'} + ScriptEditorPage::kCopySuffix; }

/// Of a window that is open, in this program or another one.
bool isInUse(const std::filesystem::path& copy) {
    const auto name = shown(copy.filename());
    const auto end = name.indexOf(QLatin1Char{'_'});
    if (end < 0) {
        return false;
    }
    QLockFile lock{lockOf(copy.parent_path(), name.first(end))};
    lock.setStaleLockTime(0); // however old, while its program runs
    return !lock.tryLock(0) && lock.error() == QLockFile::LockFailedError;
}

} // namespace

std::filesystem::path MainWindow::newCopyFile(const QString& suffix) {
    std::error_code ignored;
    std::filesystem::create_directories(autosaveFolder(), ignored);
    if (!autosaveLock_) {
        autosaveSession_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
        autosaveLock_ = std::make_unique<QLockFile>(lockOf(autosaveFolder(), autosaveSession_));
        autosaveLock_->setStaleLockTime(0);
        static_cast<void>(autosaveLock_->tryLock(0)); // copies are of use without it, too
    }
    const auto unique = QUuid::createUuid().toString(QUuid::WithoutBraces);
    return autosaveFolder() / toPath(QStringLiteral("%1_%2.%3").arg(autosaveSession_, unique, suffix));
}

void MainWindow::autosave() {
    const auto save = [this](const core::model::Document& document, std::uint64_t saved, std::uint64_t& copied,
                         std::filesystem::path& file) {
        if (document.revision() == saved || document.revision() == copied) {
            return false;
        }
        if (file.empty()) {
            file = newCopyFile(kDrawingCopy);
        }
        if (!io::native::saveFile(document, file)) {
            return false;
        }
        copied = document.revision();
        return true;
    };
    keepScreenParts();
    bool any = activeDocTabIndex_ >= 0 && save(drawing(), savedRevision_, autosavedRevision_, autosaveFile_);
    for (int i = 0; i < static_cast<int>(drawings_.size()); ++i) {
        if (i != activeDocTabIndex_) {
            auto& parked = drawings_[static_cast<std::size_t>(i)];
            const auto& document = parked.blockEdit ? parked.blockEdit->drawing : parked.document;
            any = save(document, parked.savedRevision, parked.autosavedRevision, parked.autosaveFile) || any;
        }
    }
    if (any) {
        appendHistory(tl("Automatic copy saved."));
    }
}

void MainWindow::discardAutosave() {
    if (!autosaveFile_.empty()) {
        std::error_code ignored;
        std::filesystem::remove(autosaveFile_, ignored);
        autosaveFile_.clear();
    }
}

std::vector<std::filesystem::path> MainWindow::forsakenCopies() const {
    std::vector<std::filesystem::path> copies;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator{autosaveFolder(), ec}) {
        const auto& file = entry.path();
        const bool own = file == autosaveFile_ || std::ranges::contains(drawings_, file, &ParkedDrawing::autosaveFile);
        if ((file.extension() == ".pongo" || isScriptCopy(file)) && !own && !isInUse(file)) {
            copies.push_back(file);
        }
    }
    return copies;
}

void MainWindow::recoverDrawings() {
    const auto copies = forsakenCopies();
    if (copies.empty()) {
        QMessageBox::information(this, tl("Drawing Recovery"), tl("There are no automatic copies to restore."));
        return;
    }
    const auto answer = QMessageBox::question(
        this, tl("Drawing Recovery"), tl("Restore the drawings and scripts from automatic copies (%1)?").arg(copies.size()),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes
    );
    if (answer == QMessageBox::Yes) {
        restoreCopies(copies);
    }
}

void MainWindow::offerAutosaveRecovery() {
    const auto copies = forsakenCopies();
    if (copies.empty()) {
        return;
    }
    const auto answer = QMessageBox::question(
        this,
        tl("Drawing Recovery"),
        tl(
            "The previous PongoCAD session was not closed normally.\nRestore the drawings and scripts from automatic copies "
            "(%1)?").arg(copies.size()),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::Yes
    );
    if (answer == QMessageBox::Yes) {
        restoreCopies(copies);
        return;
    }
    std::error_code ignored;
    for (const auto& copy : copies) {
        std::filesystem::remove(copy, ignored);
    }
}

void MainWindow::restoreCopies(const std::vector<std::filesystem::path>& copies) {
    std::error_code failed;
    for (const auto& copy : copies) {
        if (!std::filesystem::exists(copy, failed)) {
            continue; // another PongoCAD has just taken it
        }
        if (isScriptCopy(copy)) {
            restoreScript(copy);
            continue;
        }
        auto recovered = io::native::loadFile(copy);
        if (!recovered) {
            QMessageBox::warning(
                this, tl("Drawing Recovery"), QString::fromStdString(recovered.error().message)
            );
            continue;
        }
        const auto missing = loadReferences(*recovered);
        addDrawing(std::move(*recovered), std::nullopt, tl("Recovered%1").arg(++lastRecovered_));
        autosaveFile_ = newCopyFile(kDrawingCopy); // of this window until it is saved or closed
        std::filesystem::rename(copy, autosaveFile_, failed);
        if (failed) {
            autosaveFile_ = copy;
        }
        // Keep it marked as modified: it has never been saved by the user.
        savedRevision_ = document_.revision() + 1;
        updateDocumentTitle();
        appendHistory(tl("Drawing restored from the automatic copy. Save it to keep it."));
        showMissingReferences(missing);
    }
}

void MainWindow::restoreScript(const std::filesystem::path& copy) {
    if (!scriptEditor_->restoreCopy(shown(copy))) {
        return;
    }
    appendHistory(tl("Script restored from the automatic copy: %1. Save it to keep it.").arg(scriptEditor_->name(scriptEditor_->current())));
    if (activeDocTabIndex_ < 0) {
        switchToScript(scriptEditor_->current());
    }
}

} // namespace pongocad::ui
