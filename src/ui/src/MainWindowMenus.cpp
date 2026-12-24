// MainWindow: menu bar, application menu and context menus.

#include <microcad/ui/MainWindow.hpp>

#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/CanvasWidget.hpp>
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

namespace microcad::ui {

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
    // show the flat list of all 38 AutoCAD toolbars + separator + Lock Location > + Customize...
    // (1:1 as in Screenshot 2).
    // When user right-clicks on empty toolbar space/handle, show the compact 3-item menu (AutoCAD >).
    if (toolbar->actionAt(localPos) != nullptr) {
        QMenu menu{this};
        populateAutoCadToolbarsSubmenu(&menu);
        menu.addSeparator();
        auto* lockSub = menu.addMenu(tl("Lock Location"));
        populateLockPositionSubmenu(lockSub, true);
        auto* customizeAct = menu.addAction(tl("Customize..."));
        bindCommand(customizeAct, QStringLiteral("TOOLBAR"));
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
        QToolBar* bar{nullptr};
    };

    const std::vector<ToolbarEntry> entries{
        {tl("Camera Adjustment"), nullptr},
        {tl("Solid Editing"), nullptr},
        {tl("Refedit"), nullptr},
        {tl("Object Snap"), nullptr},
        {tl("UCS"), ucsToolbar_},
        {tl("UCS II"), nullptr},
        {tl("Modeling"), nullptr},
        {tl("3D Navigation"), nullptr},
        {tl("Workspaces"), workspacesToolbar_},
        {tl("Reference"), nullptr},
        {tl("Mapping"), nullptr},
        {tl("Orbit"), nullptr},
        {tl("Draw Order"), drawOrderToolbar_},
        {tl("Render"), nullptr},
        {tl("Draw"), drawToolbar_},
        {tl("Viewports"), nullptr},
        {tl("Walk and Fly"), nullptr},
        {QStringLiteral("Standard"), standardToolbar_},
        {tl("Standard Annotation"), nullptr},
        {tl("CAD Standards"), nullptr},
        {tl("Styles"), stylesToolbar_},
        {tl("Visual Styles"), nullptr},
        {tl("Lights"), nullptr},
        {tl("Text"), nullptr},
        {tl("Layouts"), nullptr},
        {tl("Layers"), layersToolbar_},
        {tl("Layers II"), nullptr},
        {QStringLiteral("Web"), nullptr},
        {tl("View"), nullptr},
        {tl("Multileader"), nullptr},
        {tl("Properties"), propertiesToolbar_},
        {tl("Insert"), nullptr},
        {tl("Dimension"), nullptr},
        {tl("Inquiry"), nullptr},
        {tl("Modify II"), nullptr},
        {tl("Modify"), modifyToolbar_},
        {tl("Find Text"), nullptr},
        {QStringLiteral("Zoom"), nullptr}
    };

    for (const auto& entry : entries) {
        if (entry.bar != nullptr) {
            QAction* toggleAct = entry.bar->toggleViewAction();
            toggleAct->setText(entry.name);
            autoCadMenu->addAction(toggleAct);
        } else {
            auto* dummyAct = autoCadMenu->addAction(entry.name);
            dummyAct->setCheckable(true);
            dummyAct->setChecked(false);
            bindCommand(dummyAct, QStringLiteral("TOOLBAR_") + entry.name.toUpper());
        }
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
        workspacesToolbar_,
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

    auto* customizeAct = menu->addAction(tl("Customize..."));
    bindCommand(customizeAct, QStringLiteral("TOOLBAR"));

    return menu;
}

void MainWindow::showHelpDropdownMenu() {
    // Dark Help dropdown menu under '? ▾' button (1:1 as in Screenshot 3)
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());

    auto addItem = [&](const QString& text, const QString& cmd) {
        auto* act = menu.addAction(text);
        bindCommand(act, cmd);
    };

    addItem(tl("Help"), QStringLiteral("HELP"));
    menu.addSeparator();
    addItem(tl("Send Feedback"), QStringLiteral("FEEDBACK"));
    addItem(tl("Download Language Packs"), QStringLiteral("LANGUAGEPACKS"));
    addItem(tl("Performance Analyzer"), QStringLiteral("PERFANALYZER"));
    menu.addSeparator();
    addItem(tl("Privacy Settings..."), QStringLiteral("PRIVACY"));
    menu.addSeparator();
    addItem(tl("About MicroCAD"), QStringLiteral("ABOUT"));

    if (helpDropdownButton_) {
        closeWithButton(menu, *helpDropdownButton_);
        menu.exec(helpDropdownButton_->mapToGlobal(QPoint{0, helpDropdownButton_->height()}));
    }
}

void MainWindow::showLayoutTabsMenu(const QPoint& globalPos, const QWidget* button) {
    // Dark popup menu for bottom-left Model / Layout1 / Layout2 bar (1:1 as in Screenshot 1)
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());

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
    addItem(tl("Pag&e Setup Manager..."), QStringLiteral("PAGESETUP"), CadIconId::PageSetup);
    addItem(tl("Select &All Layouts"), QStringLiteral("SELECTLAYOUTS"), CadIconId::OptionsCheck);
    addItem(tl("Publis&h Selected Layouts..."), QStringLiteral("PUBLISH"), CadIconId::PlotPrint, false);
    menu.addSeparator();
    addItem(tl("Dock Ab&ove Status Bar"), QStringLiteral("LAYOUTABOVEBAR"), CadIconId::SetByLayer);
    addItem(tl("•  Dock Inline with Status Bar"), QStringLiteral("LAYOUTINBAR"), CadIconId::SetByLayer, true, true);
    menu.addSeparator();

    if (currentLayout() != nullptr) {
        auto* remove = menu.addAction(tl("&Delete Layout"));
        connect(remove, &QAction::triggered, this, &MainWindow::removeCurrentLayout);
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
            menu.addSeparator();
        } else if (entity != nullptr && std::holds_alternative<core::geometry::Table>(entity->geometry)) {
            addItem(tl("Edit &Table..."), QStringLiteral("TABLEDIT"), CadIconId::DrawTable);
            menu.addSeparator();
        } else if (entity != nullptr && std::holds_alternative<core::geometry::Text>(entity->geometry)) {
            addItem(tl("Edit Te&xt..."), QStringLiteral("TEXTEDIT"), CadIconId::DrawMText);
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

    menu.addSeparator();
    addItem(tl("&Undo Pan and Zoom"), QStringLiteral("UNDO"), CadIconId::Undo);
    addItem(tl("&Redo"), QStringLiteral("REDO"), CadIconId::Redo, false);
    addItem(tl("P&an"), QStringLiteral("PAN"), CadIconId::Pan);
    addItem(tl("Zoo&m"), QStringLiteral("ZOOM"), CadIconId::ZoomRealtime);
    addItem(QStringLiteral("&SteeringWheels"), QStringLiteral("NAVWHEEL"), CadIconId::SteeringWheels);

    menu.addSeparator();
    auto* rejSub = menu.addMenu(tl("Action Recor&der"));
    auto* recAct = rejSub->addAction(tl("&Record"));
    bindCommand(recAct, QStringLiteral("ACTRECORD"));

    menu.addSeparator();
    addItem(tl("&Quick Select..."), QStringLiteral("QSELECT"), CadIconId::QuickSelect);
    addItem(tl("Quick&Calc"), QStringLiteral("QUICKCALC"), CadIconId::Calculator);
    addItem(tl("&AI Chat"), QStringLiteral("AICHAT"), CadIconId::Chat);
    addItem(tl("&Find..."), QStringLiteral("FIND"), CadIconId::FindText);
    addItem(tl("&Options..."), QStringLiteral("OPTIONS"), CadIconId::OptionsCheck);

    menu.exec(globalPos);
}


