// MainWindow: ribbon-style toolbars.

#include <microcad/ui/MainWindow.hpp>

#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/LayerCombo.hpp>
#include <microcad/ui/CommandLineDock.hpp>
#include <microcad/ui/Theme.hpp>
#include <microcad/tools/CommandCatalog.hpp>

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QEnterEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVariant>
#include <QVBoxLayout>
#include <QWidget>
#include <QWidgetAction>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include "LineStyleWidgets.hpp"
#include "MainWindowShared.hpp"
#include "Translated.hpp"

namespace microcad::ui {

void MainWindow::setupTopToolbarsRow1() {
    // 1. Pasek "Standard"
    standardToolbar_ = addToolBar(QStringLiteral("Standard"));
    standardToolbar_->setObjectName(QStringLiteral("StandardToolbar"));
    standardToolbar_->setMovable(true);
    standardToolbar_->setFloatable(true);
    standardToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    standardToolbar_->setIconSize(QSize{18, 18});
    configureToolbarContextMenu(standardToolbar_);

    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::NewFile),
        tl("New"),
        tl("Creates a new drawing file"),
        tl("Creates an empty 2D document with default units and layer 0."),
        QStringLiteral("NOWY")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::OpenFile),
        tl("Open"),
        tl("Opens an existing drawing file"),
        tl("Loads a drawing file from disk in the native JSON format or in the DXF exchange format."),
        QStringLiteral("OTWÓRZ")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::SaveFile),
        tl("Save"),
        tl("Saves the current drawing"),
        tl("Saves the current document with its layers and objects."),
        QStringLiteral("ZAPISZ")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::PlotPrint),
        tl("Plot"),
        tl("Prints the drawing on a plotter, a printer or to a file"),
        tl("Lets you set up the sheet and the plot scale and export the drawing."),
        QStringLiteral("DRUKUJ")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::PrintPreview),
        tl("Plot Preview"),
        tl("Shows the drawing as it will be printed"),
        tl("Lets you check lineweights, scale and placement on the sheet before printing."),
        QStringLiteral("PODGLĄD")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::Publish),
        tl("Publish"),
        tl("Publishes drawings to a sheet set or a multi-page file"),
        tl("Lets you prepare a set of documentation to share."),
        QStringLiteral("OPUBLIKUJ")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::Cut),
        tl("Cut"),
        tl("Removes the selected objects from the drawing and puts them on the clipboard"),
        tl("Cut items can be pasted elsewhere in the drawing or in another document."),
        QStringLiteral("WYTNIJ")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::CopyClip),
        tl("Copy"),
        tl("Copies the selected objects to the clipboard"),
        tl("Leaves the original objects unchanged and puts a copy on the system clipboard."),
        QStringLiteral("KOPIUJSCHOWEK")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::PasteClip),
        tl("Paste"),
        tl("Inserts objects from the clipboard into the current drawing"),
        tl("Lets you pick the insertion point for the objects copied before."),
        QStringLiteral("WKLEJ")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::MatchProperties),
        tl("Match Properties"),
        tl("Applies the properties of a selected object to other objects"),
        tl("Copies the layer, color, linetype and lineweight from the source object to the target objects."),
        QStringLiteral("UZGODNIJ")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::Undo),
        tl("Undo"),
        tl("Reverses the last operation in the document"),
        tl("Takes back the last command from the change history (UndoStack)."),
        QStringLiteral("COFNIJ")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::Redo),
        tl("Redo"),
        tl("Brings back the command that was undone last"),
        tl("Repeats the operation reversed by UNDO."),
        QStringLiteral("PONÓW")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::Pan),
        tl("Realtime Pan"),
        tl("Moves the view in the current viewport without changing the zoom"),
        tl("Drag the cursor with the mouse button held (or use the middle mouse button) to move the view."),
        QStringLiteral("PAN")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::ZoomRealtime),
        tl("Realtime Zoom"),
        tl("Makes objects in the current viewport look larger or smaller"),
        tl("Moving the cursor up zooms in, moving it down zooms out."),
        QStringLiteral("ZOOM")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::ZoomWindow),
        tl("Zoom Window"),
        tl("Zooms in to the area set by a rectangular window"),
        tl("Pick two opposite corners of a rectangle to fit that part of the drawing to the view."),
        QStringLiteral("ZOOMOKNO")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::ZoomPrevious),
        tl("Zoom Previous"),
        tl("Restores the previous view of the drawing"),
        tl("Quickly takes the view back to where it was before the last zoom or pan."),
        QStringLiteral("ZOOMPOPRZ")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::PropertiesPalette),
        tl("Properties"),
        tl("Controls the properties of existing objects"),
        tl("Opens or closes the Properties palette with the geometric and visual parameters of the selected objects."),
        QStringLiteral("WŁAŚCIWOŚCI")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::DesignCenter),
        QStringLiteral("DesignCenter"),
        tl("Manages content such as blocks, layers and external styles"),
        tl("Lets you browse and copy layer and block definitions between open drawings."),
        QStringLiteral("ADCENTER")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::ToolPalettes),
        tl("Tool Palettes Window"),
        tl("Opens or closes the Tool Palettes window"),
        tl("Gives quick access to frequently used drawing tools, hatch patterns and blocks."),
        QStringLiteral("PALETYNARZ")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::HelpQuestion),
        tl("Help"),
        tl("Shows MicroCAD help"),
        tl("Opens the user manual with a description of the tools and the command line."),
        QStringLiteral("HELP")
    );

    // 2. Pasek "Styles"
    stylesToolbar_ = addToolBar(tl("Styles"));
    stylesToolbar_->setObjectName(QStringLiteral("StylesToolbar"));
    stylesToolbar_->setMovable(true);
    stylesToolbar_->setFloatable(true);
    stylesToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    stylesToolbar_->setIconSize(QSize{18, 18});
    configureToolbarContextMenu(stylesToolbar_);

    registerToolAction(
        stylesToolbar_, static_cast<int>(CadIconId::TextStyle),
        tl("Text style"),
        tl("Creates, changes or sets text styles"),
        tl("Defines the font, height, oblique angle and orientation of text objects in the drawing."),
        QStringLiteral("STYL")
    );
    textStyleCombo_ = new QComboBox{stylesToolbar_};
    textStyleCombo_->setFixedWidth(105);
    textStyleCombo_->setToolTip(formatRichToolTip(
        tl("Text Style Control"),
        tl("Sets the current style for new text"),
        tl("Choose a style from the list to change the default look of text.")
    ));
    stylesToolbar_->addWidget(textStyleCombo_);
    // Items come from the document: refreshTextStyles().
    connect(textStyleCombo_, &QComboBox::textActivated, this, &MainWindow::applyTextStyle);

    stylesToolbar_->addSeparator();
    registerToolAction(
        stylesToolbar_, static_cast<int>(CadIconId::DimStyle),
        tl("Dimension Style"),
        tl("Creates and changes dimension styles"),
        tl("Manages the look of dimension lines, arrowheads, tolerances and dimension units (e.g. ISO-25)."),
        QStringLiteral("STYLWYM")
    );
    dimStyleCombo_ = new QComboBox{stylesToolbar_};
    dimStyleCombo_->setFixedWidth(105);
    dimStyleCombo_->setToolTip(formatRichToolTip(
        tl("Dimension Style Control"),
        tl("Sets the current style for new dimensions"),
        tl("The default style ISO-25 follows the metric technical drawing standards.")
    ));
    stylesToolbar_->addWidget(dimStyleCombo_);
    // Items come from the document: refreshDimensionStyles().
    connect(dimStyleCombo_, &QComboBox::textActivated, this, &MainWindow::applyDimensionStyle);

    stylesToolbar_->addSeparator();
    registerToolAction(
        stylesToolbar_, static_cast<int>(CadIconId::TableStyle),
        tl("Table style"),
        tl("Creates, changes or sets table styles"),
        tl("Lets you define cell borders, alignment and the fonts of headers and data rows."),
        QStringLiteral("STYLTABELI")
    );
    tableStyleCombo_ = new QComboBox{stylesToolbar_};
    tableStyleCombo_->setFixedWidth(105);
    tableStyleCombo_->setToolTip(formatRichToolTip(
        tl("Table Style Control"),
        tl("Sets the current style of new tables and changes the style of the selected ones"),
        tl("Styles are created and changed with the TABLESTYLE command.")
    ));
    stylesToolbar_->addWidget(tableStyleCombo_);
    // Items come from the document: refreshTableStyles().
    connect(tableStyleCombo_, &QComboBox::textActivated, this, &MainWindow::applyTableStyle);

    stylesToolbar_->addSeparator();
    registerToolAction(
        stylesToolbar_, static_cast<int>(CadIconId::MLeaderStyle),
        tl("Multileader Style"),
        tl("Creates and changes multileader styles"),
        tl("Sets the format of leader lines, arrowheads and the blocks or texts of leaders."),
        QStringLiteral("STYLWLODN")
    );
    mleaderStyleCombo_ = new QComboBox{stylesToolbar_};
    mleaderStyleCombo_->setFixedWidth(105);
    mleaderStyleCombo_->addItems({QStringLiteral("Standard")});
    stylesToolbar_->addWidget(mleaderStyleCombo_);
}

