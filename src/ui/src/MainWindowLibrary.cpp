// Packages of symbols and scripts: the library panel, installing and making.

#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/DocumentFile.hpp>
#include <microcad/ui/LibraryPanel.hpp>
#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/MakePackageDialog.hpp>
#include <microcad/ui/MarketClient.hpp>
#include <microcad/ui/MarketplaceDialog.hpp>

#include <microcad/core/commands/Paste.hpp>
#include <microcad/core/commands/Signs.hpp>

#include "MainWindowShared.hpp"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>

#include <array>
#include <utility>

namespace microcad::ui {

namespace package = io::package;

namespace {

const QString kMapScaleKey = QStringLiteral("library/mapScale");
const QString kUnitKey = QStringLiteral("library/unitMillimetres");
const QString kFilter = QStringLiteral("Paczki MicroCAD-a (*.mcpack)");

} // namespace

void MainWindow::setupLibrary() {
    library_ = std::make_unique<package::PackageLibrary>(
        toPath(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/packages"))
    );
    libraryPanel_ = new LibraryPanel{this};
    addDockWidget(Qt::RightDockWidgetArea, libraryPanel_);
    libraryPanel_->hide();
    libraryPanel_->setMapScale(QSettings{}.value(kMapScaleKey, 500).toInt());
    libraryPanel_->setUnitMillimetres(QSettings{}.value(kUnitKey, 1000.0).toDouble());
    connect(libraryPanel_, &LibraryPanel::placementChanged, this, [this] {
        QSettings{}.setValue(kMapScaleKey, libraryPanel_->mapScale());
        QSettings{}.setValue(kUnitKey, libraryPanel_->unitMillimetres());
    });
    connect(libraryPanel_, &LibraryPanel::symbolChosen, this, [this](const auto& from, qulonglong symbol) {
        insertSymbol(*from, core::model::EntityId{symbol});
    });
    connect(libraryPanel_, &LibraryPanel::addClicked, this, [this] {
        addPackages(QFileDialog::getOpenFileNames(this, QStringLiteral("Dodaj paczkę"), startFolder(), kFilter));
    });
    connect(libraryPanel_, &LibraryPanel::marketClicked, this, &MainWindow::openMarketplace);
    connect(libraryPanel_, &LibraryPanel::removeClicked, this, [this](const auto& chosen) {
        QMessageBox box{
            QMessageBox::Question, QStringLiteral("Biblioteka"),
            QStringLiteral("Usunąć paczkę „%1” z biblioteki?").arg(QString::fromStdString(chosen->name)), QMessageBox::NoButton, this
        };
        box.setInformativeText(QStringLiteral(
            "Symbole wstawione do rysunków zostaną. Zainstalowane skrypty z paczki też zostaną w folderze skryptów."
        ));
        const auto* remove = box.addButton(QStringLiteral("Usuń"), QMessageBox::DestructiveRole);
        box.setDefaultButton(box.addButton(QStringLiteral("Anuluj"), QMessageBox::RejectRole));
        box.exec();
        if (box.clickedButton() != remove) {
            return;
        }
        if (const auto removed = library_->remove(chosen->id); !removed) {
            QMessageBox::warning(this, QStringLiteral("Biblioteka"), QString::fromStdString(removed.error().message));
        }
        refreshLibrary();
    });
}

void MainWindow::toggleLibrary() {
    if (libraryPanel_->isHidden()) {
        showLibrary();
    } else {
        libraryPanel_->hide();
    }
}

void MainWindow::loadLibrary() {
    if (std::exchange(libraryLoaded_, true)) {
        return;
    }
    for (const auto& trouble : library_->load()) {
        appendHistory(QStringLiteral("BIBLIOTEKA %1").arg(QString::fromStdString(trouble)));
    }
    refreshLibrary();
}

void MainWindow::showLibrary() {
    loadLibrary();
    const bool first = !std::exchange(libraryWasShown_, true);
    libraryPanel_->show();
    libraryPanel_->raise();
    if (first) {
        resizeDocks({libraryPanel_}, {300}, Qt::Horizontal); // else as wide as its longest text
    }
}

void MainWindow::refreshLibrary() {
    libraryPanel_->showPackages(library_->packages(), [this](const auto& drawing, const auto& symbol, const QSize& size) {
        return canvasWidget_->symbolPreview(drawing, symbol, size, devicePixelRatioF());
    });
}

void MainWindow::addPackages(const QStringList& paths) {
    QStringList added;
    std::string last;
    for (const QString& path : paths) {
        auto loaded = package::loadFile(toPath(path));
        const auto refuse = [&](const package::PackageError& error) {
            QMessageBox::warning(
                this, QStringLiteral("Biblioteka"),
                QStringLiteral("%1: %2").arg(QFileInfo{path}.fileName(), QString::fromStdString(error.message))
            );
        };
        if (!loaded) {
            refuse(loaded.error());
            continue;
        }
        const auto id = loaded->id;
        const auto installed = installPackage(std::move(*loaded));
        if (!installed) {
            refuse(installed.error());
            continue;
        }
        last = id;
        added.append(*installed);
    }
    showAdded(std::move(added), last);
}

std::expected<QString, package::PackageError> MainWindow::installPackage(package::Package package) {
    loadLibrary();
    const auto id = package.id;
    const auto before = library_->find(id);
    const QString name = QString::fromStdString(package.name);
    const QString version = QString::fromStdString(package.version);
    if (const auto installed = library_->install(std::move(package)); !installed) {
        return std::unexpected{installed.error()};
    }
    QStringList scripts;
    for (const auto& file : library_->scriptFiles(id)) {
        scripts.append(toQString(file));
    }
    if (!scripts.isEmpty()) {
        loadScripts(scripts, QStringLiteral("Skrypt pochodzi z paczki „%1”.").arg(name));
    }
    return before
        ? QStringLiteral("Paczka „%1”: wersja %2 zastąpiła %3.").arg(name, version, QString::fromStdString(before->version))
        : QStringLiteral("Dodano paczkę „%1” %2.").arg(name, version);
}

void MainWindow::showAdded(QStringList added, const std::string& last) {
    if (added.isEmpty()) {
        return;
    }
    refreshLibrary();
    libraryPanel_->choosePackage(last);
    for (const QString& line : added) {
        appendHistory(QStringLiteral("BIBLIOTEKA %1").arg(line));
    }
    if (activeDocTabIndex_ >= 0) {
        showLibrary();
    } else {
        libraryShown_ = true; // with the next drawing; the start page has no panels
        added.append(QStringLiteral("Symbole znajdziesz w panelu Biblioteka po otwarciu rysunku."));
        QMessageBox::information(this, QStringLiteral("Biblioteka"), added.join(u'\n'));
    }
}

void MainWindow::openMarketplace() {
    loadLibrary();
    QStringList added;
    std::string last;
    MarketplaceDialog dialog{
        MarketClient::address(), [this](const std::string& id) { return library_->find(id); },
        [&](package::Package package) -> std::expected<void, package::PackageError> {
            const auto id = package.id;
            const auto installed = installPackage(std::move(package));
            if (!installed) {
                return std::unexpected{installed.error()};
            }
            last = id;
            added.append(*installed);
            return {};
        },
        this
    };
    dialog.exec();
    showAdded(std::move(added), last);
}

void MainWindow::insertSymbol(const package::Package& from, core::model::EntityId symbol) {
    if (activeDocTabIndex_ < 0) {
        return;
    }
    canvasWidget_->cancelActiveTool();
    auto& settings = canvasWidget_->toolSettings();
    const bool onSheet = document_.currentSpace() != core::model::SpaceId::model();
    settings.insertSource = tools::InsertSource{
        std::make_shared<const core::model::Document>(core::commands::copyOfObjects(from.drawing, std::array{symbol})),
        package::symbolScale(from, document_.units(), {
            .mapScale = libraryPanel_->mapScale(),
            .unitMillimetres = libraryPanel_->unitMillimetres(),
            .onSheet = onSheet,
        }),
        !from.mapSigns ? 0.0 : onSheet ? libraryPanel_->mapScale() : libraryPanel_->unitMillimetres(),
    };
    settings.insertScaleX = settings.insertScaleY = 1.0;
    settings.insertRotation = 0.0;
    const auto drawn = core::commands::signBlock(*settings.insertSource->drawing);
    canvasWidget_->startDrawTool([&] {
        switch (drawn ? drawn->traits.sign : core::model::SignKind::Symbol) {
            case core::model::SignKind::Symbol: return ActiveDrawTool::InsertBlock;
            case core::model::SignKind::Slope: return ActiveDrawTool::Slope;
            case core::model::SignKind::Opening: return ActiveDrawTool::Opening;
            default: return ActiveDrawTool::DrawSign;
        }
    }());
    giveKeyboardToDrawing();
}

void MainWindow::makePackage() {
    if (blockEdit_) {
        appendHistory(QStringLiteral("PACZKA Najpierw zamknij edytor bloku."));
        return;
    }
    canvasWidget_->cancelActiveTool();
    MakePackageDialog dialog{
        document_,
        [this](const core::model::BlockPtr& block, const QSize& size) {
            return canvasWidget_->blockPreview(block, size, devicePixelRatioF());
        },
        this
    };
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto made = dialog.package();
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Zapisz paczkę"), QDir{startFolder()}.filePath(QString::fromStdString(made.id) + QStringLiteral(".mcpack")),
        kFilter
    );
    if (path.isEmpty()) {
        return;
    }
    if (const auto saved = package::saveFile(made, toPath(path)); !saved) {
        QMessageBox::warning(this, QStringLiteral("Paczka"), QString::fromStdString(saved.error().message));
        return;
    }
    appendHistory(QStringLiteral("PACZKA Zapisano: %1").arg(QDir::toNativeSeparators(path)));
    if (dialog.installs()) {
        addPackages({path});
    }
}

} // namespace microcad::ui