void MainWindow::showApplicationMenu() {
    auto* popup = new QDialog{this, Qt::Popup | Qt::FramelessWindowHint};
    popup->setAttribute(Qt::WA_DeleteOnClose, true);
    popup->setObjectName(QStringLiteral("applicationMenu"));
    popup->setFixedSize(620, 560);
    popup->setStyleSheet(QStringLiteral(
        "QDialog { background-color: #393b40; border: 1px solid #5a5d63; }"
        "QLabel { color: #dfe1e5; font-family: 'Segoe UI', sans-serif; }"
    ));

    auto* mainLayout = new QVBoxLayout{popup};
    mainLayout->setContentsMargins(6, 6, 6, 6);
    mainLayout->setSpacing(6);

    auto* topSearchRow = new QHBoxLayout{};
    topSearchRow->addStretch();
    auto* searchEdit = new QLineEdit{popup};
    searchEdit->setPlaceholderText(tl("Search commands..."));
    searchEdit->setFixedSize(410, 26);
    searchEdit->setStyleSheet(QStringLiteral(
        "QLineEdit {"
        "  background-color: #393b40;"
        "  color: #ffffff;"
        "  border: 1px solid #3574f0;"
        "  padding: 2px 8px;"
        "  font-size: 12px;"
        "}"
    ));
    topSearchRow->addWidget(searchEdit);
    mainLayout->addLayout(topSearchRow);

    auto* centerFrame = new QFrame{popup};
    centerFrame->setStyleSheet(QStringLiteral("QFrame { border: 1px solid #4e5157; }"));
    auto* colsLayout = new QHBoxLayout{centerFrame};
    colsLayout->setContentsMargins(0, 0, 0, 0);
    colsLayout->setSpacing(0);

    auto* leftCol = new QWidget{centerFrame};
    leftCol->setFixedWidth(185);
    leftCol->setStyleSheet(QStringLiteral("background-color: #2b2d30; border-right: 1px solid #4e5157;"));
    auto* leftLayout = new QVBoxLayout{leftCol};
    leftLayout->setContentsMargins(4, 8, 4, 8);
    leftLayout->setSpacing(2);

    auto addAppMenuRow = [&](CadIconId iconId, const QString& label, const QString& cmd, bool hasSubArrow) {
        auto* btn = new QToolButton{leftCol};
        btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btn->setIcon(CadIcons::icon(iconId, 28));
        btn->setIconSize(QSize{28, 28});
        btn->setText(hasSubArrow ? QStringLiteral("  %1   ▸").arg(label) : QStringLiteral("  %1").arg(label));
        btn->setFixedHeight(38);
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        btn->setStyleSheet(QStringLiteral(
            "QToolButton {"
            "  background: transparent; color: #dfe1e5; border: none;"
            "  text-align: left; padding-left: 6px; font-size: 12px;"
            "}"
            "QToolButton:hover { background-color: #43454a; color: #ffffff; }"
        ));
        connect(btn, &QToolButton::clicked, popup, &QWidget::close);
        bindCommand(btn, cmd);
        leftLayout->addWidget(btn);
    };

    addAppMenuRow(CadIconId::NewFile, tl("New"), QStringLiteral("NEW"), true);
    addAppMenuRow(CadIconId::OpenFile, tl("Open"), QStringLiteral("OPEN"), true);
    addAppMenuRow(CadIconId::SaveFile, tl("Save"), QStringLiteral("QSAVE"), false);
    addAppMenuRow(CadIconId::SaveAsFile, tl("Save As"), QStringLiteral("SAVEAS"), true);
    addAppMenuRow(CadIconId::DwgRef, tl("Import"), QStringLiteral("IMPORT"), true);
    addAppMenuRow(CadIconId::ExportFile, tl("Export"), QStringLiteral("EXPORTPDF"), true);

    auto* sep1 = new QFrame{leftCol};
    sep1->setFrameShape(QFrame::HLine);
    sep1->setStyleSheet(QStringLiteral("color: #4e5157;"));
    leftLayout->addWidget(sep1);

    addAppMenuRow(CadIconId::Publish, tl("Publish"), QStringLiteral("PUBLISH"), true);
    addAppMenuRow(CadIconId::PlotPrint, tl("Plot"), QStringLiteral("PRINT"), true);
    addAppMenuRow(CadIconId::DrawingProps, tl("Drawing\n  Utilities"), QStringLiteral("DWGUTILITIES"), true);

    auto* sep2 = new QFrame{leftCol};
    sep2->setFrameShape(QFrame::HLine);
    sep2->setStyleSheet(QStringLiteral("color: #4e5157;"));
    leftLayout->addWidget(sep2);

    addAppMenuRow(CadIconId::LayerDelete, tl("Close"), QStringLiteral("CLOSE"), true);
    leftLayout->addStretch();

    auto* rightCol = new QWidget{centerFrame};
    rightCol->setStyleSheet(QStringLiteral("background-color: #393b40; border: none;"));
    auto* rightLayout = new QVBoxLayout{rightCol};
    rightLayout->setContentsMargins(14, 12, 14, 12);
    rightLayout->setSpacing(8);

    auto* headerLabel = new QLabel{tl("📄  Recent Documents"), rightCol};
    headerLabel->setStyleSheet(QStringLiteral("font-size: 12px; font-weight: bold; color: #dfe1e5;"));
    rightLayout->addWidget(headerLabel);

    auto* subHeaderLabel = new QLabel{tl("By Ordered List ▾"), rightCol};
    subHeaderLabel->setStyleSheet(QStringLiteral("font-size: 11px; color: #b4b8bf; margin-bottom: 6px;"));
    rightLayout->addWidget(subHeaderLabel);

    const QStringList recentFiles = recentFiles_.paths();

    for (const QString& fileName : recentFiles) {
        auto* rowBtn = new QToolButton{rightCol};
        rowBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        rowBtn->setIcon(CadIcons::icon(CadIconId::DwgRef, 20));
        rowBtn->setIconSize(QSize{20, 20});
        rowBtn->setText(QStringLiteral("  %1").arg(QFileInfo{fileName}.fileName()));
        rowBtn->setToolTip(QDir::toNativeSeparators(fileName));
        rowBtn->setFixedHeight(28);
        rowBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        rowBtn->setStyleSheet(QStringLiteral(
            "QToolButton { background: transparent; color: #dfe1e5; border: none; text-align: left; font-size: 12px; }"
            "QToolButton:hover { background-color: #4e5157; color: #ffffff; }"
        ));
        connect(rowBtn, &QToolButton::clicked, popup, [this, popup, fileName]() {
            popup->close();
            openDrawingFile(fileName);
        });
        rightLayout->addWidget(rowBtn);
    }
    rightLayout->addStretch();

    colsLayout->addWidget(leftCol);
    colsLayout->addWidget(rightCol, 1);
    mainLayout->addWidget(centerFrame, 1);

    auto* bottomRow = new QHBoxLayout{};
    bottomRow->addStretch();

    const QString bottomBtnStyle = QStringLiteral(
        "QPushButton {"
        "  background-color: #43454a; color: #dfe1e5; border: 1px solid #6f737a;"
        "  padding: 4px 12px; font-size: 12px;"
        "}"
        "QPushButton:hover { background-color: #4e5157; border: 1px solid #9da0a8; }"
    );

    auto* optionsBtn = new QPushButton{tl("Options"), popup};
    optionsBtn->setStyleSheet(bottomBtnStyle);
    connect(optionsBtn, &QPushButton::clicked, popup, &QWidget::close);
    bindCommand(optionsBtn, QStringLiteral("OPTIONS"));

    auto* exitBtn = new QPushButton{tl("Exit MicroCAD"), popup};
    exitBtn->setStyleSheet(bottomBtnStyle);
    connect(exitBtn, &QPushButton::clicked, this, [this, popup]() {
        popup->close();
        close();
    });

    bottomRow->addWidget(optionsBtn);
    bottomRow->addWidget(exitBtn);
    mainLayout->addLayout(bottomRow);

    if (appLogoButton_) {
        closeWithButton(*popup, *appLogoButton_);
        popup->move(appLogoButton_->mapToGlobal(QPoint{0, appLogoButton_->height()}));
    }
    popup->show();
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

    auto addMenuItem = [this](
        QMenu* menu,
        const QString& text,
        const QString& cmd,
        std::optional<CadIconId> iconId = std::nullopt,
        bool enabled = true
    ) -> QAction* {
        auto* act = new QAction{text, menu};
        if (iconId.has_value()) {
            act->setIcon(CadIcons::icon(*iconId, 16));
            act->setIconVisibleInMenu(true);
        }
        act->setEnabled(enabled);
        bindCommand(act, cmd);
        menu->addAction(act);
        return act;
    };

    // 1. Plik
    auto* menuPlik = mb->addMenu(tl("&File"));
    addMenuItem(menuPlik, tl("&New..."), QStringLiteral("NEW"), CadIconId::NewFile);
    addMenuItem(menuPlik, tl("Ne&w Sheet Set..."), QStringLiteral("NEWSHEETSET"));
    addMenuItem(menuPlik, tl("&Open..."), QStringLiteral("OPEN"), CadIconId::OpenFile);
    addMenuItem(menuPlik, tl("Open S&heet Set..."), QStringLiteral("OPENSHEETSET"));
    addMenuItem(menuPlik, tl("Load Mar&kup Set..."), QStringLiteral("OPENDWFMARKUP"), CadIconId::MarkupSet);
    addMenuItem(menuPlik, tl("&Close"), QStringLiteral("CLOSE"));
    addMenuItem(menuPlik, tl("&Partial Load"), QStringLiteral("PARTIALOAD"), std::nullopt, false);
    menuPlik->addSeparator();
    addMenuItem(menuPlik, tl("&Import..."), QStringLiteral("IMPORT"));
    menuPlik->addSeparator();
    addMenuItem(menuPlik, tl("&Save"), QStringLiteral("QSAVE"), CadIconId::SaveFile);
    addMenuItem(menuPlik, tl("Save &As..."), QStringLiteral("SAVEAS"), CadIconId::SaveAsFile);
    addMenuItem(menuPlik, QStringLiteral("e&Transmit..."), QStringLiteral("ETRANSMIT"), CadIconId::ETransmit);
    addMenuItem(menuPlik, tl("Publish to &Web..."), QStringLiteral("PUBLISHTOWEB"), CadIconId::PublishWeb);
    addMenuItem(menuPlik, tl("&Export..."), QStringLiteral("EXPORTPDF"), CadIconId::ExportFile);
    addMenuItem(menuPlik, tl("Export La&yout to Model..."), QStringLiteral("EXPORTLAYOUT"), CadIconId::ExportLayout, false);
    menuPlik->addSeparator();
    addMenuItem(menuPlik, tl("Pa&ge Setup Manager..."), QStringLiteral("PAGESETUP"), CadIconId::PageSetup);
    addMenuItem(menuPlik, tl("Plotter &Manager..."), QStringLiteral("PLOTTERMANAGER"), CadIconId::PlotterMgr);
    addMenuItem(menuPlik, tl("Plot St&yle Manager..."), QStringLiteral("STYLESMANAGER"), CadIconId::PlotStyleMgr);
    addMenuItem(menuPlik, tl("Plot Pre&view"), QStringLiteral("PREVIEW"), CadIconId::PrintPreview);
    addMenuItem(menuPlik, tl("&Plot..."), QStringLiteral("PRINT"), CadIconId::PlotPrint);
    addMenuItem(menuPlik, tl("Pu&blish..."), QStringLiteral("PUBLISH"), CadIconId::Publish);
    addMenuItem(menuPlik, tl("View Plot and Publish Details..."), QStringLiteral("VIEWPLOTDETAILS"), CadIconId::PublishDetails);
    menuPlik->addSeparator();

    auto* narzedziaRysMenu = menuPlik->addMenu(tl("Drawing &Utilities"));
    addMenuItem(narzedziaRysMenu, tl("&Audit"), QStringLiteral("AUDIT"));
    addMenuItem(narzedziaRysMenu, tl("&Recover..."), QStringLiteral("RECOVER"));
    addMenuItem(narzedziaRysMenu, tl("Recover Drawing with &Xrefs..."), QStringLiteral("RECOVERALL"));
    addMenuItem(narzedziaRysMenu, tl("&Drawing Recovery Manager..."), QStringLiteral("DRAWINGRECOVERY"));
    addMenuItem(narzedziaRysMenu, tl("&Purge..."), QStringLiteral("PURGE"));

    addMenuItem(menuPlik, tl("Sen&d..."), QStringLiteral("EMAIL"));
    addMenuItem(menuPlik, tl("Drawing Propert&ies..."), QStringLiteral("DWGPROPS"), CadIconId::DrawingProps);
    menuPlik->addSeparator();
    auto* recentMenu = menuPlik->addMenu(tl("&Recent Drawings"));
    connect(recentMenu, &QMenu::aboutToShow, this, [this, recentMenu] { populateRecentFilesMenu(recentMenu); });
    menuPlik->addSeparator();
    addMenuItem(menuPlik, tl("E&xit"), QStringLiteral("QUIT"));

    // 2. Edycja
    auto* menuEdycja = mb->addMenu(tl("&Edit"));
    addMenuItem(menuEdycja, tl("&Undo Pan and Zoom"), QStringLiteral("UNDO"), CadIconId::Undo);
    addMenuItem(menuEdycja, tl("&Redo"), QStringLiteral("REDO"), CadIconId::Redo, false);
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, tl("Cu&t"), QStringLiteral("CUTCLIP"), CadIconId::Cut);
    addMenuItem(menuEdycja, tl("&Copy"), QStringLiteral("COPYCLIP"), CadIconId::CopyClip);
    addMenuItem(menuEdycja, tl(
        "Copy with &Base Point"), QStringLiteral("COPYBASE"), CadIconId::CopyBase);
    addMenuItem(menuEdycja, tl("Copy &Link"), QStringLiteral("COPYLINK"), CadIconId::CopyLink);
    addMenuItem(menuEdycja, tl("&Paste"), QStringLiteral("PASTECLIP"), CadIconId::PasteClip);
    addMenuItem(menuEdycja, tl(
        "Paste as Bloc&k"), QStringLiteral("PASTEBLOCK"), CadIconId::PasteBlock);
    addMenuItem(menuEdycja, tl("Paste as &Hyperlink"), QStringLiteral("PASTEASHYPERLINK"), std::nullopt, false);
    addMenuItem(menuEdycja, tl("Paste to Original Coor&dinates"), QStringLiteral("PASTEORIG"));
    addMenuItem(menuEdycja, tl("Paste &Special..."), QStringLiteral("PASTESPEC"), CadIconId::PasteSpecial);
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, tl("Cle&ar"), QStringLiteral("ERASE"), CadIconId::ModErase);
    addMenuItem(menuEdycja, tl("Se&lect All"), QStringLiteral("SELECTALL"), CadIconId::SelectAll);
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, tl("&OLE Links..."), QStringLiteral("OLELINKS"), std::nullopt, false);
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, tl("&Find..."), QStringLiteral("FIND"), CadIconId::FindText);

    // 3. Widok
    auto* menuWidok = mb->addMenu(tl("&View"));
    addMenuItem(menuWidok, tl("&Redraw"), QStringLiteral("REDRAWALL"), CadIconId::Redraw);
    addMenuItem(menuWidok, tl("Re&gen"), QStringLiteral("REGEN"));
    addMenuItem(menuWidok, tl("Regen &All"), QStringLiteral("REGENALL"));
    menuWidok->addSeparator();

    auto* zoomSub = menuWidok->addMenu(tl("&Zoom"));
    addMenuItem(zoomSub, tl("&Realtime"), QStringLiteral("RTZOOM"), CadIconId::ZoomRealtime);
    addMenuItem(zoomSub, tl("&Previous"), QStringLiteral("ZOOMPREVIOUS"), CadIconId::ZoomPrevious);
    addMenuItem(zoomSub, tl("&Window"), QStringLiteral("ZOOMWINDOW"), CadIconId::ZoomWindow);
    zoomSub->addSeparator();
    auto* zoomExtAct = addMenuItem(zoomSub, tl("&Extents"), QStringLiteral("ZOOM"));
    connect(zoomExtAct, &QAction::triggered, this, [this]() {
        if (canvasWidget_) {
            canvasWidget_->zoomExtents();
        }
    });

    auto* panSub = menuWidok->addMenu(tl("&Pan"));
    addMenuItem(panSub, tl("&Realtime"), QStringLiteral("PAN"), CadIconId::Pan);
    addMenuItem(panSub, tl("P&oint"), QStringLiteral("PANPOINT"));

    addMenuItem(menuWidok, QStringLiteral("&SteeringWheels"), QStringLiteral("NAVWHEEL"), CadIconId::SteeringWheels);
    addMenuItem(menuWidok, QStringLiteral("Show&Motion"), QStringLiteral("SHOWMOTION"), CadIconId::ShowMotion);

    auto* orbitaSub = menuWidok->addMenu(tl("Or&bit"));
    addMenuItem(orbitaSub, tl("&Constrained Orbit"), QStringLiteral("3DORBITA"));
    addMenuItem(orbitaSub, tl("&Free Orbit"), QStringLiteral("3DFORBITA"));
    addMenuItem(orbitaSub, tl("C&ontinuous Orbit"), QStringLiteral("3DCORBITA"));

    auto* kameraSub = menuWidok->addMenu(tl("&Camera"));
    addMenuItem(kameraSub, tl("Adjust &Distance"), QStringLiteral("3DDISTANCE"));

    auto* spacerSub = menuWidok->addMenu(tl("Wal&k and Fly"));
    addMenuItem(spacerSub, tl("&Walk"), QStringLiteral("3DSPACER"));
    addMenuItem(spacerSub, tl("&Fly"), QStringLiteral("3DPRZELOT"));

    addMenuItem(menuWidok, tl("Pre&view"), QStringLiteral("VIEWPREVIEW"));
    menuWidok->addSeparator();
    addMenuItem(menuWidok, tl("&Clean Screen"), QStringLiteral("CLEANSCREENON"));
    menuWidok->addSeparator();

    auto* rzutnieSub = menuWidok->addMenu(tl("&Viewports"));
    addMenuItem(rzutnieSub, tl("&1 Viewport"), QStringLiteral("MVIEW"));
    addMenuItem(rzutnieSub, tl("&2 Viewports"), QStringLiteral("VPORTS2"));
    addMenuItem(rzutnieSub, tl("&3 Viewports"), QStringLiteral("VPORTS3"));
    addMenuItem(rzutnieSub, tl("&4 Viewports"), QStringLiteral("VPORTS4"));

    addMenuItem(menuWidok, tl("&Named Views..."), QStringLiteral("VIEW"), CadIconId::NamedViews);

    auto* widoki3dSub = menuWidok->addMenu(tl("&3D Views"));
    addMenuItem(widoki3dSub, tl("&Top"), QStringLiteral("VIEWTOP"));
    addMenuItem(widoki3dSub, tl("&Bottom"), QStringLiteral("VIEWBOTTOM"));
    addMenuItem(widoki3dSub, tl("&Left"), QStringLiteral("VIEWLEFT"));
    addMenuItem(widoki3dSub, tl("&Right"), QStringLiteral("VIEWRIGHT"));
    addMenuItem(widoki3dSub, tl("&Front"), QStringLiteral("VIEWFRONT"));
    addMenuItem(widoki3dSub, tl("B&ack"), QStringLiteral("VIEWBACK"));

    auto* planSub = menuWidok->addMenu(tl("P&lan View"));
    addMenuItem(planSub, tl("&Current UCS"), QStringLiteral("PLAN"), CadIconId::UcsPlan);
    addMenuItem(planSub, tl("&World UCS"), QStringLiteral("PLANWORLD"), CadIconId::UcsWorld);

    addMenuItem(menuWidok, tl("Create Ca&mera"), QStringLiteral("CAMERA"), CadIconId::CreateCamera);
    menuWidok->addSeparator();

    auto* opisoweSub = menuWidok->addMenu(tl("Show Annotat&ive Objects"));
    addMenuItem(opisoweSub, tl("&Always"), QStringLiteral("ANNOALLVISIBLE"));

    menuWidok->addSeparator();
    addMenuItem(menuWidok, tl("&Hide"), QStringLiteral("HIDE"), CadIconId::Hide3D);

    auto* styleWizSub = menuWidok->addMenu(tl("Vi&sual Styles"));
    addMenuItem(styleWizSub, tl("2D &Wireframe"), QStringLiteral("VSCURRENT2D"));
    addMenuItem(styleWizSub, tl("&Wireframe"), QStringLiteral("VSCURRENT3D"));
    addMenuItem(styleWizSub, tl("&Hidden"), QStringLiteral("VSCURRENTHIDDEN"));

    auto* renderujSub = menuWidok->addMenu(tl("R&ender"));
    addMenuItem(renderujSub, tl("&Render"), QStringLiteral("RENDER"));

    addMenuItem(menuWidok, tl("&Motion Path Animations..."), QStringLiteral("ANIPATH"), CadIconId::MotionPath);
    menuWidok->addSeparator();

    auto* wyswietlSub = menuWidok->addMenu(tl("Disp&lay"));
    addMenuItem(wyswietlSub, tl("&UCS Icon"), QStringLiteral("UCSICON"));
    addMenuItem(wyswietlSub, QStringLiteral("&ViewCube"), QStringLiteral("NAVVCUBE"));
    addMenuItem(wyswietlSub, tl("&Text Window"), QStringLiteral("TEXTSCR"));

    addMenuItem(menuWidok, tl("T&oolbars..."), QStringLiteral("TOOLBAR"), CadIconId::ToolbarsConfig);

    // 4. Wstaw
    auto* menuWstaw = mb->addMenu(tl("&Insert"));
    addMenuItem(menuWstaw, tl("&Block..."), QStringLiteral("INSERT"), CadIconId::DrawInsertBlock);
    addMenuItem(menuWstaw, tl("From L&ibrary"), QStringLiteral("LIBRARY"), CadIconId::Library);
    addMenuItem(menuWstaw, tl("&Marketplace..."), QStringLiteral("MARKETPLACE"), CadIconId::Marketplace);
    addMenuItem(menuWstaw, tl("D&WG Reference..."), QStringLiteral("DWGATTACH"), CadIconId::DwgRef);
    addMenuItem(menuWstaw, tl("DW&F Underlay..."), QStringLiteral("DWFATTACH"), CadIconId::DwfUnderlay);
    addMenuItem(menuWstaw, tl("D&GN Underlay..."), QStringLiteral("DGNATTACH"), CadIconId::DgnUnderlay);
    addMenuItem(menuWstaw, tl("Raster &Image Reference..."), QStringLiteral("IMAGEATTACH"), CadIconId::RasterImage);
    addMenuItem(menuWstaw, tl("&Fit Image with Two Points"), QStringLiteral("FITIMAGE"), CadIconId::RasterImage);
    addMenuItem(menuWstaw, tl("Fiel&d..."), QStringLiteral("FIELD"), CadIconId::FieldText);
    menuWstaw->addSeparator();

    auto* ukladSub = menuWstaw->addMenu(tl("&Layout"));
    addMenuItem(ukladSub, tl("&New Layout"), QStringLiteral("LAYOUT"), CadIconId::NewLayout);
    addMenuItem(ukladSub, tl("Layout from &Template..."), QStringLiteral("LAYOUTTEMPLATE"), CadIconId::LayoutFromTemplate);
    addMenuItem(ukladSub, tl("&Create Layout Wizard"), QStringLiteral("LAYOUTWIZARD"));

    menuWstaw->addSeparator();
    addMenuItem(menuWstaw, QStringLiteral("&3D Studio..."), QStringLiteral("3DSIN"), CadIconId::Import3ds);
    addMenuItem(menuWstaw, tl("&ACIS File..."), QStringLiteral("ACISIN"), CadIconId::ImportSat);
    addMenuItem(menuWstaw, tl("Drawing &Exchange Binary (DXB)..."), QStringLiteral("DXBIN"), CadIconId::ImportDxb);
    addMenuItem(menuWstaw, tl("&Windows Metafile..."), QStringLiteral("WMFIN"), CadIconId::ImportWmf);
    addMenuItem(menuWstaw, tl("&OLE Object..."), QStringLiteral("INSERTOBJ"), CadIconId::OleObject);
    menuWstaw->addSeparator();
    addMenuItem(menuWstaw, tl("A&ttach Reference..."), QStringLiteral("XATTACH"), CadIconId::ExternalRefs);
    addMenuItem(menuWstaw, tl("&Clip Reference"), QStringLiteral("XCLIP"), CadIconId::ExternalRefs);
    addMenuItem(menuWstaw, tl("External Refere&nces..."), QStringLiteral("EXTERNALREFERENCES"), CadIconId::ExternalRefs);
    menuWstaw->addSeparator();
    addMenuItem(menuWstaw, tl("&Hyperlink..."), QStringLiteral("HYPERLINK"), CadIconId::Hyperlink);

    // 5. Format
    auto* menuFormat = mb->addMenu(tl("F&ormat"));
    addMenuItem(menuFormat, tl("&Layer..."), QStringLiteral("LAYER"), CadIconId::LayerProps);
    addMenuItem(menuFormat, tl("Layer St&ates Manager..."), QStringLiteral("LAYERSTATE"), CadIconId::LayerStateMgr);

    auto* obrobkaWarstwySub = menuFormat->addMenu(tl("Layer T&ools"));
    addMenuItem(obrobkaWarstwySub, tl("&Make Object's Layer Current"), QStringLiteral("LAYMCUR"), CadIconId::LayerMakeCurrent);
    addMenuItem(obrobkaWarstwySub, tl("Layer &Previous"), QStringLiteral("LAYERP"), CadIconId::LayerPrevious);
    addMenuItem(obrobkaWarstwySub, tl("Layer &Walk..."), QStringLiteral("LAYWALK"), CadIconId::LayerWalk);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("Layer Matc&h"), QStringLiteral("LAYMCH"), CadIconId::LayerMatch);
    addMenuItem(obrobkaWarstwySub, tl("&Change to Current Layer"), QStringLiteral("LAYCUR"), CadIconId::LayerChangeToCurrent);
    addMenuItem(obrobkaWarstwySub, tl("Cop&y Objects to New Layer"), QStringLiteral("COPYTOLAYER"), CadIconId::LayerCopyObjects);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("Layer &Isolate"), QStringLiteral("LAYISO"), CadIconId::LayerIsolate);
    addMenuItem(obrobkaWarstwySub, tl("Isolate Layer in Current &Viewport"), QStringLiteral("LAYVPI"), CadIconId::LayerVpFreeze);
    addMenuItem(obrobkaWarstwySub, tl("Layer Uni&solate"), QStringLiteral("LAYUNISO"), CadIconId::LayerUnisolate);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("Layer &Off"), QStringLiteral("LAYOFF"), CadIconId::LayerOff);
    addMenuItem(obrobkaWarstwySub, tl("&Turn All Layers On"), QStringLiteral("LAYON"), CadIconId::LayerOnAll);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("Layer &Freeze"), QStringLiteral("LAYFRZ"), CadIconId::LayerFreeze);
    addMenuItem(obrobkaWarstwySub, tl("Tha&w All Layers"), QStringLiteral("LAYTHW"), CadIconId::LayerThawAll);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("Layer Loc&k"), QStringLiteral("LAYLCK"), CadIconId::LayerLock);
    addMenuItem(obrobkaWarstwySub, tl("Layer Unloc&k"), QStringLiteral("LAYULK"), CadIconId::LayerUnlock);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("Layer Mer&ge"), QStringLiteral("LAYMRG"), CadIconId::LayerMerge);
    addMenuItem(obrobkaWarstwySub, tl("Layer &Delete"), QStringLiteral("LAYDEL"), CadIconId::LayerDelete);

    addMenuItem(menuFormat, tl("&Color..."), QStringLiteral("COLOR"), CadIconId::ColorWheel);
    addMenuItem(menuFormat, tl("Li&netype..."), QStringLiteral("LINETYPE"));
    addMenuItem(menuFormat, tl("Linetype Scal&e..."), QStringLiteral("LTSCALE"));
    addMenuItem(menuFormat, tl("Show Line&weights"), QStringLiteral("LWEIGHT"), CadIconId::PropLineweightDefault);
    addMenuItem(menuFormat, tl("&Fade Locked Layers"), QStringLiteral("LAYLOCKFADECTL"), CadIconId::LayerLock);
    addMenuItem(menuFormat, tl("Scal&e List..."), QStringLiteral("SCALELISTEDIT"), CadIconId::ScaleList);
    menuFormat->addSeparator();
    addMenuItem(menuFormat, tl("Text &Style..."), QStringLiteral("STYLE"), CadIconId::TextStyle);
    addMenuItem(menuFormat, tl("&Dimension Style..."), QStringLiteral("DIMSTYLE"), CadIconId::DimStyle);
    addMenuItem(menuFormat, tl("Ta&ble Style..."), QStringLiteral("TABLESTYLE"), CadIconId::TableStyle);
    addMenuItem(menuFormat, tl("Mult&ileader Style"), QStringLiteral("MLEADERSTYLE"), CadIconId::MLeaderStyle);
    addMenuItem(menuFormat, tl("Plot St&yle..."), QStringLiteral("PLOTSTYLE"), CadIconId::PlotStyleIcon, false);
    addMenuItem(menuFormat, tl("&Point Style..."), QStringLiteral("PDMODE"), CadIconId::PointStyle);
    addMenuItem(menuFormat, tl("&Multiline Style..."), QStringLiteral("MLSTYLE"), CadIconId::MLineStyle);
    menuFormat->addSeparator();
    addMenuItem(menuFormat, tl("&Units..."), QStringLiteral("UNITS"), CadIconId::UnitsIcon);
    addMenuItem(menuFormat, tl("&Thickness"), QStringLiteral("THICKNESS"), CadIconId::ThicknessIcon);
    addMenuItem(menuFormat, tl("Draw&ing Limits"), QStringLiteral("LIMITS"));
    menuFormat->addSeparator();
    addMenuItem(menuFormat, tl("&Rename..."), QStringLiteral("RENAME"), CadIconId::RenameIcon);

    // 6. Tools
    auto* menuNarzedzia = mb->addMenu(tl("&Tools"));

    auto* obszaryRobSub = menuNarzedzia->addMenu(tl("&Workspaces"));
    addMenuItem(obszaryRobSub, QStringLiteral("MicroCAD 2D"), QStringLiteral("WORKSPACE"));
    obszaryRobSub->addSeparator();
    addMenuItem(obszaryRobSub, tl("Workspace &Settings..."), QStringLiteral("WSSETTINGS"), CadIconId::WorkspaceGear);

    auto* paletySub = menuNarzedzia->addMenu(tl("&Palettes"));
    addMenuItem(paletySub, tl(
        "&Properties"), QStringLiteral("PROPERTIES"), CadIconId::PropertiesPalette);
    addMenuItem(paletySub, tl("&Library"), QStringLiteral("LIBRARY"), CadIconId::Library);
    addMenuItem(paletySub, tl("Quick&Calc"), QStringLiteral("QUICKCALC"), CadIconId::Calculator);
    addMenuItem(paletySub, tl("&AI Chat"), QStringLiteral("AICHAT"), CadIconId::Chat);
    addMenuItem(paletySub, tl("L&ayers"), QStringLiteral("LAYER"), CadIconId::LayerManager);
    addMenuItem(paletySub, tl("&Tool Palettes"), QStringLiteral("TOOLPALETTES"), CadIconId::ToolPalettes);
    addMenuItem(paletySub, QStringLiteral("&DesignCenter"), QStringLiteral("ADCENTER"), CadIconId::DesignCenter);

    auto* paskiNarzSub = menuNarzedzia->addMenu(tl("T&oolbars"));
    auto* autocadToolbarsMenu = paskiNarzSub->addMenu(QStringLiteral("&MicroCAD"));
    populateAutoCadToolbarsSubmenu(autocadToolbarsMenu);

    addMenuItem(menuNarzedzia, tl("&Command Line"), QStringLiteral("COMMANDLINE"), CadIconId::CommandLineIcon);
    addMenuItem(menuNarzedzia, tl("&Clean Screen"), QStringLiteral("CLEANSCREENON"));
    menuNarzedzia->addSeparator();
    addMenuItem(menuNarzedzia, tl("Spellin&g"), QStringLiteral("SPELL"), CadIconId::SpellCheck);
    addMenuItem(menuNarzedzia, tl("&Quick Select..."), QStringLiteral("QSELECT"), CadIconId::QuickSelect);

    auto* porzadekSub = menuNarzedzia->addMenu(tl("D&raw Order"));
    addDrawOrderActions(porzadekSub);

    auto* zapytaniaSub = menuNarzedzia->addMenu(tl("In&quiry"));
    addMenuItem(zapytaniaSub, tl("&Measure Geometry"), QStringLiteral("MEASUREGEOM"), CadIconId::DimAligned);
    zapytaniaSub->addSeparator();
    addMenuItem(zapytaniaSub, tl("&Distance"), QStringLiteral("DIST"), CadIconId::DimAligned);
    addMenuItem(zapytaniaSub, tl("&Radius"), QStringLiteral("MEASURERADIUS"), CadIconId::DimRadius);
    addMenuItem(zapytaniaSub, tl("&Angle"), QStringLiteral("MEASUREANGLE"), CadIconId::DimAngular);
    addMenuItem(zapytaniaSub, tl("Ar&ea"), QStringLiteral("AREA"), CadIconId::DrawBoundary);
    addMenuItem(zapytaniaSub, tl("&ID Point"), QStringLiteral("ID"), CadIconId::DrawPoint);
    addMenuItem(zapytaniaSub, tl("&List"), QStringLiteral("LIST"), CadIconId::QuickSelect);

    addMenuItem(menuNarzedzia, tl("Update Fiel&ds"), QStringLiteral("UPDATEFIELD"), CadIconId::UpdateFields);
    menuNarzedzia->addSeparator();
    addMenuItem(menuNarzedzia, tl("&Block Editor"), QStringLiteral("BEDIT"), CadIconId::BlockEditor);

    auto* edycjaLokalnaSub = menuNarzedzia->addMenu(tl("Xref and Block In-place Editing"));
    addMenuItem(edycjaLokalnaSub, tl("&Edit Reference or Block"), QStringLiteral("BEDIT"));

    addMenuItem(menuNarzedzia, tl("Data E&xtraction..."), QStringLiteral("DATAEXTRACTION"), CadIconId::DataExtraction);

    auto* laczaDanychSub = menuNarzedzia->addMenu(tl("Data Lin&ks"));
    addMenuItem(laczaDanychSub, tl("&Data Link Manager..."), QStringLiteral("DATALINK"));

    menuNarzedzia->addSeparator();
    auto* rejestratorSub = menuNarzedzia->addMenu(tl("Action Recor&der"));
    addMenuItem(rejestratorSub, tl("&Record"), QStringLiteral("ACTRECORD"));

    addMenuItem(menuNarzedzia, tl("&Load Application..."), QStringLiteral("APPLOAD"), CadIconId::LoadApp);
    addMenuItem(menuNarzedzia, tl("Run Sc&ript..."), QStringLiteral("SCRIPT"), CadIconId::ScriptRun);

    auto* makroSub = menuNarzedzia->addMenu(tl("M&acro"));
    addMenuItem(makroSub, tl("&Macros..."), QStringLiteral("VBARUN"));

    auto* autolispSub = menuNarzedzia->addMenu(QStringLiteral("AutoLI&SP"));
    addMenuItem(autolispSub, tl("&Visual LISP Editor"), QStringLiteral("VLIDE"));

    menuNarzedzia->addSeparator();
    auto* wyswietlObrazSub = menuNarzedzia->addMenu(tl("Displa&y Image"));
    addMenuItem(wyswietlObrazSub, tl("&View..."), QStringLiteral("ACTPLAY"));

    menuNarzedzia->addSeparator();
    auto* nowyLuwSub = menuNarzedzia->addMenu(tl("New &UCS"));
    fillUcsMenu(nowyLuwSub, false);

    addMenuItem(menuNarzedzia, tl("N&amed UCS..."), QStringLiteral("UCSMAN"), CadIconId::NamedUcs);
    menuNarzedzia->addSeparator();
    addMenuItem(menuNarzedzia, tl("&Geographic Location..."), QStringLiteral("GEOGRAPHICLOCATION"), CadIconId::GeoLocation);
    menuNarzedzia->addSeparator();

    auto* standardySub = menuNarzedzia->addMenu(tl("CAD &Standards"));
    addMenuItem(standardySub, tl("&Configure..."), QStringLiteral("STANDARDS"));

    auto* kreatorySub = menuNarzedzia->addMenu(tl("Wi&zards"));
    addMenuItem(kreatorySub, tl("Add &Plotter..."), QStringLiteral("ADDPLOTTER"));

    addMenuItem(menuNarzedzia, tl("Dra&fting Settings..."), QStringLiteral("DSETTINGS"));

    auto* pulpitSub = menuNarzedzia->addMenu(tl("Ta&blet"));
    addMenuItem(pulpitSub, tl("Customize..."), QStringLiteral("TOOLBAR"));

    auto* dostosujSub = menuNarzedzia->addMenu(tl("&Customize"));
    addMenuItem(dostosujSub, tl("&Interface..."), QStringLiteral("CUI"));
    addMenuItem(dostosujSub, tl("T&oolbars..."), QStringLiteral("TOOLBAR"));

    addMenuItem(menuNarzedzia, tl("&Options..."), QStringLiteral("OPTIONS"), CadIconId::OptionsCheck);

    auto* licencjaSub = menuNarzedzia->addMenu(tl("License Borrowin&g"));
    addMenuItem(licencjaSub, tl("&Borrow License..."), QStringLiteral("LICENSE"));

    // 7. Rysuj
    auto* menuRysuj = mb->addMenu(tl("&Draw"));

    auto* modelowanieSub = menuRysuj->addMenu(tl("&Modeling"));
    addMenuItem(modelowanieSub, tl("&Box"), QStringLiteral("BOX"));
    addMenuItem(modelowanieSub, tl("&Cylinder"), QStringLiteral("CYLINDER"));
    addMenuItem(modelowanieSub, tl("&Sphere"), QStringLiteral("SPHERE"));

    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, tl("&Line"), QStringLiteral("LINE"), CadIconId::DrawLine);
    addMenuItem(menuRysuj, tl("&Ray"), QStringLiteral("RAY"), CadIconId::DrawRay);
    addMenuItem(menuRysuj, tl("Cons&truction Line"), QStringLiteral("XLINE"), CadIconId::DrawXLine);
    addMenuItem(menuRysuj, tl("&Multiline"), QStringLiteral("MLINE"), CadIconId::DrawMLine);
    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, tl("&Polyline"), QStringLiteral("PLINE"), CadIconId::DrawPolyline);
    addMenuItem(menuRysuj, tl("&3D Polyline"), QStringLiteral("3DPOLY"), CadIconId::Draw3DPoly);
    addMenuItem(menuRysuj, tl("Pol&ygon"), QStringLiteral("POLYGON"), CadIconId::DrawPolygon);
    addMenuItem(menuRysuj, tl("Rectan&gle"), QStringLiteral("RECTANG"), CadIconId::DrawRectangle);
    addMenuItem(menuRysuj, tl("&Helix"), QStringLiteral("HELIX"), CadIconId::DrawHelix);
    menuRysuj->addSeparator();

    auto* lukSub = menuRysuj->addMenu(tl("&Arc"));
    addMenuItem(lukSub, tl("&3 Point"), QStringLiteral("ARC"), CadIconId::DrawArc);
    addMenuItem(lukSub, tl("&Start, Center, End"), QStringLiteral("ARC"));
    addMenuItem(lukSub, tl("Start, Center, &Angle"), QStringLiteral("ARC"));
    addMenuItem(lukSub, tl("Start, Center, &Length"), QStringLiteral("ARC"));
    addMenuItem(lukSub, tl("Start, &End, Angle"), QStringLiteral("ARC"));
    addMenuItem(lukSub, tl("Start, End, &Direction"), QStringLiteral("ARC"));
    addMenuItem(lukSub, tl("Start, End, &Radius"), QStringLiteral("ARC"));
    addMenuItem(lukSub, tl("&Center, Start, End"), QStringLiteral("ARC"));

    auto* okragSub = menuRysuj->addMenu(tl("&Circle"));
    addMenuItem(okragSub, tl("Center, &Radius"), QStringLiteral("CIRCLE"), CadIconId::DrawCircle);
    addMenuItem(okragSub, tl("Center, &Diameter"), QStringLiteral("CIRCLE"));
    addMenuItem(okragSub, tl("&2 Points"), QStringLiteral("CIRCLE"));
    addMenuItem(okragSub, tl("&3 Point"), QStringLiteral("CIRCLE"));
    addMenuItem(okragSub, tl("&Tan, Tan, Radius"), QStringLiteral("CIRCLE"));
    addMenuItem(okragSub, tl("T&an, Tan, Tan"), QStringLiteral("CIRCLE"));

    addMenuItem(menuRysuj, tl("&Donut"), QStringLiteral("DONUT"), CadIconId::DrawDonut);
    addMenuItem(menuRysuj, tl("Spl&ine"), QStringLiteral("SPLINE"), CadIconId::DrawSpline);

    auto* elipsaSub = menuRysuj->addMenu(tl("&Ellipse"));
    addMenuItem(elipsaSub, tl("&Center"), QStringLiteral("ELC"), CadIconId::DrawEllipse);
    addMenuItem(elipsaSub, tl("&Axis, End"), QStringLiteral("ELLIPSE"));
    addMenuItem(elipsaSub, tl("&Arc"), QStringLiteral("ELA"), CadIconId::DrawEllipseArc);

    auto* blokSub = menuRysuj->addMenu(tl("Bloc&k"));
    addMenuItem(blokSub, tl("&Make..."), QStringLiteral("BLOCK"), CadIconId::DrawMakeBlock);
    addMenuItem(blokSub, tl("&Edit Content"), QStringLiteral("BEDIT"), CadIconId::BlockEditor);
    addMenuItem(blokSub, tl("Block Para&meter"), QStringLiteral("BPARAMETER"), CadIconId::BlockEditor);
    addMenuItem(blokSub, tl("Block &Action"), QStringLiteral("BACTION"), CadIconId::BlockEditor);
    addMenuItem(blokSub, tl("Block Parame&ters..."), QStringLiteral("BLOCKPARAMETERS"), CadIconId::BlockEditor);
    addMenuItem(blokSub, tl("Table of Pr&operties..."), QStringLiteral("BLOOKUPTABLE"), CadIconId::BlockEditor);
    addMenuItem(blokSub, tl("Looks of the Bloc&k..."), QStringLiteral("BVSTATE"), CadIconId::BlockEditor);
    addMenuItem(blokSub, tl("Manage &Blocks..."), QStringLiteral("BLOCKS"), CadIconId::DrawInsertBlock);
    addMenuItem(blokSub, tl("Save &Package..."), QStringLiteral("PACKAGE"), CadIconId::Library);
    addMenuItem(blokSub, tl("&Base"), QStringLiteral("BASE"));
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
    addMenuItem(menuWymiar, tl("&Jogged"), QStringLiteral("DIMJOGGED"), CadIconId::DimJogged);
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
    addMenuItem(menuWymiar, tl("&Tolerance..."), QStringLiteral("TOLERANCE"), CadIconId::DimTolerance);
    addMenuItem(menuWymiar, tl("Center &Mark"), QStringLiteral("DIMCENTER"), CadIconId::DimCenterMark);
    addMenuItem(menuWymiar, tl("&Inspection"), QStringLiteral("DIMINSPECT"), CadIconId::DimInspection);
    addMenuItem(menuWymiar, tl("Jogged Linear"), QStringLiteral("DIMJOGLINE"), CadIconId::DimJoggedLinear);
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
    addMenuItem(menuWymiar, tl("&Override"), QStringLiteral("DIMOVERRIDE"), CadIconId::DimOverride);
    addMenuItem(menuWymiar, tl("&Update"), QStringLiteral("DIMUPDATE"), CadIconId::DimUpdate);
    addMenuItem(menuWymiar, tl("Reassociate Dime&nsions"), QStringLiteral("DIMREASSOCIATE"), CadIconId::DimReassociate);

    // 9. Zmiana
    auto* menuZmiana = mb->addMenu(tl("&Modify"));
    addMenuItem(menuZmiana, tl("&Properties"), QStringLiteral("PROPERTIES"), CadIconId::PropertiesPalette);
    addMenuItem(menuZmiana, tl("&Match Properties"), QStringLiteral("MATCHPROP"), CadIconId::MatchProperties);
    addMenuItem(menuZmiana, tl("Change to B&yLayer"), QStringLiteral("SETBYLAYER"), CadIconId::SetByLayer);

    auto* obiektSub = menuZmiana->addMenu(tl("&Object"));
    addMenuItem(obiektSub, tl("&Polyline"), QStringLiteral("PEDIT"));
    addMenuItem(obiektSub, tl("&Spline"), QStringLiteral("SPLINEDIT"));
    addMenuItem(obiektSub, tl("Hatc&h..."), QStringLiteral("HATCHEDIT"));

    auto* przytnijSub = menuZmiana->addMenu(tl("&Clip"));
    addMenuItem(przytnijSub, tl("&Image"), QStringLiteral("IMAGECLIP"));
    addMenuItem(przytnijSub, tl("&Reference"), QStringLiteral("REFCLIP"));

    menuZmiana->addSeparator();
    auto* skalaOpisSub = menuZmiana->addMenu(tl("Annotative &Object Scale"));
    addMenuItem(skalaOpisSub, tl("&Add/Delete Scales..."), QStringLiteral("OBJECTSCALE"));

    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, tl("&Erase"), QStringLiteral("ERASE"), CadIconId::ModErase);
    addMenuItem(menuZmiana, tl("&Copy"), QStringLiteral("COPY"), CadIconId::ModCopy);
    addMenuItem(menuZmiana, tl("M&irror"), QStringLiteral("MIRROR"), CadIconId::ModMirror);
    addMenuItem(menuZmiana, tl("Off&set"), QStringLiteral("OFFSET"), CadIconId::ModOffset);
    addMenuItem(menuZmiana, tl("&Array..."), QStringLiteral("ARRAY"), CadIconId::ModArray);
    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, tl("Mo&ve"), QStringLiteral("MOVE"), CadIconId::ModMove);
    addMenuItem(menuZmiana, tl("&Rotate"), QStringLiteral("ROTATE"), CadIconId::ModRotate);
    addMenuItem(menuZmiana, tl("Sca&le"), QStringLiteral("SCALE"), CadIconId::ModScale);
    addMenuItem(menuZmiana, tl("Stretc&h"), QStringLiteral("STRETCH"), CadIconId::ModStretch);
    addMenuItem(menuZmiana, tl("Len&gthen"), QStringLiteral("EXTEND"), CadIconId::ModLengthen);
    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, tl("&Trim"), QStringLiteral("TRIM"), CadIconId::ModTrim);
    addMenuItem(menuZmiana, tl("Exten&d"), QStringLiteral("EXTEND"), CadIconId::ModExtend);
    addMenuItem(menuZmiana, tl("Brea&k"), QStringLiteral("BREAK"), CadIconId::ModBreak);
    addMenuItem(menuZmiana, tl("&Join"), QStringLiteral("JOIN"), CadIconId::ModJoin);
    addMenuItem(menuZmiana, tl("&Chamfer"), QStringLiteral("CHAMFER"), CadIconId::ModChamfer);
    addMenuItem(menuZmiana, tl("&Fillet"), QStringLiteral("FILLET"), CadIconId::ModFillet);
    menuZmiana->addSeparator();

    auto* operacje3dSub = menuZmiana->addMenu(tl("&3D Operations"));
    addMenuItem(operacje3dSub, tl("&3D Rotate"), QStringLiteral("ROTATE3D"));
    addMenuItem(operacje3dSub, tl("3D &Mirror"), QStringLiteral("MIRROR3D"));

    auto* edycjaRegionowSub = menuZmiana->addMenu(tl("Regio&n Editing"));
    addMenuItem(edycjaRegionowSub, tl("&Union"), QStringLiteral("UNION"));
    addMenuItem(edycjaRegionowSub, tl("&Subtract"), QStringLiteral("SUBTRACT"));
    addMenuItem(edycjaRegionowSub, tl("&Intersect"), QStringLiteral("INTERSECT"));

    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, tl("Cha&nge Space"), QStringLiteral("CHSPACE"), CadIconId::ChangeSpace);
    addMenuItem(menuZmiana, tl("E&xplode"), QStringLiteral("EXPLODE"), CadIconId::ModExplode);

    // Parametryczne
    auto* menuParametric = mb->addMenu(tl("Para&metric"));
    addMenuItem(menuParametric, tl("&Geometric Constraint"), QStringLiteral("GEOMCONSTRAINT"), CadIconId::BlockEditor);
    auto* kindsSub = menuParametric->addMenu(tl("&Kinds of Constraints"));
    addConstraintKinds(*kindsSub);
    kindsSub->menuAction()->setProperty("mcadCommand", QStringLiteral("GEOMCONSTRAINT")); // needs a drawing too
    kindsSub->menuAction()->setEnabled(isCommandUsable(QStringLiteral("GEOMCONSTRAINT")));
    addMenuItem(menuParametric, tl("&Automatic Constraints"), QStringLiteral("AUTOCONSTRAIN"), CadIconId::BlockEditor);
    addMenuItem(menuParametric, tl("&Show or Hide Signs"), QStringLiteral("CONSTRAINTBAR"));
    menuParametric->addSeparator();
    addMenuItem(menuParametric, tl("&Dimension That Sets the Shape"), QStringLiteral("DIMCONSTRAINT"), CadIconId::BlockEditor);
    addMenuItem(menuParametric, tl("&Parameters..."), QStringLiteral("PARAMETERS"), CadIconId::BlockEditor);
    menuParametric->addSeparator();
    addMenuItem(menuParametric, tl("&Remove from Selected"), QStringLiteral("DELCONSTRAINT"));

    // 10. Okno
    auto* menuOkno = mb->addMenu(tl("&Window"));
    addMenuItem(menuOkno, tl("&Close"), QStringLiteral("CLOSE"));
    addMenuItem(menuOkno, tl("C&lose All"), QStringLiteral("CLOSEALL"));
    menuOkno->addSeparator();

    auto* zablokujPolSub = menuOkno->addMenu(tl("Loc&k Location"));
    populateLockPositionSubmenu(zablokujPolSub, false);

    menuOkno->addSeparator();
    addMenuItem(menuOkno, tl("&Cascade"), QStringLiteral("CASCADE"));
    addMenuItem(menuOkno, tl("Tile &Horizontally"), QStringLiteral("TILEHORIZONTAL"));
    addMenuItem(menuOkno, tl("Tile &Vertically"), QStringLiteral("TILEVERTICAL"));
    addMenuItem(menuOkno, tl("&Arrange Icons"), QStringLiteral("ARRANGEICONS"));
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
        menuFormat->menuAction(),
        menuNarzedzia->menuAction(),
        menuRysuj->menuAction(),
        menuWymiar->menuAction(),
        menuZmiana->menuAction()
    };
    addMenuItem(menuPomoc, tl("&Help"), QStringLiteral("HELP"), CadIconId::HelpQuestion);
    addMenuItem(menuPomoc, tl("&New Features Workshop"), QStringLiteral("WORKSHOP"));
    menuPomoc->addSeparator();

    auto* zasobySub = menuPomoc->addMenu(tl("Additional &Resources"));
    addMenuItem(zasobySub, tl("&Support Knowledge Base"), QStringLiteral("KNOWLEDGEBASE"));
    addMenuItem(zasobySub, tl("&Online Training Resources"), QStringLiteral("TRAINING"));
    addMenuItem(zasobySub, tl("Online &Developer Center"), QStringLiteral("DEVCENTER"));
    addMenuItem(zasobySub, tl("Developer &Help"), QStringLiteral("DEVHELP"));
    addMenuItem(zasobySub, tl("&International User Groups"), QStringLiteral("USERGROUPS"));

    menuPomoc->addSeparator();
    addMenuItem(menuPomoc, tl("Send &Feedback"), QStringLiteral("FEEDBACK"));
    menuPomoc->addSeparator();
    addMenuItem(menuPomoc, tl("&Customer Involvement Program..."), QStringLiteral("CUSTOMERINVOLVEMENT"));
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
    searchCollapseBtn_->setStyleSheet(QStringLiteral(
        "QToolButton { color: #ced0d6; border: none; font-size: 11px; }"
        "QToolButton:hover { color: #ffffff; }"
    ));
    rightLayout->addWidget(searchCollapseBtn_);

    searchEdit_ = new QLineEdit{rightCorner};
    searchEdit_->setPlaceholderText(tl("Type a keyword or phrase"));
    searchEdit_->setFixedWidth(185);
    searchEdit_->setFixedHeight(20);
    searchEdit_->setStyleSheet(QStringLiteral(
        "QLineEdit {"
        "  background-color: #4e5157;"
        "  color: #dfe1e5;"
        "  border: 1px solid #5a5d63;"
        "  padding: 1px 6px;"
        "  font-style: italic;"
        "  font-size: 11px;"
        "}"
    ));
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
    sepLine->setStyleSheet(QStringLiteral("color: #4e5157; margin: 0 4px;"));
    rightLayout->addWidget(sepLine);

    helpDropdownButton_ = new QToolButton{rightCorner};
    helpDropdownButton_->setIcon(CadIcons::icon(CadIconId::HelpQuestion, 16));
    helpDropdownButton_->setIconSize(QSize{16, 16});
    helpDropdownButton_->setText(QStringLiteral("▾"));
    helpDropdownButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    helpDropdownButton_->setToolTip(formatRichToolTip(
        tl("Help"),
        tl("MicroCAD help menu"),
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


} // namespace microcad::ui
