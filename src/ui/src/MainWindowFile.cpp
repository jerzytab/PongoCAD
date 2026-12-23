// MainWindow: new / open / save, unsaved-changes prompt, recent files and
// autosave. Reading and writing files is in DocumentFile.cpp.

#include <microcad/ui/MainWindow.hpp>

#include <microcad/core/model/References.hpp>

#include <microcad/io/dxf/ReferencePath.hpp>
#include <microcad/io/native/NativeSerializer.hpp>
#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/DocumentFile.hpp>

#include "MainWindowShared.hpp"

#include <QCloseEvent>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QLayout>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QToolButton>
#include <QUuid>

#include <chrono>
#include <system_error>
#include <utility>

namespace microcad::ui {

namespace {

const QString kRecentFilesKey = QStringLiteral("files/recent");
const QString kLastFolderKey = QStringLiteral("files/lastFolder");

QString openFilter() {
    return QStringLiteral("Rysunki (*.mcad *.dxf);;Rysunek MicroCAD (*.mcad);;DXF AutoCAD (*.dxf)");
}

QString nativeFilter() {
    return QStringLiteral("Rysunek MicroCAD (*.mcad)");
}

QString dxfFilter() {
    return QStringLiteral("DXF AutoCAD 2007 (*.dxf)");
}

void rememberFolder(const QString& filePath) {
    QSettings{}.setValue(kLastFolderKey, QFileInfo{filePath}.absolutePath());
}

} // namespace

QString startFolder() {
    const QString last = QSettings{}.value(kLastFolderKey).toString();
    if (!last.isEmpty() && QDir{last}.exists()) {
        return last;
    }
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
}


void MainWindow::registerFileCommands() {
    const auto on = [this](std::string_view name, std::function<void()> handler) {
        commandHandlers_.insert_or_assign(std::string{name}, std::move(handler));
    };
    on("NOWY", [this] { newDrawing(); });
    on("OTWÓRZ", [this] { openDrawing(); });
    on("ZAPISZ", [this] { (void)saveDrawing(); });
    on("ZAPISZJAKO", [this] { (void)saveDrawingAs(); });
    on("ZAMKNIJ", [this] { isSettingsShown() ? closeSettings() : void(closeDrawing(activeDocTabIndex_)); });
    on("ZAMKNIJWSZYSTKO", [this] { closeDrawingsExcept(-1); });

    recentFiles_ = RecentFiles{QSettings{}.value(kRecentFilesKey).toStringList()};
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
    if (activeDocTabIndex_ < 0) {
        setWindowTitle(QStringLiteral("MicroCAD"));
        setWindowModified(false);
        refreshDrawingTabs();
        return;
    }
    QString name = documentDisplayName();
    if (blockEdit_) {
        name += QStringLiteral(" · blok %1").arg(QString::fromStdString(blockEdit_->name));
    }
    // "[*]" is where Qt shows the modified marker.
    setWindowTitle(QStringLiteral("MicroCAD - %1[*]").arg(name));
    setWindowModified(isDocumentModified());
    refreshDrawingTabs();
}

void MainWindow::replaceDocument(
    core::model::Document document, std::optional<std::filesystem::path> path, const QString& name
) {
    blockEdit_.reset();
    showBlockEditBar();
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
        canvasWidget_->setDocumentAndUndoStack(&document_, &undoStack_);
        canvasWidget_->toolSettings().layerIsolation = {};
        canvasWidget_->toolSettings().insertBlock.clear();
        refreshPropertiesPanel();
        canvasWidget_->zoomExtents();
    }
    layerHistory_.clear();
    onDocumentChanged();
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

void MainWindow::newDrawing() {
    addDrawing(core::model::Document{}, std::nullopt, QStringLiteral("Rysunek%1").arg(++lastUntitled_));
    appendHistory(QStringLiteral("Utworzono nowy rysunek: %1").arg(documentDisplayName()));
}

void MainWindow::openDrawing() {
    const QStringList paths =
        QFileDialog::getOpenFileNames(this, QStringLiteral("Otwórz rysunek"), startFolder(), openFilter());
    for (const QString& path : paths) {
        openDrawingFile(path);
    }
}

bool MainWindow::openDrawingFile(const QString& path) {
    if (const int open = findOpenDrawing(toPath(path)); open >= 0) {
        switchToDrawingTab(open);
        appendHistory(QStringLiteral("Ten rysunek jest już otwarty: %1").arg(QDir::toNativeSeparators(path)));
        return true;
    }
    auto loaded = loadDrawing(toPath(path));
    if (!loaded) {
        QMessageBox::warning(
            this,
            QStringLiteral("Nie można otworzyć rysunku"),
            QStringLiteral("%1\n\n%2").arg(QDir::toNativeSeparators(path), loaded.error())
        );
        forgetRecentFile(path);
        return false;
    }

    rememberFolder(path);
    rememberRecentFile(path);
    const QStringList missing = loaded->missingReferences;
    const QString skipped = loaded->importReport ? describeSkipped(*loaded->importReport) : QString{};
    // Saving over a DXF would drop what MicroCAD could not read, so such a
    // drawing is not tied to its file: the next save asks for a new name.
    const bool keepPath = skipped.isEmpty();
    addDrawing(
        std::move(loaded->document), keepPath ? std::optional{toPath(path)} : std::nullopt, QFileInfo{path}.completeBaseName()
    );

    appendHistory(QStringLiteral("Otwarto: %1 (%2 obiektów)")
                      .arg(QDir::toNativeSeparators(path))
                      .arg(document_.entityCount()));
    if (!skipped.isEmpty()) {
        appendHistory(skipped);
        QMessageBox::information(
            this,
            QStringLiteral("Import DXF"),
            QStringLiteral("%1.\n\nAby nie stracić tych obiektów w oryginalnym pliku, "
                           "rysunek zostanie zapisany pod nową nazwą.")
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

bool MainWindow::saveDrawingAs() {
    canvasWidget_->finishTextEditing();
    if (!applyBlockEdit()) { // the file holds the drawing with the block as it is now
        return false;
    }
    QString selectedFilter = program_.saveAsDxf && !filePath_ ? dxfFilter() : nativeFilter();
    QString suggested = QDir{startFolder()}.filePath(documentDisplayName());
    if (QFileInfo{suggested}.suffix().isEmpty()) {
        suggested += selectedFilter == dxfFilter()
            ? QStringLiteral(".dxf")
            : QString::fromUtf8(io::native::kFileExtension.data(), static_cast<qsizetype>(io::native::kFileExtension.size()));
    }
    QString path = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("Zapisz rysunek jako"),
        suggested,
        nativeFilter() + QStringLiteral(";;") + dxfFilter(),
        &selectedFilter
    );
    if (path.isEmpty()) {
        return false;
    }
    if (!formatForPath(toPath(path))) {
        path += selectedFilter == dxfFilter() ? QStringLiteral(".dxf") : QStringLiteral(".mcad");
    }
    return saveDrawingTo(toPath(path));
}

bool MainWindow::saveDrawingTo(const std::filesystem::path& path) {
    if (const int open = findOpenDrawing(path); open >= 0 && open != activeDocTabIndex_) {
        QMessageBox::warning(
            this, QStringLiteral("Nie można zapisać rysunku"),
            QStringLiteral("%1\n\nTen plik jest otwarty w innej zakładce.").arg(QDir::toNativeSeparators(toQString(path)))
        );
        return false;
    }
    if (canvasWidget_) {
        canvasWidget_->leaveSheetView();
    }
    if (auto saved = ui::saveDrawing(drawing(), path); !saved) {
        QMessageBox::warning(
            this,
            QStringLiteral("Nie można zapisać rysunku"),
            QStringLiteral("%1\n\n%2").arg(QDir::toNativeSeparators(toQString(path)), saved.error())
        );
        return false;
    }
    filePath_ = path;
    savedRevision_ = drawing().revision();
    autosavedRevision_ = savedRevision_;
    const QString pathText = toQString(path);
    rememberFolder(pathText);
    rememberRecentFile(pathText);
    discardAutosave();
    updateDocumentTitle();
    appendHistory(QStringLiteral("Zapisano: %1").arg(QDir::toNativeSeparators(pathText)));
    if (formatForPath(path) == FileFormat::Dxf && std::ranges::any_of(drawing().blocks(), [](const auto& block) {
            return core::model::isReference(*block) && !io::dxf::isDwg(toPath(QString::fromStdString(block->traits.file)));
        })) {
        appendHistory(QStringLiteral("W pliku DXF podkłady .mcad i .dxf są zapisane na stałe jako bloki, bez powiązania z plikami."));
    }
    if (formatForPath(path) == FileFormat::Dxf && drawing().project() != core::model::ProjectSettings{}) {
        appendHistory(QStringLiteral("Plik DXF nie zachowuje właściwości projektu, np. koloru tła. Zachowuje je plik .mcad."));
    }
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
    box.setWindowTitle(QStringLiteral("MicroCAD"));
    box.setText(QStringLiteral("Zapisać zmiany w rysunku %1?").arg(documentDisplayName()));
    auto* save = box.addButton(QStringLiteral("Zapisz"), QMessageBox::AcceptRole);
    auto* discard = box.addButton(QStringLiteral("Nie zapisuj"), QMessageBox::DestructiveRole);
    box.addButton(QStringLiteral("Anuluj"), QMessageBox::RejectRole);
    box.setDefaultButton(save);
    box.exec();

    if (box.clickedButton() == save) {
        return saveDrawing();
    }
    return box.clickedButton() == discard;
}

void MainWindow::closeEvent(QCloseEvent* event) {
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
    discardAutosave();
    for (const auto& parked : drawings_) {
        std::error_code ignored;
        std::filesystem::remove(parked.autosaveFile, ignored);
    }
    event->accept();
}

// ---------------------------------------------------------------------------
// Recent files
// ---------------------------------------------------------------------------

void MainWindow::rememberRecentFile(const QString& path) {
    recentFiles_.add(QDir::cleanPath(path));
    refreshStartPage();
    QSettings{}.setValue(kRecentFilesKey, recentFiles_.paths());
}

void MainWindow::forgetRecentFile(const QString& path) {
    recentFiles_.remove(path);
    QSettings{}.setValue(kRecentFilesKey, recentFiles_.paths());
    refreshStartPage();
}

void MainWindow::populateRecentFilesMenu(QMenu* menu) {
    menu->clear();
    if (recentFiles_.paths().isEmpty()) {
        menu->addAction(QStringLiteral("(brak ostatnich rysunków)"))->setEnabled(false);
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
    connect(menu->addAction(QStringLiteral("Wyczyść listę")), &QAction::triggered, this, [this] {
        recentFiles_ = RecentFiles{};
        QSettings{}.setValue(kRecentFilesKey, QStringList{});
        refreshStartPage();
    });
}

// ---------------------------------------------------------------------------
// Autosave: a copy in the app data folder, removed after a normal save or
// close, offered for recovery when it is still there at the next start.
// ---------------------------------------------------------------------------

std::filesystem::path MainWindow::autosaveFolder() {
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return toPath(QDir{folder}.filePath(QStringLiteral("autosave")));
}

void MainWindow::autosave() {
    std::error_code ec;
    std::filesystem::create_directories(autosaveFolder(), ec);
    const auto save = [](const core::model::Document& document, std::uint64_t saved, std::uint64_t& copied,
                         std::filesystem::path& file) {
        if (document.revision() == saved || document.revision() == copied) {
            return false;
        }
        if (file.empty()) { // also apart from those of another MicroCAD
            file = autosaveFolder() / toPath(QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".mcad"));
        }
        if (!io::native::saveFile(document, file)) {
            return false;
        }
        copied = document.revision();
        return true;
    };
    bool any = activeDocTabIndex_ >= 0 && save(drawing(), savedRevision_, autosavedRevision_, autosaveFile_);
    for (int i = 0; i < static_cast<int>(drawings_.size()); ++i) {
        if (i != activeDocTabIndex_) {
            auto& parked = drawings_[static_cast<std::size_t>(i)];
            const auto& document = parked.blockEdit ? parked.blockEdit->drawing : parked.document;
            any = save(document, parked.savedRevision, parked.autosavedRevision, parked.autosaveFile) || any;
        }
    }
    if (any) {
        appendHistory(QStringLiteral("Automatyczna kopia zapisana."));
    }
}

void MainWindow::discardAutosave() {
    if (!autosaveFile_.empty()) {
        std::error_code ignored;
        std::filesystem::remove(autosaveFile_, ignored);
        autosaveFile_.clear();
    }
}

void MainWindow::offerAutosaveRecovery() {
    std::vector<std::filesystem::path> copies;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator{autosaveFolder(), ec}) {
        if (entry.path().extension() == ".mcad") {
            copies.push_back(entry.path());
        }
    }
    if (copies.empty()) {
        return;
    }
    const auto answer = QMessageBox::question(
        this,
        QStringLiteral("Odzyskiwanie rysunków"),
        QStringLiteral("Poprzednia sesja MicroCAD nie została zamknięta normalnie.\n"
                       "Przywrócić rysunki z automatycznych kopii (%1)?").arg(copies.size()),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::Yes
    );
    for (const auto& copy : copies) {
        if (answer != QMessageBox::Yes) {
            std::filesystem::remove(copy, ec);
            continue;
        }
        auto recovered = io::native::loadFile(copy);
        if (!recovered) {
            QMessageBox::warning(
                this, QStringLiteral("Odzyskiwanie rysunków"), QString::fromStdString(recovered.error().message)
            );
            continue;
        }
        const auto missing = loadReferences(*recovered);
        addDrawing(std::move(*recovered), std::nullopt, QStringLiteral("Odzyskany%1").arg(++lastRecovered_));
        autosaveFile_ = copy; // until it is saved or closed
        // Keep it marked as modified: it has never been saved by the user.
        savedRevision_ = document_.revision() + 1;
        updateDocumentTitle();
        appendHistory(QStringLiteral("Przywrócono rysunek z automatycznej kopii. Zapisz go, aby go zachować."));
        showMissingReferences(missing);
    }
}

} // namespace microcad::ui