void MainWindow::setupTopToolbarsRow2() {
    // 3. Pasek "Workspaces"
    workspacesToolbar_ = addToolBar(tl("Workspaces"));
    workspacesToolbar_->setObjectName(QStringLiteral("WorkspacesToolbar"));
    workspacesToolbar_->setMovable(true);
    workspacesToolbar_->setFloatable(true);
    workspacesToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    workspacesToolbar_->setIconSize(QSize{18, 18});
    configureToolbarContextMenu(workspacesToolbar_);

    workspaceCombo_ = new QComboBox{workspacesToolbar_};
    workspaceCombo_->setFixedWidth(155);
    workspaceCombo_->addItems({
        QStringLiteral("MicroCAD 2D")
    });
    workspaceCombo_->setToolTip(formatRichToolTip(
        tl("Workspace Switching"),
        tl("Changes the layout of toolbars, menus and dockable palettes"),
        tl("Saving your own workspaces will come in later versions.")
    ));
    workspacesToolbar_->addWidget(workspaceCombo_);
    registerToolAction(
        workspacesToolbar_, static_cast<int>(CadIconId::WorkspaceGear),
        tl("Workspace Settings"),
        tl("Sets how workspaces are saved and shown"),
        tl("Lets you save the present layout of docked toolbars as your own profile."),
        QStringLiteral("OBSZARROBOCZY")
    );

    // 4. Pasek "Draw Order"
    drawOrderToolbar_ = addToolBar(tl("Draw Order"));
    drawOrderToolbar_->setObjectName(QStringLiteral("DrawOrderToolbar"));
    drawOrderToolbar_->setMovable(true);
    drawOrderToolbar_->setFloatable(true);
    drawOrderToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    drawOrderToolbar_->setIconSize(QSize{18, 18});
    configureToolbarContextMenu(drawOrderToolbar_);

    registerToolAction(
        drawOrderToolbar_, static_cast<int>(CadIconId::OrderFront),
        tl("Bring to Front"),
        tl("Changes the draw order of objects, moving the selected ones to the front"),
        tl("The selected objects are shown and printed in front of others that overlap them."),
        QStringLiteral("NAWIERZCH")
    );
    if (auto* button = qobject_cast<QToolButton*>(drawOrderToolbar_->widgetForAction(drawOrderToolbar_->actions().constLast()))) {
        auto* menu = new QMenu{button};
        addDrawOrderActions(menu);
        button->setMenu(menu);
        button->setPopupMode(QToolButton::MenuButtonPopup);
    }

    // 5. Pasek "Layers"
    layersToolbar_ = addToolBar(tl("Layers"));
    layersToolbar_->setObjectName(QStringLiteral("LayersToolbar"));
    layersToolbar_->setMovable(true);
    layersToolbar_->setFloatable(true);
    layersToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    layersToolbar_->setIconSize(QSize{18, 18});
    configureToolbarContextMenu(layersToolbar_);

    registerToolAction(
        layersToolbar_, static_cast<int>(CadIconId::LayerManager),
        tl("Layer Properties"),
        tl("Manages layers and layer properties"),
        tl("Opens the Layer Properties Manager, where you add layers and change their color, visibility and lock."),
        QStringLiteral("WARSTWA")
    );

    layerCombo_ = new LayerCombo{layersToolbar_};
    layerCombo_->setFixedWidth(272);
    // Items are filled from the document by refreshLayerControls().
    layerCombo_->setToolTip(formatRichToolTip(
        tl("Layer Control"),
        tl("Sets the current layer of the drawing and shows its state"),
        tl(
            "All new objects are placed on the current layer. In the open list, click the bulb, the sun or the "
            "padlock to turn layers off, freeze or lock them. The frame with a sun freezes a layer only in the "
            "current viewport on a sheet. The changes take effect when the list is closed.")
    ));
    connect(
        layerCombo_,
        &QComboBox::currentIndexChanged,
        this,
        [this](int idx) {
            if (idx >= 0) {
                applyCurrentLayer(core::model::LayerId{
                    layerCombo_->itemData(idx).value<qulonglong>()
                });
            }
        }
    );
    connect(layerCombo_, &LayerCombo::changesReady, this, &MainWindow::applyLayerListChanges);
    connect(layerCombo_, &LayerCombo::messageRequested, this, [this](const QString& text) { appendHistory(text); });
    connect(layerCombo_, &LayerCombo::colorRequested, this, [this](qulonglong id) {
        applyLayerListChanges();
        chooseLayerColor(core::model::LayerId{id});
    }, Qt::QueuedConnection);
    layersToolbar_->addWidget(layerCombo_);

    registerToolAction(
        layersToolbar_, static_cast<int>(CadIconId::LayerMakeCurrent),
        tl("Make Object's Layer Current"),
        tl("Changes the current layer to the layer of a selected object"),
        tl("Pick any object in the drawing to make its layer the active one for what you draw next."),
        QStringLiteral("WARSTWABIEŻ")
    );
    registerToolAction(
        layersToolbar_, static_cast<int>(CadIconId::LayerPrevious),
        tl("Layer Previous"),
        tl("Reverses the last change or set of changes to layer settings"),
        tl("Restores the previous visibility, colors and locks of layers without undoing changes to the geometry."),
        QStringLiteral("WARSTWAPOPRZ")
    );

    // 6. Pasek "Properties"
    propertiesToolbar_ = addToolBar(tl("Properties"));
    propertiesToolbar_->setObjectName(QStringLiteral("PropertiesToolbar"));
    propertiesToolbar_->setMovable(true);
    propertiesToolbar_->setFloatable(true);
    propertiesToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    propertiesToolbar_->setIconSize(QSize{16, 16});
    configureToolbarContextMenu(propertiesToolbar_);

    colorCombo_ = new QComboBox{propertiesToolbar_};
    colorCombo_->setFixedWidth(130);
    colorCombo_->setIconSize(QSize{14, 14});
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::white), tl("ByLayer"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::lightGray), tl("ByBlock"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::red), tl("1 Red"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::yellow), tl("2 Yellow"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::green), tl("3 Green"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::cyan), tl("4 Cyan"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::blue), tl("5 Blue"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::magenta), QStringLiteral("6 Magenta"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::white), tl("7 White"));
    colorCombo_->setToolTip(formatRichToolTip(
        tl("Color Control"),
        tl("Sets the color of new or selected objects"),
        tl("With ByLayer, objects take the color of the layer they are on.")
    ));
    connect(
        colorCombo_,
        &QComboBox::currentIndexChanged,
        this,
        [this](int idx) {
            if (idx >= 0) {
                applyCurrentColor(colorForComboIndex(idx));
            }
        }
    );
    propertiesToolbar_->addWidget(colorCombo_);

    propertiesToolbar_->addSeparator();
    linetypeCombo_ = new QComboBox{propertiesToolbar_};
    linetypeCombo_->setFixedWidth(170);
    linetypeCombo_->setToolTip(formatRichToolTip(
        tl("Linetype Control"),
        tl("Sets the line pattern (continuous, dashed, center) of objects"),
        tl("The default ByLayer takes the linetype from the current layer.")
    ));
    // Items are filled from the document by refreshLineControls().
    connect(linetypeCombo_, &QComboBox::activated, this, [this](int index) {
        applyCurrentLinetype(linetypeOfItem(linetypeCombo_, index));
    });
    propertiesToolbar_->addWidget(linetypeCombo_);

    propertiesToolbar_->addSeparator();
    lineweightCombo_ = new QComboBox{propertiesToolbar_};
    lineweightCombo_->setFixedWidth(160);
    lineweightCombo_->setToolTip(formatRichToolTip(
        tl("Lineweight Control"),
        tl("Sets the width of lines in print and on screen"),
        tl("Choose a lineweight from the ISO standard (e.g. 0.18 mm for thin lines, 0.50 mm for thick outlines).")
    ));
    fillLineweightCombo(lineweightCombo_);
    connect(lineweightCombo_, &QComboBox::activated, this, [this](int index) {
        applyCurrentLineweight(lineweightOfItem(lineweightCombo_, index));
    });
    propertiesToolbar_->addWidget(lineweightCombo_);

    propertiesToolbar_->addSeparator();
    plotStyleCombo_ = new QComboBox{propertiesToolbar_};
    plotStyleCombo_->setFixedWidth(105);
    plotStyleCombo_->addItem(tl("ByColor"));
    plotStyleCombo_->setEnabled(false);
    propertiesToolbar_->addWidget(plotStyleCombo_);
}

