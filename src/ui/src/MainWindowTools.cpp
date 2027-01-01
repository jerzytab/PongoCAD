// The Tools menu and data extraction.

#include <pongocad/ui/MainWindow.hpp>

#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DataExtractionDialog.hpp>

#include <QDir>
#include <QFileDialog>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSaveFile>

#include <memory>

namespace pongocad::ui {

void MainWindow::registerToolsCommands() {
    commandHandlers_.insert_or_assign("DATAEXTRACTION", [this] { extractDrawingData(); });
}

void MainWindow::extractDrawingData() {
    DataExtractionDialog dialog{document_, canvasWidget_->selectedEntityIds(), this};
    const int result = dialog.exec();
    if (result == DataExtractionDialog::kSaveFile) {
        saveList(dialog.csv());
    } else if (result == QDialog::Accepted) {
        auto& settings = canvasWidget_->toolSettings();
        settings.table = std::make_shared<const core::geometry::Table>(dialog.table(settings.textHeight));
        canvasWidget_->startDrawTool(ActiveDrawTool::Table);
    }
}

void MainWindow::saveList(const std::string& csv) {
    const QString path = QFileDialog::getSaveFileName(
        this, tl("Save List"), QDir{startFolder()}.filePath(tl("List") + QStringLiteral(".csv")), tl("CSV files (*.csv)")
    );
    if (path.isEmpty()) {
        return;
    }
    QSaveFile file{path};
    if (!file.open(QIODevice::WriteOnly) || file.write(QByteArray::fromStdString(csv)) < 0 || !file.commit()) {
        QMessageBox::warning(this, tl("Save List"), tl("The file could not be saved: %1").arg(file.errorString()));
        return;
    }
    appendHistory(tl("DATAEXTRACTION Saved: %1").arg(QDir::toNativeSeparators(path)));
}

QMenu* MainWindow::addToolsMenu(QMenuBar* bar) {
    auto* menu = bar->addMenu(tl("&Tools"));
    auto* palettes = menu->addMenu(tl("&Palettes"));
    addMenuItem(palettes, tl("&Properties"), QStringLiteral("PROPERTIES"), CadIconId::PropertiesPalette);
    addMenuItem(palettes, tl("&Library"), QStringLiteral("LIBRARY"), CadIconId::Library);
    addMenuItem(palettes, tl("Quick&Calc"), QStringLiteral("QUICKCALC"), CadIconId::Calculator);
    addMenuItem(palettes, tl("&History"), QStringLiteral("HISTORY"), CadIconId::History);
    addMenuItem(palettes, QStringLiteral("Co&mmit"), QStringLiteral("COMMIT"), CadIconId::Commit);
    addMenuItem(palettes, tl("&Map"), QStringLiteral("MAP"), CadIconId::MapLayers);
    addMenuItem(palettes, tl("&AI Chat"), QStringLiteral("AICHAT"), CadIconId::Chat);
    addMenuItem(palettes, tl("L&ayers"), QStringLiteral("LAYER"), CadIconId::LayerManager);
    addMenuItem(palettes, tl("&Command Line"), QStringLiteral("COMMANDLINE"), CadIconId::CommandLineIcon);
    addGitMenu(menu);
    menu->addSeparator();
    addMenuItem(menu, tl("&Quick Select..."), QStringLiteral("QSELECT"), CadIconId::QuickSelect);
    addMenuItem(menu, tl("&Filter Objects..."), QStringLiteral("FILTER"), CadIconId::QuickSelect);
    addMenuItem(menu, tl("Select &Touching Objects"), QStringLiteral("FS"), CadIconId::QuickSelect);
    auto* sight = menu->addMenu(tl("&Objects in Sight"));
    addMenuItem(sight, tl("&Hide Objects"), QStringLiteral("HIDEOBJECTS"), CadIconId::StatusIsolateObjects);
    addMenuItem(sight, tl("&Isolate Objects"), QStringLiteral("ISOLATEOBJECTS"), CadIconId::StatusIsolateObjects);
    addMenuItem(sight, tl("&Show Hidden Objects"), QStringLiteral("UNISOLATEOBJECTS"), CadIconId::StatusIsolateObjects);
    addDrawOrderActions(menu->addMenu(tl("D&raw Order")));
    addMenuItem(menu, tl("&Group"), QStringLiteral("GROUP"), CadIconId::Group);
    addMenuItem(menu, tl("U&ngroup"), QStringLiteral("UNGROUP"), CadIconId::Ungroup);
    addMenuItem(menu, tl("&Groups..."), QStringLiteral("CLASSICGROUP"), CadIconId::Group);
    addMenuItem(menu, tl("Select &Whole Groups On/Off"), QStringLiteral("PICKSTYLE"));
    auto* inquiry = menu->addMenu(tl("In&quiry"));
    addMenuItem(inquiry, tl("&Measure Geometry"), QStringLiteral("MEASUREGEOM"), CadIconId::DimAligned);
    inquiry->addSeparator();
    addMenuItem(inquiry, tl("&Distance"), QStringLiteral("DIST"), CadIconId::DimAligned);
    addMenuItem(inquiry, tl("&Radius"), QStringLiteral("MEASURERADIUS"), CadIconId::DimRadius);
    addMenuItem(inquiry, tl("&Angle"), QStringLiteral("MEASUREANGLE"), CadIconId::DimAngular);
    addMenuItem(inquiry, tl("Ar&ea"), QStringLiteral("AREA"), CadIconId::DrawBoundary);
    addMenuItem(inquiry, tl("&ID Point"), QStringLiteral("ID"), CadIconId::DrawPoint);
    addMenuItem(inquiry, tl("&List"), QStringLiteral("LIST"), CadIconId::QuickSelect);
    menu->addSeparator();
    addMenuItem(menu, tl("Data E&xtraction..."), QStringLiteral("DATAEXTRACTION"), CadIconId::DataExtraction);
    addMenuItem(menu, tl("Update Fiel&ds"), QStringLiteral("UPDATEFIELD"), CadIconId::UpdateFields);
    addMenuItem(menu, tl("&Block Editor"), QStringLiteral("BEDIT"), CadIconId::BlockEditor);
    menu->addSeparator();
    addMenuItem(menu, tl("Run Sc&ript..."), QStringLiteral("SCRIPT"), CadIconId::ScriptRun);
    addMenuItem(menu, tl("Script &Editor"), QStringLiteral("SCRIPTEDITOR"), CadIconId::ScriptEditor);
    addMenuItem(menu, tl("&Macros..."), QStringLiteral("MACRO"), CadIconId::Macro);
    menu->addSeparator();
    fillUcsMenu(menu->addMenu(tl("New &UCS")), false);
    addMenuItem(menu, tl("N&amed UCS..."), QStringLiteral("UCSMAN"), CadIconId::NamedUcs);
    menu->addSeparator();
    addMenuItem(menu, tl("Object Snap Settings..."), QStringLiteral("OSNAP"), CadIconId::StatusOSnap);
    addMenuItem(menu, tl("&Options..."), QStringLiteral("OPTIONS"), CadIconId::OptionsCheck);
    return menu;
}

} // namespace pongocad::ui
