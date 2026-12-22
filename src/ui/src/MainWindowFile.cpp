// MainWindow: new / open / save, unsaved-changes prompt, recent files and
// autosave. Reading and writing files is in DocumentFile.cpp.

#include <microcad/ui/MainWindow.hpp>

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
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QToolButton>

#include <chrono>
#include <system_error>
#include <utility>

namespace microcad::ui {

namespace {

constexpr auto kAutosaveInterval = std::chrono::minutes{5};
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

    recentFiles_ = RecentFiles{QSettings{}.value(kRecentFilesKey).toStringList()};
    savedRevision_ = drawing().revision();
    autosavedRevision_ = savedRevision_;

    autosaveTimer_ = new QTimer{this};
    autosaveTimer_->setInterval(kAutosaveInterval);
    connect(autosaveTimer_, &QTimer::timeout, this, &MainWindow::autosave);
    autosaveTimer_->start();

    updateDocumentTitle();
}

// ---------------------------------------------------------------------------
// Document state
// ---------------------------------------------------------------------------

bool MainWindow::isDocumentModified() const noexcept {
    return drawing().revision() != savedRevision_ || isBlockEditModified();
}

QString MainWindow::documentDisplayName() const {
    if (filePath_) {
        return toQString(filePath_->filename());
    }
    if (!drawing().name().empty()) {
        return QString::fromStdString(drawing().name());
    }
    return QStringLiteral("Rysunek%1").arg(untitledNumber_);
}

void MainWindow::updateDocumentTitle() {
    QString name = documentDisplayName();
    if (blockEdit_) {
        name += QStringLiteral(" · blok %1").arg(QString::fromStdString(blockEdit_->name));
    }
    const bool modified = isDocumentModified();
    // "[*]" is where Qt shows the modified marker.
    setWindowTitle(QStringLiteral("MicroCAD - %1[*]").arg(name));
    setWindowModified(modified);

    const QString tabName = modified ? name + QLatin1Char('*') : name;
    if (!docTabNames_.isEmpty()) {
        docTabNames_[0] = tabName;
    }
    if (!docTabButtons_.empty()) {
        docTabButtons_.front()->setText(QStringLiteral("  %1  ").arg(tabName));
        docTabButtons_.front()->setToolTip(filePath_ ? toQString(*filePath_) : QStringLiteral("Rysunek niezapisany"));
    }
}

void MainWindow::replaceDocument(core::model::Document document, std::optional<std::filesystem::path> path) {
    blockEdit_.reset();
    if (blockEditBar_) {
        blockEditBar_->hide();
    }
    document_ = std::move(document);
    undoStack_.clear();
    filePath_ = std::move(path);
    savedRevision_ = drawing().revision();
    autosavedRevision_ = savedRevision_;
    if (canvasWidget_) {
        canvasWidget_->setDocumentAndUndoStack(&document_, &undoStack_);
        canvasWidget_->toolSettings().layerIsolation = {};
        refreshPropertiesPanel();
        canvasWidget_->zoomExtents();
    }
    switchToDrawingTab(0);
    layerHistory_.clear();
    onDocumentChanged();
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

void MainWindow::newDrawing() {
    if (!confirmDiscardChanges()) {
        return;
    }
    ++untitledNumber_;
    replaceDocument(core::model::Document{}, std::nullopt);
    discardAutosave();
    appendHistory(QStringLiteral("Utworzono nowy rysunek: %1").arg(documentDisplayName()));
}

void MainWindow::openDrawing() {
    if (!confirmDiscardChanges()) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Otwórz rysunek"), startFolder(), openFilter());
    if (!path.isEmpty()) {
        openDrawingFile(path);
    }
}

bool MainWindow::openDrawingFile(const QString& path) {
    if (!confirmDiscardChanges()) {
        return false;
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
    const QString skipped = loaded->importReport ? describeSkipped(*loaded->importReport) : QString{};
    // Saving over a DXF would drop what MicroCAD could not read, so such a
    // drawing is not tied to its file: the next save asks for a new name.
    const bool keepPath = skipped.isEmpty();
    replaceDocument(std::move(loaded->document), keepPath ? std::optional{toPath(path)} : std::nullopt);
    discardAutosave();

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
    QString selectedFilter = nativeFilter();
    QString suggested = QDir{startFolder()}.filePath(documentDisplayName());
    if (QFileInfo{suggested}.suffix().isEmpty()) {
        suggested += QString::fromUtf8(io::native::kFileExtension.data(), static_cast<qsizetype>(io::native::kFileExtension.size()));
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
    if (!confirmDiscardChanges()) {
        event->ignore();
        return;
    }
    discardAutosave();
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

std::filesystem::path MainWindow::autosavePath() {
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return toPath(QDir{folder}.filePath(QStringLiteral("autosave/autosave.mcad")));
}

void MainWindow::autosave() {
    if (drawing().revision() == savedRevision_ || drawing().revision() == autosavedRevision_) {
        return;
    }
    const auto path = autosavePath();
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (io::native::saveFile(drawing(), path)) {
        autosavedRevision_ = drawing().revision();
        appendHistory(QStringLiteral("Automatyczna kopia zapisana."));
    }
}

void MainWindow::discardAutosave() {
    std::error_code ignored;
    std::filesystem::remove(autosavePath(), ignored);
}

void MainWindow::offerAutosaveRecovery() {
    const auto path = autosavePath();
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return;
    }
    const auto answer = QMessageBox::question(
        this,
        QStringLiteral("Odzyskiwanie rysunku"),
        QStringLiteral("Poprzednia sesja MicroCAD nie została zamknięta normalnie.\n"
                       "Przywrócić rysunek z automatycznej kopii?"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::Yes
    );
    if (answer != QMessageBox::Yes) {
        discardAutosave();
        return;
    }
    auto recovered = io::native::loadFile(path);
    if (!recovered) {
        QMessageBox::warning(this, QStringLiteral("Odzyskiwanie rysunku"), QString::fromStdString(recovered.error().message));
        return;
    }
    replaceDocument(std::move(*recovered), std::nullopt);
    // Keep it marked as modified: it has never been saved by the user.
    savedRevision_ = document_.revision() + 1;
    updateDocumentTitle();
    appendHistory(QStringLiteral("Przywrócono rysunek z automatycznej kopii. Zapisz go, aby go zachować."));
}

} // namespace microcad::ui