void MainWindow::setupLeftDrawToolbar() {
    drawToolbar_ = new QToolBar{tl("Draw"), this};
    drawToolbar_->setObjectName(QStringLiteral("DrawToolbar"));
    drawToolbar_->setMovable(true);
    drawToolbar_->setFloatable(true);
    drawToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    drawToolbar_->setIconSize(QSize{20, 20});
    configureToolbarContextMenu(drawToolbar_);
    addToolBar(Qt::LeftToolBarArea, drawToolbar_);

    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawLine),
        tl("Line"),
        tl("Creates straight line segments"),
        tl("LINE creates a series of connected line segments. Each segment is a line object that can be edited on its own."),
        QStringLiteral("LINIA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawXLine),
        tl("Construction Line"),
        tl("Creates a line of infinite length"),
        tl("Lines that extend to infinity can be used as construction and reference lines and as cutting edges."),
        QStringLiteral("PROSTA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawPolyline),
        tl("Polyline"),
        tl("Creates a 2D polyline of connected line and arc segments"),
        tl("A 2D polyline is a single flat object with a sequence of vertices with bulge factors, edited as one whole."),
        QStringLiteral("PLINIA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawPolygon),
        tl("Polygon"),
        tl("Creates an equilateral closed polyline"),
        tl("Lets you draw a regular polygon (3 to 1024 sides) inscribed in a circle, circumscribed about it or based on the length of an edge."),
        QStringLiteral("WIELOBOK")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawRectangle),
        tl("Rectangle"),
        tl("Creates a rectangular polyline"),
        tl("Creates a closed polyline with 4 vertices from two opposite corners or from a given width and height."),
        QStringLiteral("PROSTOKĄT")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawArc),
        tl("Arc"),
        tl("Creates a circular arc"),
        tl("Draws an arc counterclockwise from three points or from a combination of center, radius, start and end angle."),
        QStringLiteral("ŁUK")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawCircle),
        tl("Circle"),
        tl("Creates a circle"),
        tl("Creates a circle from a center and a radius, a diameter or points on its circumference (2P, 3P)."),
        QStringLiteral("OKRĄG")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawRevCloud),
        tl("Revision Cloud"),
        tl("Creates a revision cloud of connected arcs"),
        tl("Surrounds a changed place in the drawing. Give two corners, the points of a polygon or pick an object to turn into a cloud."),
        QStringLiteral("CHMURKA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawSpline),
        tl("Spline"),
        tl("Creates a smooth curve that passes through or near the given points"),
        tl("Creates a nonuniform rational B-spline (NURBS), useful for free-form profiles and contour lines."),
        QStringLiteral("SPLAJN")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawEllipse),
        tl("Ellipse"),
        tl("Creates an ellipse from a center and the ends of its axes"),
        tl(
            "The first two points set the position and length of the first axis, the third one the distance from "
            "the center to the end of the second axis."),
        QStringLiteral("ELIPSA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawEllipseArc),
        tl("Elliptical Arc"),
        tl("Creates an arc that is a part of an ellipse"),
        tl("Once the axes of the ellipse are set, you pick the start and end angle of the arc."),
        QStringLiteral("ŁUKELIPT")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawInsertBlock),
        tl("Insert Block"),
        tl("Inserts a block or another drawing into the current drawing"),
        tl("Lets you choose a defined block and set the insertion point, the X/Y scale and the rotation angle."),
        QStringLiteral("WSTAW")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawMakeBlock),
        tl("Make Block"),
        tl("Creates a block definition from selected objects"),
        tl("Groups the selected objects under a common name and base point to be used many times in the drawing."),
        QStringLiteral("BLOK")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawPoint),
        tl("Point"),
        tl("Creates a point object"),
        tl("Point objects can serve as construction nodes and reference points that the cursor snaps to with OSNAP."),
        QStringLiteral("PUNKTYWIELE")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawHatch),
        tl("Hatch"),
        tl("Fills a closed area or selected objects with a hatch pattern"),
        tl("Used on technical sections to mark the kind of material with a standard line pattern."),
        QStringLiteral("KRESKUJ")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawGradient),
        QStringLiteral("Gradient"),
        tl("Fills a closed area with a smooth color transition"),
        tl("Creates a two-color gradient fill inside the picked boundary."),
        QStringLiteral("GRADIENT")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawRegion),
        QStringLiteral("Region"),
        tl("Turns objects that enclose an area into a 2D region object"),
        tl("Regions are flat closed areas made from loops of lines, polylines, circles and arcs."),
        QStringLiteral("REGION")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawTable),
        tl("Table"),
        tl("Creates an empty table object in the drawing"),
        tl("Used for title blocks, parts lists and bills of materials in rows and columns."),
        QStringLiteral("TABELA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawMText),
        tl("Multiline Text"),
        tl("Creates a multiline text object (paragraphs of text)"),
        tl("Lets you set a rectangular text frame and enter formatted descriptions and notes in the drawing."),
        QStringLiteral("WTEKST")
    );
}

