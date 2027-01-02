// MainWindow: menu bar, application menu and context menus.

#include <pongocad/ui/MainWindow.hpp>

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/Theme.hpp>
#include <pongocad/tools/CommandCatalog.hpp>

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
#include <QDir>
#include <QFileInfo>

#include <optional>
#include <utility>

#include "TitleBar.hpp"
#include "MainWindowShared.hpp"
#include "Translated.hpp"

namespace pongocad::ui {

void MainWindow::configureToolbarContextMenu(QToolBar* toolbar) {
    if (!toolbar) {
        return;
    }
    toolbar->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(
        toolbar,
        &QWidget::customContextMenuRequested,
        this,
        [this, toolbar](const QPoint& pos) {
            showToolbarIconContextMenu(toolbar, pos);
        }
    );
}

void MainWindow::showToolbarIconContextMenu(QToolBar* toolbar, const QPoint& localPos) {
    // When user right-clicks directly on a toolbar icon (actionAt(localPos) != nullptr),
    // show the flat list of toolbars + separator + Lock Location >
    // (1:1 as in Screenshot 2).
    // When user right-clicks on empty toolbar space/handle, show the compact 3-item menu (AutoCAD >).
    if (toolbar->actionAt(localPos) != nullptr) {
        QMenu menu{this};
        populateAutoCadToolbarsSubmenu(&menu);
        menu.addSeparator();
        auto* lockSub = menu.addMenu(tl("Lock Location"));
        populateLockPositionSubmenu(lockSub, true);
        menu.exec(toolbar->mapToGlobal(localPos));
    } else {
        if (QMenu* popup = createPopupMenu()) {
            popup->setAttribute(Qt::WA_DeleteOnClose, true);
            popup->exec(toolbar->mapToGlobal(localPos));
        }
    }
}

void MainWindow::populateAutoCadToolbarsSubmenu(QMenu* autoCadMenu) {
    struct ToolbarEntry {
        QString name;
        QToolBar* bar;
    };

    const std::vector<ToolbarEntry> entries{
        {tl("UCS"), ucsToolbar_},
        {tl("Draw Order"), drawOrderToolbar_},
        {tl("Draw"), drawToolbar_},
        {QStringLiteral("Standard"), standardToolbar_},
        {tl("Styles"), stylesToolbar_},
        {tl("Layers"), layersToolbar_},
        {tl("Properties"), propertiesToolbar_},
        {tl("Modify"), modifyToolbar_}
    };

    for (const auto& entry : entries) {
        QAction* toggleAct = entry.bar->toggleViewAction();
        toggleAct->setText(entry.name);
        autoCadMenu->addAction(toggleAct);
    }
}

void MainWindow::populateLockPositionSubmenu(QMenu* lockMenu, bool toolbarVariant) {
    auto* floatingTbAct = lockMenu->addAction(
        toolbarVariant
            ? tl("Floating Toolbars/Panels")
            : tl("&Floating Toolbars")
    );
    floatingTbAct->setCheckable(true);
    floatingTbAct->setChecked(lockFloatingToolbars_);
    connect(floatingTbAct, &QAction::toggled, this, [this](bool checked) {
        lockFloatingToolbars_ = checked;
        applyLockState();
    });

    auto* dockedTbAct = lockMenu->addAction(
        toolbarVariant
            ? tl("Docked Toolbars/Panels")
            : tl("&Docked Toolbars")
    );
    dockedTbAct->setCheckable(true);
    dockedTbAct->setChecked(lockDockedToolbars_);
    connect(dockedTbAct, &QAction::toggled, this, [this](bool checked) {
        lockDockedToolbars_ = checked;
        applyLockState();
    });

    auto* floatingWinAct = lockMenu->addAction(
        toolbarVariant
            ? tl("Floating Windows")
            : tl("Fl&oating Windows")
    );
    floatingWinAct->setCheckable(true);
    floatingWinAct->setChecked(lockFloatingWindows_);
    connect(floatingWinAct, &QAction::toggled, this, [this](bool checked) {
        lockFloatingWindows_ = checked;
        applyLockState();
    });

    auto* dockedWinAct = lockMenu->addAction(
        toolbarVariant
            ? tl("Docked Windows")
            : tl("Doc&ked Windows")
    );
    dockedWinAct->setCheckable(true);
    dockedWinAct->setChecked(lockDockedWindows_);
    connect(dockedWinAct, &QAction::toggled, this, [this](bool checked) {
        lockDockedWindows_ = checked;
        applyLockState();
    });

    auto* allSub = lockMenu->addMenu(
        toolbarVariant ? tl("All") : tl("&All")
    );
    auto* lockAllAct = allSub->addAction(tl("&Lock"));
    connect(lockAllAct, &QAction::triggered, this, [this]() {
        lockFloatingToolbars_ = true;
        lockDockedToolbars_ = true;
        lockFloatingWindows_ = true;
        lockDockedWindows_ = true;
        applyLockState();
    });

    auto* unlockAllAct = allSub->addAction(tl("&Unlock"));
    connect(unlockAllAct, &QAction::triggered, this, [this]() {
        lockFloatingToolbars_ = false;
        lockDockedToolbars_ = false;
        lockFloatingWindows_ = false;
        lockDockedWindows_ = false;
        applyLockState();
    });
}

void MainWindow::applyLockState() {
    const std::vector<QToolBar*> bars{
        standardToolbar_,
        stylesToolbar_,
        ucsToolbar_,
        drawOrderToolbar_,
        layersToolbar_,
        propertiesToolbar_,
        drawToolbar_,
        modifyToolbar_
    };

    for (QToolBar* bar : bars) {
        if (!bar) {
            continue;
        }
        const bool isLocked = bar->isFloating() ? lockFloatingToolbars_ : lockDockedToolbars_;
        bar->setMovable(!isLocked);
    }

    if (commandDock_) {
        const bool isDockLocked = commandDock_->isFloating() ? lockFloatingWindows_ : lockDockedWindows_;
        QDockWidget::DockWidgetFeatures feats =
            QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetVerticalTitleBar;
        if (!isDockLocked) {
            feats |= QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable;
        }
        commandDock_->setFeatures(feats);
    }
}

QMenu* MainWindow::createPopupMenu() {
    auto* menu = new QMenu{this};

    auto* autoCadSub = menu->addMenu(tl("Toolbars"));
    populateAutoCadToolbarsSubmenu(autoCadSub);

    menu->addSeparator();

    auto* lockSub = menu->addMenu(tl("Lock Location"));
    populateLockPositionSubmenu(lockSub, true);
    connect(menu->addAction(tl("Restore the Default Layout")), &QAction::triggered, this, &MainWindow::restoreDefaultArrangement);

    return menu;
}

void MainWindow::showHelpDropdownMenu() {
    // Dark Help dropdown menu under '? ▾' button (1:1 as in Screenshot 3)
    QMenu menu{this};
    menu.setStyleSheet(popupMenuStyleSheet());

    auto addItem = [&](const QString& text, const QString& cmd) {
        auto* act = menu.addAction(text);
        bindCommand(act, cmd);
    };

    addItem(tl("Help"), QStringLiteral("HELP"));
    menu.addSeparator();
    addItem(tl("Report a Bug"), QStringLiteral("REPORTBUG"));
    menu.addSeparator();
    addItem(tl("About PongoCAD"), QStringLiteral("ABOUT"));

    if (helpDropdownButton_) {
        closeWithButton(menu, *helpDropdownButton_);
        menu.exec(helpDropdownButton_->mapToGlobal(QPoint{0, helpDropdownButton_->height()}));
    }
}

void MainWindow::showLayoutTabsMenu(const QPoint& globalPos, const QWidget* button) {
    // Dark popup menu for bottom-left Model / Layout1 / Layout2 bar (1:1 as in Screenshot 1)
    QMenu menu{this};
    menu.setStyleSheet(popupMenuStyleSheet());

    auto addItem = [&](
        const QString& text,
        const QString& cmd,
        std::optional<CadIconId> iconId = std::nullopt,
        bool enabled = true,
        bool bold = false
    ) {
        auto* act = menu.addAction(text);
        if (iconId.has_value()) {
            act->setIcon(CadIcons::icon(*iconId, 16));
            act->setIconVisibleInMenu(true);
        }
        act->setEnabled(enabled);
        if (bold) {
            QFont f = act->font();
            f.setBold(true);
            act->setFont(f);
        }
        bindCommand(act, cmd);
        return act;
    };

    addItem(tl("&New Layout"), QStringLiteral("LAYOUT"), CadIconId::DrawPoint);
    addItem(tl("From &Template..."), QStringLiteral("LAYOUTTEMPLATE"), CadIconId::LayoutFromTemplate);
    menu.addSeparator();
    const auto selected = selectedLayouts().size();
    addItem(
        selected > 1 ? tl("Pag&e Setup of Selected Layouts...") : tl("Pag&e Setup Manager..."), QStringLiteral("PAGESETUP"), CadIconId::PageSetup
    );
    addItem(tl("Select &All Layouts"), QStringLiteral("SELECTLAYOUTS"), CadIconId::OptionsCheck)
        ->setEnabled(!document_.layouts().empty());
    if (selected > 0) {
        addItem(tl("&Print Selected Layouts..."), QStringLiteral("PRINT"), CadIconId::PlotPrint);
    }
    addItem(selected > 0 ? tl("Selected Layouts to P&DF...") : tl("All Layouts to P&DF..."), QStringLiteral("PUBLISH"), CadIconId::FileSheets);
    menu.addSeparator();

    if (selected > 0 || currentLayout() != nullptr) {
        auto* remove = menu.addAction(selected > 0 ? tl("&Delete Selected Layouts (%1)").arg(selected) : tl("&Delete Layout"));
        connect(remove, &QAction::triggered, this, &MainWindow::removeLayouts);
        menu.addSeparator();
    }
    QStringList tabTitles{QStringLiteral("Model")};
    for (const auto& layout : document_.layouts()) {
        tabTitles << QString::fromStdString(layout.name);
    }
    for (int i = 0; i < tabTitles.size(); ++i) {
        const bool isCurrent = (activeLayoutTabIndex_ == i);
        const QString prefix = isCurrent ? QStringLiteral("•  ") : QStringLiteral("    ");
        auto* act = menu.addAction(prefix + QString{tabTitles[i]}.replace(QLatin1Char{'&'}, QStringLiteral("&&")));
        if (isCurrent) {
            QFont f = act->font();
            f.setBold(true);
            act->setFont(f);
        }
        connect(act, &QAction::triggered, this, [this, i]() {
            switchToLayoutTab(i);
        });
    }

    if (button != nullptr) {
        closeWithButton(menu, *button);
    }
    menu.exec(globalPos);
}

void MainWindow::addDrawOrderActions(QMenu* menu) {
    const auto add = [&](const QString& text, const QString& command, CadIconId icon) {
        auto* action = menu->addAction(CadIcons::icon(icon, 16), text);
        action->setIconVisibleInMenu(true);
        bindCommand(action, command);
    };
    add(tl("Bring to &Front"), QStringLiteral("BRINGTOFRONT"), CadIconId::OrderFront);
    add(tl("Send to &Back"), QStringLiteral("SENDTOBACK"), CadIconId::OrderBack);
    add(tl("Bring &Above Object"), QStringLiteral("BRINGABOVE"), CadIconId::OrderAbove);
    add(tl("Send &Under Object"), QStringLiteral("SENDUNDER"), CadIconId::OrderBelow);
}

void MainWindow::showCanvasContextMenu(const QPoint& globalPos) {
    // Classic light AutoCAD Canvas Right-Click Context Menu (1:1 as in Screenshot 5)
    QMenu menu{this};

    auto addItem = [&](
        const QString& text,
        const QString& cmd,
        std::optional<CadIconId> iconId = std::nullopt,
        bool enabled = true
    ) {
        auto* act = menu.addAction(text);
        if (iconId.has_value()) {
            act->setIcon(CadIcons::icon(*iconId, 16));
            act->setIconVisibleInMenu(true);
        }
        act->setEnabled(enabled);
        bindCommand(act, cmd);
        return act;
    };

    if (const auto selection = canvasWidget_->selectedEntityIds(); selection.size() == 1) {
        const auto* entity = document_.findEntity(selection.front());
        if (entity != nullptr && std::holds_alternative<core::model::Insert>(entity->geometry)) {
            addItem(tl("Edit &Block"), QStringLiteral("BEDIT"), CadIconId::BlockEditor);
            if (!core::model::attributesOf(*std::get<core::model::Insert>(entity->geometry).block).empty()) {
                addItem(tl("Edit &Attributes..."), QStringLiteral("EATTEDIT"));
            }
            menu.addSeparator();
        } else if (entity != nullptr && std::holds_alternative<core::geometry::Table>(entity->geometry)) {
            addItem(tl("Edit &Table..."), QStringLiteral("TABLEDIT"), CadIconId::DrawTable);
            menu.addSeparator();
        } else if (entity != nullptr && std::holds_alternative<core::geometry::Text>(entity->geometry)) {
            addItem(tl("Edit Te&xt..."), QStringLiteral("TEXTEDIT"), CadIconId::DrawMText);
            menu.addSeparator();
        } else if (entity != nullptr && std::holds_alternative<core::geometry::Hatch>(entity->geometry)) {
            addItem(tl("Edit &Hatch..."), QStringLiteral("HATCHEDIT"), CadIconId::DrawHatch);
            menu.addSeparator();
        }
    }
    if (const auto selection = canvasWidget_->selectedEntityIds(); selection.size() == 1) {
        if (const auto* entity = document_.findEntity(selection.front()); entity != nullptr && entity->hyperlink) {
            auto* open = menu.addAction(CadIcons::icon(CadIconId::Hyperlink, 16), tl("Open &Hyperlink"));
            open->setIconVisibleInMenu(true);
            connect(open, &QAction::triggered, this, [this, link = entity->hyperlink] { openHyperlink(*link); });
            menu.addSeparator();
        }
    }
    if (!lastCommand_.isEmpty()) {
        addItem(tl("&Repeat %1").arg(shownCommand(lastCommand_)), lastCommand_);
    }

    auto* recentSub = menu.addMenu(tl("Recent &Input"));
    for (const QString& recentCmd : recentCommands_) {
        auto* rAct = recentSub->addAction(shownCommand(recentCmd));
        bindCommand(rAct, recentCmd);
    }

    menu.addSeparator();
    addItem(tl("Cu&t"), QStringLiteral("CUTCLIP"), CadIconId::Cut);
    addItem(tl("&Copy"), QStringLiteral("COPYCLIP"), CadIconId::CopyClip);
    addItem(tl("Copy with &Base Point"), QStringLiteral("COPYBASE"), CadIconId::CopyBase);
    addItem(tl("&Paste"), QStringLiteral("PASTECLIP"), CadIconId::PasteClip);
    addItem(tl("Paste as Bloc&k"), QStringLiteral("PASTEBLOCK"), CadIconId::PasteBlock);
    addItem(tl("Paste to Original Coor&dinates"), QStringLiteral("PASTEORIG"));

    if (!canvasWidget_->selectedEntityIds().empty()) {
        menu.addSeparator();
        addDrawOrderActions(menu.addMenu(tl("Dra&w Order")));
        const auto selected = canvasWidget_->selectedEntityIds();
        if (selected.size() > 1) {
            addItem(tl("&Group"), QStringLiteral("GROUP"), CadIconId::Group);
        }
        if (std::ranges::any_of(selected, [&](auto id) { return document_.findEntity(id)->group != nullptr; })) {
            addItem(tl("U&ngroup"), QStringLiteral("UNGROUP"), CadIconId::Ungroup);
        }
        addItem(tl("N&ote about Objects..."), QStringLiteral("NOTE"), CadIconId::Note);
        addItem(tl("&Hide Objects"), QStringLiteral("HIDEOBJECTS"), CadIconId::StatusIsolateObjects);
        addItem(tl("&Isolate Objects"), QStringLiteral("ISOLATEOBJECTS"), CadIconId::StatusIsolateObjects);
        auto* layers = menu.addMenu(tl("&Layer of Object"));
        const auto add = [&](const QString& text, const QString& command, CadIconId icon) {
            auto* action = layers->addAction(CadIcons::icon(icon, 16), text);
            action->setIconVisibleInMenu(true);
            bindCommand(action, command);
        };
        add(tl("&Make Current"), QStringLiteral("LAYMCUR"), CadIconId::LayerMakeCurrent);
        add(tl("&Move Objects to Current Layer"), QStringLiteral("LAYCUR"), CadIconId::LayerChangeToCurrent);
        add(tl("&Isolate"), QStringLiteral("LAYISO"), CadIconId::LayerIsolate);
        add(tl("&Off"), QStringLiteral("LAYOFF"), CadIconId::LayerOff);
        add(tl("&Freeze"), QStringLiteral("LAYFRZ"), CadIconId::LayerFreeze);
        add(tl("Loc&k"), QStringLiteral("LAYLCK"), CadIconId::LayerLock);
    }
    if (!document_.hiddenObjects().empty()) {
        addItem(tl("&Show Hidden Objects"), QStringLiteral("UNISOLATEOBJECTS"), CadIconId::StatusIsolateObjects);
    }

    menu.addSeparator();
    addItem(tl("&Undo"), QStringLiteral("UNDO"), CadIconId::Undo);
    addItem(tl("&Redo"), QStringLiteral("REDO"), CadIconId::Redo, undoStack_.canRedo());
    addItem(tl("P&an"), QStringLiteral("PAN"), CadIconId::Pan);
    addItem(tl("Zoo&m"), QStringLiteral("ZOOM"), CadIconId::ZoomExtents);

    menu.addSeparator();
    addItem(tl("&Quick Select..."), QStringLiteral("QSELECT"), CadIconId::QuickSelect);
    addItem(tl("Quick&Calc"), QStringLiteral("QUICKCALC"), CadIconId::Calculator);
    addItem(tl("&AI Chat"), QStringLiteral("AICHAT"), CadIconId::Chat);
    addItem(tl("&Find..."), QStringLiteral("FIND"), CadIconId::FindText);
    addItem(tl("&Options..."), QStringLiteral("OPTIONS"), CadIconId::OptionsCheck);

    menu.exec(globalPos);
}


QAction* MainWindow::addMenuItem(QMenu* menu, const QString& text, const QString& command, std::optional<CadIconId> icon) {
    auto* action = new QAction{text, menu};
    if (icon) {
        action->setIcon(CadIcons::icon(*icon, 16));
        action->setIconVisibleInMenu(true);
    }
    bindCommand(action, command);
    menu->addAction(action);
    return action;
}

void MainWindow::setupMenuBar() {
    auto* mb = new QMenuBar;

    auto* qatWidget = new QWidget;
    auto* qatLayout = new QHBoxLayout{qatWidget};
    qatLayout->setContentsMargins(2, 0, 8, 0);
    qatLayout->setSpacing(2);

    appLogoButton_ = new QToolButton{qatWidget};
    appLogoButton_->setObjectName(QStringLiteral("applicationMenuButton"));
    appLogoButton_->setIcon(CadIcons::icon(CadIconId::AppLogoA, 18));
    appLogoButton_->setIconSize(QSize{18, 18});
    appLogoButton_->setText(QStringLiteral("▾"));
    appLogoButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    appLogoButton_->setToolTip(formatRichToolTip(
        tl("Application Menu"),
        tl("Gives access to tools for managing drawings and files"),
        tl("Click to open the application menu with the list of recent documents, import/export options and program settings."),
        QStringLiteral("MENU")
    ));
    connect(appLogoButton_, &QToolButton::clicked, this, &MainWindow::showApplicationMenu);
    qatLayout->addWidget(appLogoButton_);

    auto addQatBtn = [&](
        CadIconId iconId,
        const QString& title,
        const QString& summary,
        const QString& details,
        const QString& cmd
    ) {
        auto* btn = new QToolButton{qatWidget};
        btn->setIcon(CadIcons::icon(iconId, 16));
        btn->setIconSize(QSize{16, 16});
        btn->setToolTip(formatRichToolTip(title, summary, details, cmd));
        bindCommand(btn, cmd);
        qatLayout->addWidget(btn);
    };

    addQatBtn(
        CadIconId::NewFile,
        tl("New"),
        tl("Creates a new drawing file"),
        tl("Starts an empty 2D document with the default layer 0 and metric units."),
        QStringLiteral("NEW")
    );
    addQatBtn(
        CadIconId::OpenFile,
        tl("Open"),
        tl("Opens an existing drawing file"),
        tl("Loads a drawing in the native JSON format or in the DXF exchange format."),
        QStringLiteral("OPEN")
    );
    addQatBtn(
        CadIconId::SaveFile,
        tl("Save"),
        tl("Saves the current drawing"),
        tl("Saves all changes made in the current document file."),
        QStringLiteral("QSAVE")
    );
    addQatBtn(
        CadIconId::SaveAsFile,
        tl("Save As"),
        tl("Saves a copy of the current drawing under a new name"),
        tl("Lets you choose a new location and file format (JSON or DXF)."),
        QStringLiteral("SAVEAS")
    );
    addQatBtn(
        CadIconId::PlotPrint,
        tl("Plot"),
        tl("Prints the drawing on a plotter, a printer or to a file"),
        tl("Sets up the plot area, scale and plot style table."),
        QStringLiteral("PRINT")
    );
    addQatBtn(
        CadIconId::Undo,
        tl("Undo"),
        tl("Reverses the last editing or drawing operation"),
        tl("Restores the document from before the last command on the UndoStack."),
        QStringLiteral("UNDO")
    );
    addQatBtn(
        CadIconId::Redo,
        tl("Redo"),
        tl("Repeats the command that was undone last"),
        tl("Brings back the effect of the command reversed by UNDO."),
        QStringLiteral("REDO")
    );

    // 1. Plik
    auto* menuPlik = mb->addMenu(tl("&File"));
    addMenuItem(menuPlik, tl("&New..."), QStringLiteral("NEW"), CadIconId::NewFile);
    addMenuItem(menuPlik, tl("&Open..."), QStringLiteral("OPEN"), CadIconId::OpenFile);
    addMenuItem(menuPlik, tl("&Close"), QStringLiteral("CLOSE"));
    menuPlik->addSeparator();
    addMenuItem(menuPlik, tl("&Import..."), QStringLiteral("IMPORT"), CadIconId::FileImport);
    menuPlik->addSeparator();
    addMenuItem(menuPlik, tl("&Save"), QStringLiteral("QSAVE"), CadIconId::SaveFile);
    addMenuItem(menuPlik, tl("Save &As..."), QStringLiteral("SAVEAS"), CadIconId::SaveAsFile);
    addMenuItem(menuPlik, tl("Save &Version..."), QStringLiteral("SAVEVERSION"), CadIconId::FileVersion);
    addMenuItem(menuPlik, tl("Pac&k to Send..."), QStringLiteral("ETRANSMIT"), CadIconId::ETransmit);
    addMenuItem(menuPlik, tl("&Export to PDF..."), QStringLiteral("EXPORTPDF"), CadIconId::FilePdf);
    addMenuItem(menuPlik, tl("Export to D&XF..."), QStringLiteral("EXPORTDXF"), CadIconId::FileDxf);
    addMenuItem(menuPlik, tl("Export to D&WG..."), QStringLiteral("EXPORTDWG"), CadIconId::FileDrawing);
    addMenuItem(menuPlik, tl("Drawing &Recovery..."), QStringLiteral("DRAWINGRECOVERY"));
    menuPlik->addSeparator();
    addMenuItem(menuPlik, tl("Pa&ge Setup Manager..."), QStringLiteral("PAGESETUP"), CadIconId::PageSetup);
    addMenuItem(menuPlik, tl("Plot Pre&view"), QStringLiteral("PREVIEW"), CadIconId::PrintPreview);
    addMenuItem(menuPlik, tl("&Plot..."), QStringLiteral("PRINT"), CadIconId::PlotPrint);
    addMenuItem(menuPlik, tl("All Layouts to P&DF..."), QStringLiteral("PUBLISH"), CadIconId::FileSheets);
    menuPlik->addSeparator();

    auto* narzedziaRysMenu = menuPlik->addMenu(tl("Drawing &Utilities"));
    addMenuItem(narzedziaRysMenu, tl("&Audit..."), QStringLiteral("AUDIT"), CadIconId::FileAudit);
    addMenuItem(narzedziaRysMenu, tl("&Repeated Shapes into Blocks..."), QStringLiteral("REPEATS"), CadIconId::BlockEditor);
    addMenuItem(narzedziaRysMenu, tl("&Compare..."), QStringLiteral("COMPARE"), CadIconId::FileCompare);
    addMenuItem(narzedziaRysMenu, tl("&Purge..."), QStringLiteral("PURGE"), CadIconId::FilePurge);

    addMenuItem(menuPlik, tl("Drawing Propert&ies..."), QStringLiteral("DWGPROPS"), CadIconId::DrawingProps);
    menuPlik->addSeparator();
    auto* recentMenu = menuPlik->addMenu(tl("&Recent Drawings"));
    connect(recentMenu, &QMenu::aboutToShow, this, [this, recentMenu] { populateRecentFilesMenu(recentMenu); });
    menuPlik->addSeparator();
    addMenuItem(menuPlik, tl("E&xit"), QStringLiteral("QUIT"));

    // 2. Edycja
    auto* menuEdycja = mb->addMenu(tl("&Edit"));
    addMenuItem(menuEdycja, tl("&Undo"), QStringLiteral("UNDO"), CadIconId::Undo);
    addMenuItem(menuEdycja, tl("&Redo"), QStringLiteral("REDO"), CadIconId::Redo);
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, tl("Cu&t"), QStringLiteral("CUTCLIP"), CadIconId::Cut);
    addMenuItem(menuEdycja, tl("&Copy"), QStringLiteral("COPYCLIP"), CadIconId::CopyClip);
    addMenuItem(menuEdycja, tl(
        "Copy with &Base Point"), QStringLiteral("COPYBASE"), CadIconId::CopyBase);
    addMenuItem(menuEdycja, tl("&Paste"), QStringLiteral("PASTECLIP"), CadIconId::PasteClip);
    addMenuItem(menuEdycja, tl(
        "Paste as Bloc&k"), QStringLiteral("PASTEBLOCK"), CadIconId::PasteBlock);
    addMenuItem(menuEdycja, tl("Paste to Original Coor&dinates"), QStringLiteral("PASTEORIG"));
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, tl("Cle&ar"), QStringLiteral("ERASE"), CadIconId::ModErase);
    addMenuItem(menuEdycja, tl("Se&lect All"), QStringLiteral("SELECTALL"), CadIconId::SelectAll);
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, tl("&Find..."), QStringLiteral("FIND"), CadIconId::FindText);

    auto* menuWidok = addViewMenu(mb);

    auto* menuWstaw = addInsertMenu(mb);

    // 5. Format
    auto* menuFormat = addFormatMenu(mb);

    // 6. Tools
    auto* menuNarzedzia = addToolsMenu(mb);

    // 7. Rysuj
    auto* menuRysuj = mb->addMenu(tl("&Draw"));

    addMenuItem(menuRysuj, tl("&Line"), QStringLiteral("LINE"), CadIconId::DrawLine);
    addMenuItem(menuRysuj, tl("&Ray"), QStringLiteral("RAY"), CadIconId::DrawRay);
    addMenuItem(menuRysuj, tl("Cons&truction Line"), QStringLiteral("XLINE"), CadIconId::DrawXLine);
    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, tl("&Multiline"), QStringLiteral("MLINE"), CadIconId::DrawMultiline);
    addMenuItem(menuRysuj, tl("&Polyline"), QStringLiteral("PLINE"), CadIconId::DrawPolyline);
    addMenuItem(menuRysuj, tl("Pol&ygon"), QStringLiteral("POLYGON"), CadIconId::DrawPolygon);
    addMenuItem(menuRysuj, tl("Rectan&gle"), QStringLiteral("RECTANG"), CadIconId::DrawRectangle);
    menuRysuj->addSeparator();

    auto* lukSub = menuRysuj->addMenu(tl("&Arc"));
    addMenuItem(lukSub, tl("&3 Point"), QStringLiteral("ARC"), CadIconId::DrawArc);
    // An entry that starts a command in one of its ways.
    const auto addWay = [&](QMenu* menu, const QString& text, const QString& command, auto tools::ToolSettings::* setting, auto way) {
        auto* action = menu->addAction(text);
        // Before bindCommand(), so that the command starts knowing it.
        connect(action, &QAction::triggered, this, [this, setting, way] { canvasWidget_->toolSettings().*setting = way; });
        bindCommand(action, command);
    };
    const auto addArc = [&](const QString& text, tools::ArcWay way) {
        addWay(lukSub, text, QStringLiteral("ARC"), &tools::ToolSettings::arcWay, way);
    };
    addArc(tl("&Start, Center, End"), tools::ArcWay::StartCenterEnd);
    addArc(tl("Start, Center, &Angle"), tools::ArcWay::StartCenterAngle);
    addArc(tl("Start, Center, &Length"), tools::ArcWay::StartCenterLength);
    addArc(tl("Start, &End, Angle"), tools::ArcWay::StartEndAngle);
    addArc(tl("Start, End, &Direction"), tools::ArcWay::StartEndDirection);
    addArc(tl("Start, End, &Radius"), tools::ArcWay::StartEndRadius);
    addArc(tl("&Center, Start, End"), tools::ArcWay::CenterStartEnd);

    auto* okragSub = menuRysuj->addMenu(tl("&Circle"));
    addMenuItem(okragSub, tl("Center, &Radius"), QStringLiteral("CIRCLE"), CadIconId::DrawCircle);
    const auto addCircle = [&](const QString& text, tools::CircleWay way) {
        addWay(okragSub, text, QStringLiteral("CIRCLE"), &tools::ToolSettings::circleWay, way);
    };
    addCircle(tl("Center, &Diameter"), tools::CircleWay::CenterDiameter);
    addCircle(tl("&2 Points"), tools::CircleWay::TwoPoints);
    addCircle(tl("&3 Point"), tools::CircleWay::ThreePoints);
    addCircle(tl("&Tan, Tan, Radius"), tools::CircleWay::TwoTangents);
    addCircle(tl("T&an, Tan, Tan"), tools::CircleWay::ThreeTangents);

    addMenuItem(menuRysuj, tl("&Donut"), QStringLiteral("DONUT"), CadIconId::DrawDonut);
    addMenuItem(menuRysuj, tl("Filled &Quadrilateral"), QStringLiteral("SOLID"), CadIconId::DrawSolid);
    addMenuItem(menuRysuj, tl("Spl&ine"), QStringLiteral("SPLINE"), CadIconId::DrawSpline);

    auto* elipsaSub = menuRysuj->addMenu(tl("&Ellipse"));
    addMenuItem(elipsaSub, tl("&Center"), QStringLiteral("ELC"), CadIconId::DrawEllipse);
    addMenuItem(elipsaSub, tl("&Axis, End"), QStringLiteral("ELLIPSE"));
    addMenuItem(elipsaSub, tl("&Arc"), QStringLiteral("ELA"), CadIconId::DrawEllipseArc);

    auto* blokSub = menuRysuj->addMenu(tl("Bloc&k"));
    addMenuItem(blokSub, tl("&Make..."), QStringLiteral("BLOCK"), CadIconId::DrawMakeBlock);
    addMenuItem(blokSub, tl("&Write to File..."), QStringLiteral("WBLOCK"), CadIconId::DrawMakeBlock);
    addMenuItem(blokSub, tl("&Edit Content"), QStringLiteral("BEDIT"), CadIconId::BlockEditor);
    addMenuItem(blokSub, tl("Block Para&meter"), QStringLiteral("BPARAMETER"), CadIconId::BlockEditor);
    addMenuItem(blokSub, tl("Block &Action"), QStringLiteral("BACTION"), CadIconId::BlockEditor);
    addMenuItem(blokSub, tl("Block Parame&ters..."), QStringLiteral("BLOCKPARAMETERS"), CadIconId::BlockEditor);
    addMenuItem(blokSub, tl("Table of Pr&operties..."), QStringLiteral("BLOOKUPTABLE"), CadIconId::BlockEditor);
    addMenuItem(blokSub, tl("Looks of the Bloc&k..."), QStringLiteral("BVSTATE"), CadIconId::BlockEditor);
    addMenuItem(blokSub, tl("Manage &Blocks..."), QStringLiteral("BLOCKS"), CadIconId::DrawInsertBlock);
    addMenuItem(blokSub, tl("Save &Package..."), QStringLiteral("PACKAGE"), CadIconId::Library);
    addMenuItem(blokSub, tl("&Define Attribute"), QStringLiteral("ATTDEF"));

    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, tl("Ta&ble..."), QStringLiteral("TABLE"), CadIconId::DrawTable);

    auto* punktSub = menuRysuj->addMenu(tl("Poin&t"));
    addMenuItem(punktSub, tl("&Single Point"), QStringLiteral("POINT"), CadIconId::DrawPoint);
    addMenuItem(punktSub, tl("&Multiple Points"), QStringLiteral("MULTIPLE"), CadIconId::DrawPoint);
    addMenuItem(punktSub, tl("&Divide"), QStringLiteral("DIVIDE"), CadIconId::DrawPoint);
    addMenuItem(punktSub, tl("M&easure"), QStringLiteral("MEASURE"), CadIconId::DrawPoint);

    addMenuItem(menuRysuj, tl("&Hatch..."), QStringLiteral("HATCH"), CadIconId::DrawHatch);
    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, tl("Gradie&nt..."), QStringLiteral("GRADIENT"), CadIconId::DrawGradient);
    addMenuItem(menuRysuj, tl("&Boundary"), QStringLiteral("BOUNDARY"), CadIconId::DrawBoundary);
    addMenuItem(menuRysuj, tl("Slo&pe"), QStringLiteral("SLOPE"), CadIconId::DrawSlope);
    addMenuItem(menuRysuj, tl("Regio&n"), QStringLiteral("REGION"), CadIconId::DrawRegion);
    addMenuItem(menuRysuj, tl("&Wipeout"), QStringLiteral("WIPEOUT"), CadIconId::DrawWipeout);
    addMenuItem(menuRysuj, tl("Re&vision Cloud"), QStringLiteral("REVCLOUD"), CadIconId::DrawRevCloud);
    menuRysuj->addSeparator();

    auto* tekstSub = menuRysuj->addMenu(tl("Te&xt"));
    addMenuItem(tekstSub, tl("&Multiline Text..."), QStringLiteral("MTEXT"), CadIconId::DrawMText);
    addMenuItem(tekstSub, tl("&Single Line Text"), QStringLiteral("TEXT"));
    addMenuItem(tekstSub, tl("&Field..."), QStringLiteral("FIELD"), CadIconId::DrawField);
    addMenuItem(tekstSub, tl("&Update Fields"), QStringLiteral("UPDATEFIELD"));

    // 8. Wymiar
    auto* menuWymiar = mb->addMenu(tl("Dime&nsion"));
    addMenuItem(menuWymiar, tl("&Quick Dimension"), QStringLiteral("QDIM"), CadIconId::DimQuick);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("Pic&ked Object"), QStringLiteral("DIM"), CadIconId::DimLinear);
    addMenuItem(menuWymiar, tl("&Linear"), QStringLiteral("DIMLINEAR"), CadIconId::DimLinear);
    addMenuItem(menuWymiar, tl("Ali&gned"), QStringLiteral("DIMALIGNED"), CadIconId::DimAligned);
    addMenuItem(menuWymiar, tl("Arc Lengt&h"), QStringLiteral("DIMARC"), CadIconId::DimArcLength);
    addMenuItem(menuWymiar, tl("&Ordinate"), QStringLiteral("DIMORDINATE"), CadIconId::DimOrdinate);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("&Radius"), QStringLiteral("DIMRADIUS"), CadIconId::DimRadius);
    addMenuItem(menuWymiar, tl("Radius with a &Jog"), QStringLiteral("DIMJOGGED"), CadIconId::DimJogged);
    addMenuItem(menuWymiar, tl("&Diameter"), QStringLiteral("DIMDIAMETER"), CadIconId::DimDiameter);
    addMenuItem(menuWymiar, tl("&Angular"), QStringLiteral("DIMANGULAR"), CadIconId::DimAngular);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("&Base"), QStringLiteral("DIMBASELINE"), CadIconId::DimBaseline);
    addMenuItem(menuWymiar, tl("&Continue"), QStringLiteral("DIMCONTINUE"), CadIconId::DimContinue);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("Dimension &Space"), QStringLiteral("DIMSPACE"), CadIconId::DimSpace);
    addMenuItem(menuWymiar, tl("Dimension Brea&k"), QStringLiteral("DIMBREAK"), CadIconId::DimBreak);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("Multilead&er"), QStringLiteral("MLEADER"), CadIconId::MLeaderStyle);
    addMenuItem(menuWymiar, tl("Center &Mark"), QStringLiteral("DIMCENTER"), CadIconId::DimCenterMark);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("Obli&que"), QStringLiteral("DIMOBLIQUE"), CadIconId::DimOblique);

    auto* polTekstuSub = menuWymiar->addMenu(tl("Te&xt Position"));
    addMenuItem(polTekstuSub, tl("&Home"), QStringLiteral("DIMTEXTHOME"), CadIconId::DimTextHome);
    addMenuItem(polTekstuSub, tl("&Angle"), QStringLiteral("DIMTEXTANGLE"), CadIconId::DimTextAngle);
    polTekstuSub->addSeparator();
    addMenuItem(polTekstuSub, tl("L&eft"), QStringLiteral("DIMTEXTLEFT"), CadIconId::DimTextLeft);
    addMenuItem(polTekstuSub, tl("Ce&nter"), QStringLiteral("DIMTEXTCENTER"), CadIconId::DimTextCenter);
    addMenuItem(polTekstuSub, tl("R&ight"), QStringLiteral("DIMTEXTRIGHT"), CadIconId::DimTextRight);

    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("Dimension &Style..."), QStringLiteral("DIMSTYLE"), CadIconId::DimStyle);
    addMenuItem(menuWymiar, tl("&Update"), QStringLiteral("DIMUPDATE"), CadIconId::DimUpdate);
    addMenuItem(menuWymiar, tl("Reassociate Dime&nsion"), QStringLiteral("DIMREASSOCIATE"), CadIconId::DimReassociate);
    addMenuItem(menuWymiar, tl("De&tach Dimension"), QStringLiteral("DIMDISASSOCIATE"));

    // 9. Zmiana
    auto* menuZmiana = addModifyMenu(mb);

    // Parametryczne
    auto* menuParametric = mb->addMenu(tl("Para&metric"));
    addMenuItem(menuParametric, tl("&Geometric Constraint"), QStringLiteral("GEOMCONSTRAINT"), CadIconId::BlockEditor);
    auto* kindsSub = menuParametric->addMenu(tl("&Kinds of Constraints"));
    addConstraintKinds(*kindsSub);
    kindsSub->menuAction()->setProperty("pongoCommand", QStringLiteral("GEOMCONSTRAINT")); // needs a drawing too
    kindsSub->menuAction()->setEnabled(isCommandUsable(QStringLiteral("GEOMCONSTRAINT")));
    addMenuItem(menuParametric, tl("&Automatic Constraints"), QStringLiteral("AUTOCONSTRAIN"), CadIconId::BlockEditor);
    addMenuItem(menuParametric, tl("&Show or Hide Signs"), QStringLiteral("CONSTRAINTBAR"));
    menuParametric->addSeparator();
    addMenuItem(menuParametric, tl("&Dimension That Sets the Shape"), QStringLiteral("DIMCONSTRAINT"), CadIconId::BlockEditor);
    addMenuItem(menuParametric, tl("&Parameters..."), QStringLiteral("PARAMETERS"), CadIconId::BlockEditor);
    menuParametric->addSeparator();
    addMenuItem(menuParametric, tl("&Remove from Selected"), QStringLiteral("DELCONSTRAINT"));

    auto* menuMapa = addMapMenu(mb);

    // 10. Okno
    auto* menuOkno = mb->addMenu(tl("&Window"));
    addMenuItem(menuOkno, tl("&Close"), QStringLiteral("CLOSE"));
    addMenuItem(menuOkno, tl("C&lose All"), QStringLiteral("CLOSEALL"));
    menuOkno->addSeparator();

    auto* zablokujPolSub = menuOkno->addMenu(tl("Loc&k Location"));
    populateLockPositionSubmenu(zablokujPolSub, false);
    connect(menuOkno->addAction(tl("Restore the Default Layout")), &QAction::triggered, this, &MainWindow::restoreDefaultArrangement);

    menuOkno->addSeparator();
    const auto tile = [&](const QString& text, const char* command, Qt::Orientation way) {
        auto* action = addMenuItem(menuOkno, text, QLatin1String{command});
        action->setCheckable(true);
        connect(menuOkno, &QMenu::aboutToShow, action, [this, action, way] {
            action->setChecked(tiling_ == way);
            action->setEnabled(drawings_.size() > 1);
        });
    };
    tile(tl("Two Drawings &Side by Side"), "TILEVERTICAL", Qt::Horizontal);
    tile(tl("Two Drawings One &Above the Other"), "TILEHORIZONTAL", Qt::Vertical);
    menuOkno->addSeparator();

    connect(menuOkno, &QMenu::aboutToShow, this, [this, menuOkno] {
        qDeleteAll(std::exchange(windowListActions_, {}));
        const auto before = menuOkno->actions();
        fillDrawingList(menuOkno);
        windowListActions_ = menuOkno->actions().mid(before.size());
    });
    // 11. Pomoc
    auto* menuPomoc = mb->addMenu(tl("Hel&p"));

    drawingOnlyMenuActions_ = {
        menuEdycja->menuAction(),
        menuWidok->menuAction(),
        menuWstaw->menuAction(),
        menuMapa->menuAction(),
        menuFormat->menuAction(),
        menuNarzedzia->menuAction(),
        menuRysuj->menuAction(),
        menuWymiar->menuAction(),
        menuZmiana->menuAction(),
        menuParametric->menuAction()
    };
    addMenuItem(menuPomoc, tl("&Help"), QStringLiteral("HELP"), CadIconId::HelpQuestion);
    addMenuItem(menuPomoc, tl("&Search Everywhere..."), QStringLiteral("SEARCH"), CadIconId::SearchMagnifier);
    addMenuItem(menuPomoc, tl("&Keyboard Shortcuts"), QStringLiteral("SHORTCUTS"));
    menuPomoc->addSeparator();
    addMenuItem(menuPomoc, tl("Report a &Bug"), QStringLiteral("REPORTBUG"));
    menuPomoc->addSeparator();
    addMenuItem(menuPomoc, tl("&About"), QStringLiteral("ABOUT"));

    // =========================================================================
    // Title bar: Collapsible Search Box (▸ [Type a keyword or phrase] 🔍) + '? ▾' Help Dropdown
    // (1:1 as in Screenshots 3 & 4!)
    // =========================================================================
    auto* rightCorner = new QWidget;
    auto* rightLayout = new QHBoxLayout{rightCorner};
    rightLayout->setContentsMargins(4, 1, 6, 1);
    rightLayout->setSpacing(2);

    searchCollapseBtn_ = new QToolButton{rightCorner};
    searchCollapseBtn_->setText(QStringLiteral("▸"));
    searchCollapseBtn_->setFixedSize(16, 20);
    searchCollapseBtn_->setToolTip(tl("Collapse / expand the search box"));
    searchCollapseBtn_->setStyleSheet(Theme::css(QStringLiteral(
        "QToolButton { color: #ced0d6; border: none; font-size: 11px; }"
        "QToolButton:hover { color: #ffffff; }"
    )));
    rightLayout->addWidget(searchCollapseBtn_);

    searchEdit_ = new QLineEdit{rightCorner};
    searchEdit_->setPlaceholderText(tl("Type a keyword or phrase"));
    searchEdit_->setFixedWidth(185);
    searchEdit_->setFixedHeight(20);
    searchEdit_->setStyleSheet(Theme::css(QStringLiteral(
        "QLineEdit {"
        "  background-color: #2b2d30;"
        "  color: #dfe1e5;"
        "  border: 1px solid #5a5d63;"
        "  padding: 1px 6px;"
        "  font-style: italic;"
        "  font-size: 11px;"
        "}"
    )));
    searchEdit_->setObjectName(QStringLiteral("menuHelpSearch"));
    searchEdit_->setToolTip(tl("Search Help"));
    connect(searchEdit_, &QLineEdit::returnPressed, this, [this] { searchHelp(searchEdit_->text()); });
    rightLayout->addWidget(searchEdit_);

    connect(searchCollapseBtn_, &QToolButton::clicked, this, [this]() {
        if (!searchEdit_) {
            return;
        }
        const bool nextVisible = !searchEdit_->isVisible();
        searchEdit_->setVisible(nextVisible);
        searchCollapseBtn_->setText(nextVisible ? QStringLiteral("▸") : QStringLiteral("◂"));
    });

    auto* searchMagBtn = new QToolButton{rightCorner};
    searchMagBtn->setIcon(CadIcons::icon(CadIconId::SearchMagnifier, 16));
    searchMagBtn->setIconSize(QSize{16, 16});
    searchMagBtn->setToolTip(tl("Search Help"));
    bindCommand(searchMagBtn, QStringLiteral("HELP"));
    rightLayout->addWidget(searchMagBtn);

    auto* sepLine = new QFrame{rightCorner};
    sepLine->setFrameShape(QFrame::VLine);
    sepLine->setFixedHeight(16);
    sepLine->setStyleSheet(Theme::css(QStringLiteral("color: #4e5157; margin: 0 4px;")));
    rightLayout->addWidget(sepLine);

    helpDropdownButton_ = new QToolButton{rightCorner};
    helpDropdownButton_->setIcon(CadIcons::icon(CadIconId::HelpQuestion, 16));
    helpDropdownButton_->setIconSize(QSize{16, 16});
    helpDropdownButton_->setText(QStringLiteral("▾"));
    helpDropdownButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    helpDropdownButton_->setToolTip(formatRichToolTip(
        tl("Help"),
        tl("PongoCAD help menu"),
        tl("Descriptions of commands, language packs and the performance analyzer."),
        QStringLiteral("HELP")
    ));
    connect(helpDropdownButton_, &QToolButton::clicked, this, &MainWindow::showHelpDropdownMenu);
    rightLayout->addWidget(helpDropdownButton_);

    auto* top = new QWidget{this};
    auto* rows = new QVBoxLayout{top};
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(0);
    titleBar_ = new TitleBar{*this, qatWidget, rightCorner};
    rows->addWidget(titleBar_);
    rows->addWidget(mb);
    setMenuWidget(top);
}

bool MainWindow::nativeEvent(const QByteArray& type, void* message, qintptr* result) {
    if (const auto answer = titleBar_ != nullptr ? titleBar_->frameAnswer(message) : std::nullopt) {
        *result = *answer;
        return true;
    }
    return QMainWindow::nativeEvent(type, message, result);
}


} // namespace pongocad::ui
