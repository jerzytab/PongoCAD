// What stands in the menu under the logo.

#include <pongocad/ui/MainWindow.hpp>

#include <pongocad/tools/CommandHelp.hpp>

#include "ApplicationMenu.hpp"
#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <QRegularExpression>
#include <QToolButton>

namespace pongocad::ui {

QString plainAbout(std::string_view command) {
    const auto* help = tools::findHelp(command);
    if (help == nullptr) {
        return {};
    }
    QString text = tl(help->about);
    static const QRegularExpression kName{QStringLiteral("\\{(-?[A-Z]+)\\}")};
    for (auto found = kName.match(text); found.hasMatch(); found = kName.match(text)) {
        text.replace(found.capturedStart(), found.capturedLength(), shownCommand(found.captured(1)));
    }
    return text;
}

void MainWindow::showApplicationMenu() {
    using Menu = ApplicationMenu;
    const auto command = [this](const char* name) -> std::function<void()> {
        const QString text = QString::fromLatin1(name);
        if (!isCommandAvailable(text) || !isCommandUsable(text)) {
            return {};
        }
        return [this, text] { recordCommand(text); };
    };
    const bool hasDrawing = activeDocTabIndex_ >= 0;
    const auto saveAs = [&](FileFormat format) -> std::function<void()> {
        return hasDrawing ? std::function<void()>{[this, format] { (void)saveDrawingAs(format); }} : nullptr;
    };

    Menu::Contents contents;
    contents.rows = {
        {CadIconId::NewFile, tl("New"), command("NEW"), {
            .heading = tl("Create a New Drawing"),
            .options = {{CadIconId::FileDrawing, tl("Blank Drawing"), tl("Starts an empty drawing in a new tab."), command("NEW")}},
        }},
        {CadIconId::OpenFile, tl("Open"), command("OPEN"), {
            .heading = tl("Open a File"),
            .options = {{CadIconId::FileDrawing, tl("Saved Drawing"), tl("Opens PongoCAD (.pongo), DXF and DWG drawings, each in its own tab."), command("OPEN")}},
        }},
        {CadIconId::SaveFile, tl("Save"), command("QSAVE")},
        {CadIconId::SaveAsFile, tl("Save As"), command("SAVEAS"), {
            .heading = tl("Save the Drawing Under Another Name"),
            .options = {
                {CadIconId::FileDrawing, tl("PongoCAD Drawing"), tl("Saves everything the drawing has in a .pongo file."), saveAs(FileFormat::Native)},
                {CadIconId::FileDxf, tl("DXF Drawing"), tl("Saves the drawing in a DXF file and goes on working in that file."), saveAs(FileFormat::Dxf)},
                {CadIconId::FileDrawing, tl("DWG Drawing"), tl("Saves the drawing in a DWG file of AutoCAD 2004 and goes on working in that file."), saveAs(FileFormat::Dwg)},
                {CadIconId::FileVersion, tl("Version"), tl("Keeps the drawing as it is now, with a description, to compare or restore it later."), command("SAVEVERSION")},
            },
        }},
        {CadIconId::FileImport, tl("Import"), {}, {
            .heading = tl("Import Into the Current Drawing"),
            .options = {
                {CadIconId::FileDxf, tl("Objects of a Drawing"), tl("Adds the objects of a DXF, DWG or .pongo file to the current drawing."), command("IMPORT")},
                {CadIconId::ExternalRefs, tl("Drawing as an Underlay"), tl("Attaches another drawing by a link: it follows the changes of its file."), command("XATTACH")},
                {CadIconId::RasterImage, tl("Image"), tl("Puts a picture, a scan or an aerial photo under the drawing."), command("IMAGEATTACH")},
                {CadIconId::PdfUnderlay, tl("PDF"), tl("Puts a page of a PDF file under the drawing."), command("PDFATTACH")},
            },
        }},
        {CadIconId::FileExport, tl("Export"), {}, {
            .heading = tl("Export to Another Format"),
            .options = {
                {CadIconId::FilePdf, QStringLiteral("PDF"), tl("Saves the model or the current layout as a PDF file, with a preview."), command("EXPORTPDF")},
                {CadIconId::FileDxf, QStringLiteral("DXF"), tl("Saves a copy for AutoCAD and other programs. The current drawing stays in its own file."), command("EXPORTDXF")},
                {CadIconId::FileDrawing, QStringLiteral("DWG"), tl("Saves a copy as DWG of AutoCAD 2004 and checks what it holds. The current drawing stays in its own file."), command("EXPORTDWG")},
            },
        }},
        {CadIconId::Publish, tl("Publish"), {}, {
            .heading = tl("Share the Drawing"),
            .options = {
                {CadIconId::FileSheets, tl("All Layouts in One PDF"),
                 !hasDrawing || !drawing().layouts().empty() ? tl("Saves every layout as a page of one PDF file.")
                                                              : tl("This drawing has no layouts yet. Add one with + beside the Model tab."),
                 hasDrawing && !drawing().layouts().empty() ? command("PUBLISH") : nullptr},
                {CadIconId::ETransmit, tl("Pack to Send"), tl("Packs the drawing with its attached files into one .zip."), command("ETRANSMIT")},
                {CadIconId::Package, tl("Package"), tl("Packs blocks of the drawing and scripts into a file for the library or the Marketplace."), command("PACKAGE")},
            },
        }, true},
        {CadIconId::PlotPrint, tl("Plot"), command("PRINT"), {
            .heading = tl("Print the Drawing"),
            .options = {
                {CadIconId::PlotPrint, tl("Plot"), tl("Prints the model or the current layout, with a preview."), command("PRINT")},
                {CadIconId::PageSetup, tl("Page Setup"),
                 !hasDrawing || currentLayout() != nullptr ? tl("Sets the paper, its orientation and the margins of the current layout.")
                                                           : tl("Works on a layout: open its tab first."),
                 hasDrawing && (currentLayout() != nullptr || !selectedLayouts_.empty()) ? command("PAGESETUP") : nullptr},
            },
        }},
        {CadIconId::DrawingProps, tl("Drawing Utilities"), {}, {
            .heading = tl("Tools for the Drawing"),
            .options = {
                {CadIconId::DrawingProps, tl("Drawing Properties"), tl("Background color and other settings kept in the drawing."), command("DWGPROPS")},
                {CadIconId::UnitsIcon, tl("Units"), tl("Sets how lengths and angles are written and how precisely."), command("UNITS")},
                {CadIconId::ExternalRefs, tl("External References"), tl("Lists attached drawings and images. Reloads them and finds moved files."), command("EXTERNALREFERENCES")},
                {CadIconId::FileAudit, tl("Audit"), tl("Finds gaps, doubles and other faults, and repairs them."), command("AUDIT")},
                {CadIconId::FileCompare, tl("Compare"), tl("Shows how another drawing differs from this one, and takes its changes over."), command("COMPARE")},
                {CadIconId::FilePurge, tl("Purge"), tl("Deletes blocks, layers, styles and linetypes that nothing uses."), command("PURGE")},
            },
        }},
        {CadIconId::FileClose, tl("Close"), command("CLOSE"), {
            .heading = tl("Close Drawings"),
            .options = {
                {CadIconId::FileClose, tl("Current Drawing"), tl("Closes the drawing that is shown. Asks about unsaved changes."), command("CLOSE")},
                {CadIconId::FileCloseAll, tl("All Drawings"), tl("Closes every open drawing. Asks about each with unsaved changes."), command("CLOSEALL")},
            },
        }, true},
    };

    contents.recent = recentDrawings();
    contents.search = [this](const QString& typed) {
        Menu::Page page{.heading = tl("Commands"), .whenEmpty = tl("No command has such a name.")};
        constexpr std::size_t kMost = 30;
        for (const auto* info : tools::suggestCommands(tools::standardCommands(), typed.trimmed().toUpper().toStdString(), kMost)) {
            const QString name = QString::fromLatin1(info->name.data(), static_cast<qsizetype>(info->name.size()));
            if (isCommandAvailable(name) && isCommandUsable(name)) {
                page.options.push_back({
                    commandIcon(info->name), QString::fromStdString(tools::shownTitle(*info)), plainAbout(info->name),
                    [this, name] { recordCommand(name); }
                });
            }
        }
        return page;
    };
    contents.below = {
        {CadIconId::OptionsCheck, tl("Options"), {}, command("OPTIONS")},
        {CadIconId::OptionsCheck, tl("Exit PongoCAD"), {}, [this] { close(); }},
    };

    auto* menu = new ApplicationMenu{std::move(contents), this};
    if (appLogoButton_) {
        closeWithButton(*menu, *appLogoButton_);
        menu->move(appLogoButton_->mapToGlobal(QPoint{0, appLogoButton_->height()}));
    }
    menu->show();
}

} // namespace pongocad::ui