void MainWindow::setupRightModifyToolbar() {
    modifyToolbar_ = new QToolBar{tl("Modify"), this};
    modifyToolbar_->setObjectName(QStringLiteral("ModifyToolbar"));
    modifyToolbar_->setMovable(true);
    modifyToolbar_->setFloatable(true);
    modifyToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    modifyToolbar_->setIconSize(QSize{20, 20});
    configureToolbarContextMenu(modifyToolbar_);
    addToolBar(Qt::RightToolBarArea, modifyToolbar_);

    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModErase),
        tl("Erase"),
        tl("Removes objects from the drawing"),
        tl("Removes the selected objects from the document. UNDO brings them back."),
        QStringLiteral("WYMAŻ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModCopy),
        tl("Copy"),
        tl("Copies objects a given distance in a given direction"),
        tl("Pick a base point and a second point to make one or more copies of the selected objects."),
        QStringLiteral("KOPIUJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModMirror),
        tl("Mirror"),
        tl("Creates a mirrored copy of the selected objects"),
        tl("Pick two points of the mirror line. You can keep or delete the source objects."),
        QStringLiteral("LUSTRO")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModOffset),
        tl("Offset"),
        tl("Creates concentric circles, parallel lines and parallel curves"),
        tl("An offset creates a new object at a given distance from the original or through a picked point."),
        QStringLiteral("ODSUŃ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModArray),
        tl("Array"),
        tl("Arranges many copies of objects in a rectangular or circular pattern"),
        tl("Lets you quickly repeat items in an even grid of columns and rows or around a center point."),
        QStringLiteral("SZYK")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModMove),
        tl("Move"),
        tl("Moves objects a given distance in a given direction"),
        tl("Use coordinates, grid snap and OSNAP to move objects precisely without changing their orientation and size."),
        QStringLiteral("PRZESUŃ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModRotate),
        tl("Rotate"),
        tl("Rotates objects around a base point"),
        tl("The selected objects are rotated by an absolute or relative angle around the picked point."),
        QStringLiteral("OBRÓĆ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModScale),
        tl("Scale"),
        tl("Enlarges or reduces the selected objects, keeping their proportions"),
        tl("A scale factor greater than 1 enlarges the objects, a value between 0 and 1 reduces them relative to the base point."),
        QStringLiteral("SKALA")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModStretch),
        tl("Stretch"),
        tl("Stretches objects crossed by a selection window or polygon"),
        tl("Vertices inside the crossing window are moved, end points outside it stay where they are."),
        QStringLiteral("ROZCIĄGNIJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModTrim),
        tl("Trim"),
        tl("Trims objects to the cutting edges set by other objects"),
        tl("Lets you cut off the parts of lines, arcs, circles and polylines that stick out past their intersections."),
        QStringLiteral("UTNIJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModExtend),
        tl("Extend"),
        tl("Extends objects to meet the edges of other objects"),
        tl("Lengthens the selected lines or arcs to their intersection with a boundary."),
        QStringLiteral("WYDŁUŻ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModBreakAtPoint),
        tl("Break at Point"),
        tl("Splits the selected object in two at a picked point"),
        tl("Splits a single line, arc or polyline into two separate parts with no gap between them."),
        QStringLiteral("PRZERWIJPUNKT")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModBreak),
        tl("Break"),
        tl("Breaks the selected object between two points"),
        tl("Removes the part of an object between two picked points, splitting it into two separate items."),
        QStringLiteral("PRZERWIJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModJoin),
        tl("Join"),
        tl("Joins the end points of linear and curved objects into one object"),
        tl("Merges collinear segments, arcs with the same center or open polylines into a single object."),
        QStringLiteral("POŁĄCZ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModChamfer),
        tl("Chamfer"),
        tl("Bevels the corners of two non-parallel objects with a slanted segment"),
        tl(
            "Creates a chamfer at given distances from the corner. Works on lines, arcs and polyline corners; on "
            "an arc the distance is measured along it."),
        QStringLiteral("FAZUJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModFillet),
        tl("Fillet"),
        tl("Rounds and joins the edges of two objects with an arc of a given radius"),
        tl("Trims or extends crossing lines or polyline segments and inserts a tangent arc of radius R."),
        QStringLiteral("ZAOKRĄGLIJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModBlend),
        tl("Blend Curves"),
        tl("Creates a spline in the gap between two selected lines or curves"),
        tl("Joins the ends of two open curves with a smooth tangent or curvature-continuous transition."),
        QStringLiteral("ZESPOL")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModExplode),
        tl("Explode"),
        tl("Breaks a compound object into its component objects"),
        tl("Breaks a compound object (e.g. a polyline, rectangle or block) into single lines and arcs to edit on their own."),
        QStringLiteral("ROZBIJ")
    );
}


} // namespace microcad::ui
