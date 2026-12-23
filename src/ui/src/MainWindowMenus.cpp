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
#include <QDir>
#include <QFileInfo>

#include <optional>
#include <utility>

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
        bindCommand(customizeAct, QStringLiteral("DOSTOSUJ"));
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
        {QStringLiteral("LUW"), nullptr},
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
            bindCommand(dummyAct, QStringLiteral("PASEK_") + entry.name.toUpper());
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
    bindCommand(customizeAct, QStringLiteral("DOSTOSUJ"));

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
    addItem(tl("Download Offline Help"), QStringLiteral("POMOCOFFLINE"));
    menu.addSeparator();
    addItem(tl("Send Feedback"), QStringLiteral("OPINIA"));
    addItem(tl("Download Language Packs"), QStringLiteral("PAKIETYJĘZYKOWE"));
    addItem(tl("Performance Analyzer"), QStringLiteral("ANALIZATORWYDAJNOŚCI"));
    menu.addSeparator();
    addItem(tl("Privacy Settings..."), QStringLiteral("PRYWATNOŚĆ"));
    menu.addSeparator();
    addItem(tl("About MicroCAD"), QStringLiteral("O_PROGRAMIE"));

    if (helpDropdownButton_) {
        menu.exec(helpDropdownButton_->mapToGlobal(QPoint{0, helpDropdownButton_->height()}));
    }
}

void MainWindow::showLayoutTabsMenu(const QPoint& globalPos) {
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

    addItem(tl("&New Layout"), QStringLiteral("NOWYUKŁAD"), CadIconId::DrawPoint);
    addItem(tl("From &Template..."), QStringLiteral("UKŁADSZABLON"), CadIconId::LayoutFromTemplate);
    menu.addSeparator();
    addItem(tl("Pag&e Setup Manager..."), QStringLiteral("USTAWIENIASTRONY"), CadIconId::PageSetup);
    addItem(tl("Select &All Layouts"), QStringLiteral("WYBIERZUKŁADY"), CadIconId::OptionsCheck);
    addItem(tl("Publis&h Selected Layouts..."), QStringLiteral("OPUBLIKUJ"), CadIconId::PlotPrint, false);
    menu.addSeparator();
    addItem(tl("Dock Ab&ove Status Bar"), QStringLiteral("UKŁADNADPASKIEM"), CadIconId::SetByLayer);
    addItem(tl("•  Dock Inline with Status Bar"), QStringLiteral("UKŁADWPASKU"), CadIconId::SetByLayer, true, true);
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

    menu.exec(globalPos);
}

void MainWindow::addDrawOrderActions(QMenu* menu) {
    const auto add = [&](const QString& text, const QString& command, CadIconId icon) {
        auto* action = menu->addAction(CadIcons::icon(icon, 16), text);
        action->setIconVisibleInMenu(true);
        bindCommand(action, command);
    };
    add(tl("Bring to &Front"), QStringLiteral("NAWIERZCH"), CadIconId::OrderFront);
    add(tl("Send to &Back"), QStringLiteral("NASPÓD"), CadIconId::OrderBack);
    add(tl("Bring &Above Object"), QStringLiteral("NADOBIEKT"), CadIconId::OrderAbove);
    add(tl("Send &Under Object"), QStringLiteral("PODOBIEKT"), CadIconId::OrderBelow);
}

void MainWindow::showCanvasContextMenu(const QPoint& globalPos) {
    // Classic light AutoCAD Canvas Right-Click Context Menu (1:1 as in Screenshot 5)
    QMenu menu{this};

    auto addItem = [&](
        const QString& text,
        const QString& cmd,
        std::optional<CadIconId> iconId = std::nullopt,
        const QKeySequence& shortcut = {},
        bool enabled = true
    ) {
        auto* act = menu.addAction(text);
        if (iconId.has_value()) {
            act->setIcon(CadIcons::icon(*iconId, 16));
            act->setIconVisibleInMenu(true);
        }
        if (!shortcut.isEmpty()) {
            act->setShortcut(shortcut);
        }
        act->setEnabled(enabled);
        bindCommand(act, cmd);
        return act;
    };

    if (const auto selection = canvasWidget_->selectedEntityIds(); selection.size() == 1) {
        const auto* entity = document_.findEntity(selection.front());
        if (entity != nullptr && std::holds_alternative<core::model::Insert>(entity->geometry)) {
            addItem(tl("Edit &Block"), QStringLiteral("EDYTORBLOKU"), CadIconId::BlockEditor);
            menu.addSeparator();
        } else if (entity != nullptr && std::holds_alternative<core::geometry::Table>(entity->geometry)) {
            addItem(tl("Edit &Table..."), QStringLiteral("TABEDYCJA"), CadIconId::DrawTable);
            menu.addSeparator();
        } else if (entity != nullptr && std::holds_alternative<core::geometry::Text>(entity->geometry)) {
            addItem(tl("Edit Te&xt..."), QStringLiteral("TEKSTEDYCJA"), CadIconId::DrawMText);
            menu.addSeparator();
        }
    }
    addItem(tl("&Repeat %1").arg(shownCommand(lastCommand_)), lastCommand_);

    auto* recentSub = menu.addMenu(tl("Recent &Input"));
    for (const QString& recentCmd : recentCommands_) {
        auto* rAct = recentSub->addAction(shownCommand(recentCmd));
        bindCommand(rAct, recentCmd);
    }

    menu.addSeparator();
    addItem(tl("Cu&t"), QStringLiteral("WYTNIJ"), CadIconId::Cut, QKeySequence{QStringLiteral("Ctrl+X")});
    addItem(tl("&Copy"), QStringLiteral("KOPIUJSCHOWEK"), CadIconId::CopyClip, QKeySequence{QStringLiteral("Ctrl+C")});
    addItem(tl("Copy with &Base Point"), QStringLiteral("KOPIUJBAZ"), CadIconId::CopyBase, QKeySequence{QStringLiteral("Ctrl+Shift+C")});
    addItem(tl("&Paste"), QStringLiteral("WKLEJ"), CadIconId::PasteClip, QKeySequence{QStringLiteral("Ctrl+V")});
    addItem(tl("Paste as Bloc&k"), QStringLiteral("WKLEJBLOK"), CadIconId::PasteBlock, QKeySequence{QStringLiteral("Ctrl+Shift+V")});
    addItem(tl("Paste to Original Coor&dinates"), QStringLiteral("WKLEJORYG"));

    if (!canvasWidget_->selectedEntityIds().empty()) {
        menu.addSeparator();
        addDrawOrderActions(menu.addMenu(tl("Dra&w Order")));
        auto* layers = menu.addMenu(tl("&Layer of Object"));
        const auto add = [&](const QString& text, const QString& command, CadIconId icon) {
            auto* action = layers->addAction(CadIcons::icon(icon, 16), text);
            action->setIconVisibleInMenu(true);
            bindCommand(action, command);
        };
        add(tl("&Make Current"), QStringLiteral("WARSTWABIEŻ"), CadIconId::LayerMakeCurrent);
        add(tl("&Move Objects to Current Layer"), QStringLiteral("ZMIEŃNAWARSTWĘBIEŻ"), CadIconId::LayerChangeToCurrent);
        add(tl("&Isolate"), QStringLiteral("IZOLUJWARSTWĘ"), CadIconId::LayerIsolate);
        add(tl("&Off"), QStringLiteral("WYŁĄCZWARSTWĘ"), CadIconId::LayerOff);
        add(tl("&Freeze"), QStringLiteral("ZAMROŹWARSTWĘ"), CadIconId::LayerFreeze);
        add(tl("Loc&k"), QStringLiteral("ZABLOKUJWARSTWĘ"), CadIconId::LayerLock);
    }

    menu.addSeparator();
    addItem(tl("&Undo Pan and Zoom"), QStringLiteral("COFNIJ"), CadIconId::Undo);
    addItem(tl("&Redo"), QStringLiteral("PONÓW"), CadIconId::Redo, QKeySequence{QStringLiteral("Ctrl+Y")}, false);
    addItem(tl("P&an"), QStringLiteral("PAN"), CadIconId::Pan);
    addItem(tl("Zoo&m"), QStringLiteral("ZOOM"), CadIconId::ZoomRealtime);
    addItem(QStringLiteral("&SteeringWheels"), QStringLiteral("NAVWHEEL"), CadIconId::SteeringWheels);

    menu.addSeparator();
    auto* rejSub = menu.addMenu(tl("Action Recor&der"));
    auto* recAct = rejSub->addAction(tl("&Record"));
    bindCommand(recAct, QStringLiteral("REJOPER"));

    menu.addSeparator();
    addItem(tl("&Quick Select..."), QStringLiteral("SZYBKIWYBÓR"), CadIconId::QuickSelect);
    addItem(tl("Quick&Calc"), QStringLiteral(" SZYBKIKALK"), CadIconId::Calculator);
    addItem(tl("&Find..."), QStringLiteral("ZNAJDŹ"), CadIconId::FindText);
    addItem(tl("&Options..."), QStringLiteral("OPCJE"), CadIconId::OptionsCheck);

    menu.exec(globalPos);
}


void MainWindow::showApplicationMenu() {
    auto* popup = new QDialog{this, Qt::Popup | Qt::FramelessWindowHint};
    popup->setAttribute(Qt::WA_DeleteOnClose, true);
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

    addAppMenuRow(CadIconId::NewFile, tl("New"), QStringLiteral("NOWY"), true);
    addAppMenuRow(CadIconId::OpenFile, tl("Open"), QStringLiteral("OTWÓRZ"), true);
    addAppMenuRow(CadIconId::SaveFile, tl("Save"), QStringLiteral("ZAPISZ"), false);
    addAppMenuRow(CadIconId::SaveAsFile, tl("Save As"), QStringLiteral("ZAPISZJAKO"), true);
    addAppMenuRow(CadIconId::DwgRef, tl("Import"), QStringLiteral("IMPORTUJ"), true);
    addAppMenuRow(CadIconId::ExportFile, tl("Export"), QStringLiteral("EKSPORTUJ"), true);

    auto* sep1 = new QFrame{leftCol};
    sep1->setFrameShape(QFrame::HLine);
    sep1->setStyleSheet(QStringLiteral("color: #4e5157;"));
    leftLayout->addWidget(sep1);

    addAppMenuRow(CadIconId::Publish, tl("Publish"), QStringLiteral("OPUBLIKUJ"), true);
    addAppMenuRow(CadIconId::PlotPrint, tl("Plot"), QStringLiteral("DRUKUJ"), true);
    addAppMenuRow(CadIconId::DrawingProps, tl("Drawing\n  Utilities"), QStringLiteral("NARZĘDZIARYS"), true);

    auto* sep2 = new QFrame{leftCol};
    sep2->setFrameShape(QFrame::HLine);
    sep2->setStyleSheet(QStringLiteral("color: #4e5157;"));
    leftLayout->addWidget(sep2);

    addAppMenuRow(CadIconId::LayerDelete, tl("Close"), QStringLiteral("ZAMKNIJ"), true);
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
    bindCommand(optionsBtn, QStringLiteral("OPCJE"));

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
        popup->move(appLogoButton_->mapToGlobal(QPoint{0, appLogoButton_->height()}));
    }
    popup->show();
}

void MainWindow::setupMenuBar() {
    auto* mb = menuBar();

    auto* qatWidget = new QWidget{mb};
    auto* qatLayout = new QHBoxLayout{qatWidget};
    qatLayout->setContentsMargins(2, 0, 8, 0);
    qatLayout->setSpacing(2);

    appLogoButton_ = new QToolButton{qatWidget};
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
        QStringLiteral("NOWY")
    );
    addQatBtn(
        CadIconId::OpenFile,
        tl("Open"),
        tl("Opens an existing drawing file"),
        tl("Loads a drawing in the native JSON format or in the DXF exchange format."),
        QStringLiteral("OTWÓRZ")
    );
    addQatBtn(
        CadIconId::SaveFile,
        tl("Save"),
        tl("Saves the current drawing"),
        tl("Saves all changes made in the current document file."),
        QStringLiteral("ZAPISZ")
    );
    addQatBtn(
        CadIconId::SaveAsFile,
        tl("Save As"),
        tl("Saves a copy of the current drawing under a new name"),
        tl("Lets you choose a new location and file format (JSON or DXF)."),
        QStringLiteral("ZAPISZJAKO")
    );
    addQatBtn(
        CadIconId::PlotPrint,
        tl("Plot"),
        tl("Prints the drawing on a plotter, a printer or to a file"),
        tl("Sets up the plot area, scale and plot style table."),
        QStringLiteral("DRUKUJ")
    );
    addQatBtn(
        CadIconId::Undo,
        tl("Undo"),
        tl("Reverses the last editing or drawing operation"),
        tl("Restores the document from before the last command on the UndoStack."),
        QStringLiteral("COFNIJ")
    );
    addQatBtn(
        CadIconId::Redo,
        tl("Redo"),
        tl("Repeats the command that was undone last"),
        tl("Brings back the effect of the command reversed by UNDO."),
        QStringLiteral("PONÓW")
    );

    mb->setCornerWidget(qatWidget, Qt::TopLeftCorner);

    auto addMenuItem = [this](
        QMenu* menu,
        const QString& text,
        const QString& cmd,
        std::optional<CadIconId> iconId = std::nullopt,
        const QKeySequence& shortcut = {},
        bool enabled = true
    ) -> QAction* {
        auto* act = new QAction{text, menu};
        if (iconId.has_value()) {
            act->setIcon(CadIcons::icon(*iconId, 16));
            act->setIconVisibleInMenu(true);
        }
        if (!shortcut.isEmpty()) {
            act->setShortcut(shortcut);
        }
        act->setEnabled(enabled);
        bindCommand(act, cmd);
        menu->addAction(act);
        return act;
    };

    // 1. Plik
    auto* menuPlik = mb->addMenu(tl("&File"));
    addMenuItem(menuPlik, tl("&New..."), QStringLiteral("NOWY"), CadIconId::NewFile, QKeySequence{QStringLiteral("Ctrl+N")});
    addMenuItem(menuPlik, tl("Ne&w Sheet Set..."), QStringLiteral("NOWYZESTAWARKUSZY"));
    addMenuItem(menuPlik, tl("&Open..."), QStringLiteral("OTWÓRZ"), CadIconId::OpenFile, QKeySequence{QStringLiteral("Ctrl+O")});
    addMenuItem(menuPlik, tl("Open S&heet Set..."), QStringLiteral("OTWÓRZZESTAW"));
    addMenuItem(menuPlik, tl("Load Mar&kup Set..."), QStringLiteral("OTWÓRZZNACZNIKI"), CadIconId::MarkupSet);
    addMenuItem(menuPlik, tl("&Close"), QStringLiteral("ZAMKNIJ"));
    addMenuItem(menuPlik, tl("&Partial Load"), QStringLiteral("WCZYTAJCZĘŚCIOWO"), std::nullopt, {}, false);
    menuPlik->addSeparator();
    addMenuItem(menuPlik, tl("&Import..."), QStringLiteral("IMPORTUJ"));
    menuPlik->addSeparator();
    addMenuItem(menuPlik, tl("&Save"), QStringLiteral("ZAPISZ"), CadIconId::SaveFile, QKeySequence{QStringLiteral("Ctrl+S")});
    addMenuItem(menuPlik, tl("Save &As..."), QStringLiteral("ZAPISZJAKO"), CadIconId::SaveAsFile, QKeySequence{QStringLiteral("Ctrl+Shift+S")});
    addMenuItem(menuPlik, QStringLiteral("e&Transmit..."), QStringLiteral("ETRANSMIT"), CadIconId::ETransmit);
    addMenuItem(menuPlik, tl("Publish to &Web..."), QStringLiteral("PUBLIKUJWWW"), CadIconId::PublishWeb);
    addMenuItem(menuPlik, tl("&Export..."), QStringLiteral("EKSPORTUJ"), CadIconId::ExportFile);
    addMenuItem(menuPlik, tl("Export La&yout to Model..."), QStringLiteral("EKSPORTUJUKŁAD"), CadIconId::ExportLayout, {}, false);
    menuPlik->addSeparator();
    addMenuItem(menuPlik, tl("Pa&ge Setup Manager..."), QStringLiteral("USTAWIENIASTRONY"), CadIconId::PageSetup);
    addMenuItem(menuPlik, tl("Plotter &Manager..."), QStringLiteral("MENEDŻERPLOTERÓW"), CadIconId::PlotterMgr);
    addMenuItem(menuPlik, tl("Plot St&yle Manager..."), QStringLiteral("STYLEWYDRUKU"), CadIconId::PlotStyleMgr);
    addMenuItem(menuPlik, tl("Plot Pre&view"), QStringLiteral("PODGLĄD"), CadIconId::PrintPreview);
    addMenuItem(menuPlik, tl("&Plot..."), QStringLiteral("DRUKUJ"), CadIconId::PlotPrint, QKeySequence{QStringLiteral("Ctrl+P")});
    addMenuItem(menuPlik, tl("Pu&blish..."), QStringLiteral("OPUBLIKUJ"), CadIconId::Publish);
    addMenuItem(menuPlik, tl("View Plot and Publish Details..."), QStringLiteral("SZCZEGÓŁYWYDRUKU"), CadIconId::PublishDetails);
    menuPlik->addSeparator();

    auto* narzedziaRysMenu = menuPlik->addMenu(tl("Drawing &Utilities"));
    addMenuItem(narzedziaRysMenu, tl("&Audit"), QStringLiteral("TESTUJ"));
    addMenuItem(narzedziaRysMenu, tl("&Recover..."), QStringLiteral("ODZYSKAJ"));
    addMenuItem(narzedziaRysMenu, tl("Recover Drawing with &Xrefs..."), QStringLiteral("ODZYSKAJWSZYSTKO"));
    addMenuItem(narzedziaRysMenu, tl("&Drawing Recovery Manager..."), QStringLiteral("ODZYSKIWANIERYS"));
    addMenuItem(narzedziaRysMenu, tl("&Purge..."), QStringLiteral("OCZYŚĆ"));

    addMenuItem(menuPlik, tl("Sen&d..."), QStringLiteral("WYŚLIJ"));
    addMenuItem(menuPlik, tl("Drawing Propert&ies..."), QStringLiteral("WŁAŚCIWOŚCIRYS"), CadIconId::DrawingProps);
    menuPlik->addSeparator();
    auto* recentMenu = menuPlik->addMenu(tl("&Recent Drawings"));
    connect(recentMenu, &QMenu::aboutToShow, this, [this, recentMenu] { populateRecentFilesMenu(recentMenu); });
    menuPlik->addSeparator();
    auto* exitAction = addMenuItem(menuPlik, tl("E&xit"), QStringLiteral("ZAKOŃCZ"), std::nullopt, QKeySequence{QStringLiteral("Ctrl+Q")});
    connect(exitAction, &QAction::triggered, this, &QWidget::close);

    // 2. Edycja
    auto* menuEdycja = mb->addMenu(tl("&Edit"));
    addMenuItem(menuEdycja, tl("&Undo Pan and Zoom"), QStringLiteral("COFNIJ"), CadIconId::Undo, QKeySequence{QStringLiteral("Ctrl+Z")});
    addMenuItem(menuEdycja, tl("&Redo"), QStringLiteral("PONÓW"), CadIconId::Redo, QKeySequence{QStringLiteral("Ctrl+Y")}, false);
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, tl("Cu&t"), QStringLiteral("WYTNIJ"), CadIconId::Cut, QKeySequence{QStringLiteral("Ctrl+X")});
    addMenuItem(menuEdycja, tl("&Copy"), QStringLiteral("KOPIUJSCHOWEK"), CadIconId::CopyClip, QKeySequence{QStringLiteral("Ctrl+C")});
    addMenuItem(menuEdycja, tl(
        "Copy with &Base Point"), QStringLiteral("KOPIUJBAZ"), CadIconId::CopyBase, QKeySequence{QStringLiteral("Ctrl+Shift+C")});
    addMenuItem(menuEdycja, tl("Copy &Link"), QStringLiteral("KOPIUJPOŁ"), CadIconId::CopyLink);
    addMenuItem(menuEdycja, tl("&Paste"), QStringLiteral("WKLEJ"), CadIconId::PasteClip, QKeySequence{QStringLiteral("Ctrl+V")});
    addMenuItem(menuEdycja, tl(
        "Paste as Bloc&k"), QStringLiteral("WKLEJBLOK"), CadIconId::PasteBlock, QKeySequence{QStringLiteral("Ctrl+Shift+V")});
    addMenuItem(menuEdycja, tl("Paste as &Hyperlink"), QStringLiteral("WKLEJHIPERŁ"), std::nullopt, {}, false);
    addMenuItem(menuEdycja, tl("Paste to Original Coor&dinates"), QStringLiteral("WKLEJORYG"));
    addMenuItem(menuEdycja, tl("Paste &Special..."), QStringLiteral("WKLEJSPEC"), CadIconId::PasteSpecial);
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, tl("Cle&ar"), QStringLiteral("WYMAŻ"), CadIconId::ModErase, QKeySequence{QStringLiteral("Del")});
    addMenuItem(menuEdycja, tl("Se&lect All"), QStringLiteral("WYBIERZWSZYSTKO"), CadIconId::SelectAll, QKeySequence{QStringLiteral("Ctrl+A")});
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, tl("&OLE Links..."), QStringLiteral("POŁĄCZENIAOLE"), std::nullopt, {}, false);
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, tl("&Find..."), QStringLiteral("ZNAJDŹ"), CadIconId::FindText);

    // 3. Widok
    auto* menuWidok = mb->addMenu(tl("&View"));
    addMenuItem(menuWidok, tl("&Redraw"), QStringLiteral("PRZERYSUJ"), CadIconId::Redraw);
    addMenuItem(menuWidok, tl("Re&gen"), QStringLiteral("REGEN"));
    addMenuItem(menuWidok, tl("Regen &All"), QStringLiteral("REGENWSZYSTKO"));
    menuWidok->addSeparator();

    auto* zoomSub = menuWidok->addMenu(tl("&Zoom"));
    addMenuItem(zoomSub, tl("&Realtime"), QStringLiteral("ZOOMCZAS"), CadIconId::ZoomRealtime);
    addMenuItem(zoomSub, tl("&Previous"), QStringLiteral("ZOOMPOPRZ"), CadIconId::ZoomPrevious);
    addMenuItem(zoomSub, tl("&Window"), QStringLiteral("ZOOMOKNO"), CadIconId::ZoomWindow);
    zoomSub->addSeparator();
    auto* zoomExtAct = addMenuItem(zoomSub, tl("&Extents"), QStringLiteral("ZOOMZAKRES"));
    connect(zoomExtAct, &QAction::triggered, this, [this]() {
        if (canvasWidget_) {
            canvasWidget_->zoomExtents();
        }
    });

    auto* panSub = menuWidok->addMenu(tl("&Pan"));
    addMenuItem(panSub, tl("&Realtime"), QStringLiteral("PAN"), CadIconId::Pan);
    addMenuItem(panSub, tl("P&oint"), QStringLiteral("PANPUNKT"));

    addMenuItem(menuWidok, QStringLiteral("&SteeringWheels"), QStringLiteral("NAVWHEEL"), CadIconId::SteeringWheels);
    addMenuItem(menuWidok, QStringLiteral("Show&Motion"), QStringLiteral("SHOWMOTION"), CadIconId::ShowMotion);

    auto* orbitaSub = menuWidok->addMenu(tl("Or&bit"));
    addMenuItem(orbitaSub, tl("&Constrained Orbit"), QStringLiteral("3DORBITA"));
    addMenuItem(orbitaSub, tl("&Free Orbit"), QStringLiteral("3DFORBITA"));
    addMenuItem(orbitaSub, tl("C&ontinuous Orbit"), QStringLiteral("3DCORBITA"));

    auto* kameraSub = menuWidok->addMenu(tl("&Camera"));
    addMenuItem(kameraSub, tl("Adjust &Distance"), QStringLiteral("KAMERAODL"));

    auto* spacerSub = menuWidok->addMenu(tl("Wal&k and Fly"));
    addMenuItem(spacerSub, tl("&Walk"), QStringLiteral("3DSPACER"));
    addMenuItem(spacerSub, tl("&Fly"), QStringLiteral("3DPRZELOT"));

    addMenuItem(menuWidok, tl("Pre&view"), QStringLiteral("PODGLĄDWIDOKU"));
    menuWidok->addSeparator();
    addMenuItem(menuWidok, tl("&Clean Screen"), QStringLiteral("CZYŚĆEKRAN"), std::nullopt, QKeySequence{QStringLiteral("Ctrl+0")});
    menuWidok->addSeparator();

    auto* rzutnieSub = menuWidok->addMenu(tl("&Viewports"));
    addMenuItem(rzutnieSub, tl("&1 Viewport"), QStringLiteral("RZUTNIE1"));
    addMenuItem(rzutnieSub, tl("&2 Viewports"), QStringLiteral("RZUTNIE2"));
    addMenuItem(rzutnieSub, tl("&3 Viewports"), QStringLiteral("RZUTNIE3"));
    addMenuItem(rzutnieSub, tl("&4 Viewports"), QStringLiteral("RZUTNIE4"));

    addMenuItem(menuWidok, tl("&Named Views..."), QStringLiteral("WIDOK"), CadIconId::NamedViews);

    auto* widoki3dSub = menuWidok->addMenu(tl("&3D Views"));
    addMenuItem(widoki3dSub, tl("&Top"), QStringLiteral("WIDOKGÓRA"));
    addMenuItem(widoki3dSub, tl("&Bottom"), QStringLiteral("WIDOKDÓŁ"));
    addMenuItem(widoki3dSub, tl("&Left"), QStringLiteral("WIDOKLEWY"));
    addMenuItem(widoki3dSub, tl("&Right"), QStringLiteral("WIDOKPRAWY"));
    addMenuItem(widoki3dSub, tl("&Front"), QStringLiteral("WIDOKPRZÓD"));
    addMenuItem(widoki3dSub, tl("B&ack"), QStringLiteral("WIDOKTYŁ"));

    addMenuItem(menuWidok, tl("Create Ca&mera"), QStringLiteral("KAMERA"), CadIconId::CreateCamera);
    menuWidok->addSeparator();

    auto* opisoweSub = menuWidok->addMenu(tl("Show Annotat&ive Objects"));
    addMenuItem(opisoweSub, tl("&Always"), QStringLiteral("ANNOALLVISIBLE"));

    menuWidok->addSeparator();
    addMenuItem(menuWidok, tl("&Hide"), QStringLiteral("UKRYJ"), CadIconId::Hide3D);

    auto* styleWizSub = menuWidok->addMenu(tl("Vi&sual Styles"));
    addMenuItem(styleWizSub, tl("2D &Wireframe"), QStringLiteral("STYLWIZ2D"));
    addMenuItem(styleWizSub, tl("&Wireframe"), QStringLiteral("STYLWIZ3D"));
    addMenuItem(styleWizSub, tl("&Hidden"), QStringLiteral("STYLWIZUKRYTY"));

    auto* renderujSub = menuWidok->addMenu(tl("R&ender"));
    addMenuItem(renderujSub, tl("&Render"), QStringLiteral("RENDERUJ"));

    addMenuItem(menuWidok, tl("&Motion Path Animations..."), QStringLiteral("ANIMACJATORU"), CadIconId::MotionPath);
    menuWidok->addSeparator();

    auto* wyswietlSub = menuWidok->addMenu(tl("Disp&lay"));
    addMenuItem(wyswietlSub, tl("&UCS Icon"), QStringLiteral("IKONALUW"));
    addMenuItem(wyswietlSub, QStringLiteral("&ViewCube"), QStringLiteral("NAVVCUBE"));
    addMenuItem(wyswietlSub, tl("&Text Window"), QStringLiteral("OKNOTEKST"));

    addMenuItem(menuWidok, tl("T&oolbars..."), QStringLiteral("DOSTOSUJ"), CadIconId::ToolbarsConfig);

    // 4. Wstaw
    auto* menuWstaw = mb->addMenu(tl("&Insert"));
    addMenuItem(menuWstaw, tl("&Block..."), QStringLiteral("WSTAW"), CadIconId::DrawInsertBlock);
    addMenuItem(menuWstaw, tl("From L&ibrary"), QStringLiteral("BIBLIOTEKA"), CadIconId::Library);
    addMenuItem(menuWstaw, tl("&Marketplace..."), QStringLiteral("MARKETPLACE"), CadIconId::Marketplace);
    addMenuItem(menuWstaw, tl("D&WG Reference..."), QStringLiteral("XDOŁĄCZ"), CadIconId::DwgRef);
    addMenuItem(menuWstaw, tl("DW&F Underlay..."), QStringLiteral("DOŁĄCZDWF"), CadIconId::DwfUnderlay);
    addMenuItem(menuWstaw, tl("D&GN Underlay..."), QStringLiteral("DOŁĄCZDGN"), CadIconId::DgnUnderlay);
    addMenuItem(menuWstaw, tl("Raster &Image Reference..."), QStringLiteral("DOŁĄCZOBRAZ"), CadIconId::RasterImage);
    addMenuItem(menuWstaw, tl("&Fit Image with Two Points"), QStringLiteral("DOPASUJOBRAZ"), CadIconId::RasterImage);
    addMenuItem(menuWstaw, tl("Fiel&d..."), QStringLiteral("WSTAWPOLE"), CadIconId::FieldText);
    menuWstaw->addSeparator();

    auto* ukladSub = menuWstaw->addMenu(tl("&Layout"));
    addMenuItem(ukladSub, tl("&New Layout"), QStringLiteral("NOWYUKŁAD"), CadIconId::NewLayout);
    addMenuItem(ukladSub, tl("Layout from &Template..."), QStringLiteral("UKŁADSZABLON"), CadIconId::LayoutFromTemplate);
    addMenuItem(ukladSub, tl("&Create Layout Wizard"), QStringLiteral("KREATORUKŁADU"));

    menuWstaw->addSeparator();
    addMenuItem(menuWstaw, QStringLiteral("&3D Studio..."), QStringLiteral("3DSIN"), CadIconId::Import3ds);
    addMenuItem(menuWstaw, tl("&ACIS File..."), QStringLiteral("ACISIN"), CadIconId::ImportSat);
    addMenuItem(menuWstaw, tl("Drawing &Exchange Binary (DXB)..."), QStringLiteral("DXBIN"), CadIconId::ImportDxb);
    addMenuItem(menuWstaw, tl("&Windows Metafile..."), QStringLiteral("WMFIN"), CadIconId::ImportWmf);
    addMenuItem(menuWstaw, tl("&OLE Object..."), QStringLiteral("WSTAWOBIEKT"), CadIconId::OleObject);
    menuWstaw->addSeparator();
    addMenuItem(menuWstaw, tl("A&ttach Reference..."), QStringLiteral("DOŁĄCZODNOŚNIK"), CadIconId::ExternalRefs);
    addMenuItem(menuWstaw, tl("&Clip Reference"), QStringLiteral("PRZYTNIJODNOŚNIK"), CadIconId::ExternalRefs);
    addMenuItem(menuWstaw, tl("External Refere&nces..."), QStringLiteral("ODNOŚNIKI"), CadIconId::ExternalRefs);
    menuWstaw->addSeparator();
    addMenuItem(menuWstaw, tl("&Hyperlink..."), QStringLiteral("HIPERŁĄCZE"), CadIconId::Hyperlink, QKeySequence{QStringLiteral("Ctrl+K")});

    // 5. Format
    auto* menuFormat = mb->addMenu(tl("F&ormat"));
    addMenuItem(menuFormat, tl("&Layer..."), QStringLiteral("WARSTWA"), CadIconId::LayerProps);
    addMenuItem(menuFormat, tl("Layer St&ates Manager..."), QStringLiteral("STANWARSTW"), CadIconId::LayerStateMgr);

    auto* obrobkaWarstwySub = menuFormat->addMenu(tl("Layer T&ools"));
    addMenuItem(obrobkaWarstwySub, tl("&Make Object's Layer Current"), QStringLiteral("WARSTWABIEŻ"), CadIconId::LayerMakeCurrent);
    addMenuItem(obrobkaWarstwySub, tl("Layer &Previous"), QStringLiteral("WARSTWAPOPRZ"), CadIconId::LayerPrevious);
    addMenuItem(obrobkaWarstwySub, tl("Layer &Walk..."), QStringLiteral("SPACERWARSTW"), CadIconId::LayerWalk);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("Layer Matc&h"), QStringLiteral("DOPASUJWARSTWĘ"), CadIconId::LayerMatch);
    addMenuItem(obrobkaWarstwySub, tl("&Change to Current Layer"), QStringLiteral("ZMIEŃNAWARSTWĘBIEŻ"), CadIconId::LayerChangeToCurrent);
    addMenuItem(obrobkaWarstwySub, tl("Cop&y Objects to New Layer"), QStringLiteral("KOPIUJNAWARSTWĘ"), CadIconId::LayerCopyObjects);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("Layer &Isolate"), QStringLiteral("IZOLUJWARSTWĘ"), CadIconId::LayerIsolate);
    addMenuItem(obrobkaWarstwySub, tl("Isolate Layer in Current &Viewport"), QStringLiteral("IZOLUJWRZUTNI"), CadIconId::LayerVpFreeze);
    addMenuItem(obrobkaWarstwySub, tl("Layer Uni&solate"), QStringLiteral("ODIZOLUJWARSTWĘ"), CadIconId::LayerUnisolate);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("Layer &Off"), QStringLiteral("WYŁĄCZWARSTWĘ"), CadIconId::LayerOff);
    addMenuItem(obrobkaWarstwySub, tl("&Turn All Layers On"), QStringLiteral("WŁĄCZWSZYSTKIE"), CadIconId::LayerOnAll);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("Layer &Freeze"), QStringLiteral("ZAMROŹWARSTWĘ"), CadIconId::LayerFreeze);
    addMenuItem(obrobkaWarstwySub, tl("Tha&w All Layers"), QStringLiteral("ROZMROŹWSZYSTKIE"), CadIconId::LayerThawAll);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("Layer Loc&k"), QStringLiteral("ZABLOKUJWARSTWĘ"), CadIconId::LayerLock);
    addMenuItem(obrobkaWarstwySub, tl("Layer Unloc&k"), QStringLiteral("ODBLOKUJWARSTWĘ"), CadIconId::LayerUnlock);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("Layer Mer&ge"), QStringLiteral("SCALWARSTWY"), CadIconId::LayerMerge);
    addMenuItem(obrobkaWarstwySub, tl("Layer &Delete"), QStringLiteral("USUŃWARSTWĘ"), CadIconId::LayerDelete);

    addMenuItem(menuFormat, tl("&Color..."), QStringLiteral("KOLOR"), CadIconId::ColorWheel);
    addMenuItem(menuFormat, tl("Li&netype..."), QStringLiteral("RODZAJLINII"));
    addMenuItem(menuFormat, tl("Linetype Scal&e..."), QStringLiteral("SKALARL"));
    addMenuItem(menuFormat, tl("Show Line&weights"), QStringLiteral("SZERLINII"), CadIconId::PropLineweightDefault);
    addMenuItem(menuFormat, tl("&Fade Locked Layers"), QStringLiteral("PRZYGASZANIE"), CadIconId::LayerLock);
    addMenuItem(menuFormat, tl("Scal&e List..."), QStringLiteral("EDYTUJLISTĘSKAL"), CadIconId::ScaleList);
    menuFormat->addSeparator();
    addMenuItem(menuFormat, tl("Text &Style..."), QStringLiteral("STYL"), CadIconId::TextStyle);
    addMenuItem(menuFormat, tl("&Dimension Style..."), QStringLiteral("STYLWYM"), CadIconId::DimStyle);
    addMenuItem(menuFormat, tl("Ta&ble Style..."), QStringLiteral("STYLTABELI"), CadIconId::TableStyle);
    addMenuItem(menuFormat, tl("Mult&ileader Style"), QStringLiteral("STYLWLODN"), CadIconId::MLeaderStyle);
    addMenuItem(menuFormat, tl("Plot St&yle..."), QStringLiteral("STYLWYDRUKU"), CadIconId::PlotStyleIcon, {}, false);
    addMenuItem(menuFormat, tl("&Point Style..."), QStringLiteral("STYLPD"), CadIconId::PointStyle);
    addMenuItem(menuFormat, tl("&Multiline Style..."), QStringLiteral("STYLML"), CadIconId::MLineStyle);
    menuFormat->addSeparator();
    addMenuItem(menuFormat, tl("&Units..."), QStringLiteral("JEDN"), CadIconId::UnitsIcon);
    addMenuItem(menuFormat, tl("&Thickness"), QStringLiteral("GRUBOŚĆ"), CadIconId::ThicknessIcon);
    addMenuItem(menuFormat, tl("Draw&ing Limits"), QStringLiteral("GRANICE"));
    menuFormat->addSeparator();
    addMenuItem(menuFormat, tl("&Rename..."), QStringLiteral("ZMIEŃNAZWĘ"), CadIconId::RenameIcon);

    // 6. Tools
    auto* menuNarzedzia = mb->addMenu(tl("&Tools"));

    auto* obszaryRobSub = menuNarzedzia->addMenu(tl("&Workspaces"));
    addMenuItem(obszaryRobSub, QStringLiteral("MicroCAD 2D"), QStringLiteral("OBSZARROBOCZY"));
    obszaryRobSub->addSeparator();
    addMenuItem(obszaryRobSub, tl("Workspace &Settings..."), QStringLiteral("USTOBSZARU"), CadIconId::WorkspaceGear);

    auto* paletySub = menuNarzedzia->addMenu(tl("&Palettes"));
    addMenuItem(paletySub, tl(
        "&Properties"), QStringLiteral("WŁAŚCIWOŚCI"), CadIconId::PropertiesPalette, QKeySequence{QStringLiteral("Ctrl+1")});
    addMenuItem(paletySub, tl("&Library"), QStringLiteral("BIBLIOTEKA"), CadIconId::Library);
    addMenuItem(paletySub, tl("L&ayers"), QStringLiteral("WARSTWA"), CadIconId::LayerManager);
    addMenuItem(paletySub, tl("&Tool Palettes"), QStringLiteral("PALETYNARZ"), CadIconId::ToolPalettes, QKeySequence{QStringLiteral("Ctrl+3")});
    addMenuItem(paletySub, QStringLiteral("&DesignCenter"), QStringLiteral("ADCENTER"), CadIconId::DesignCenter, QKeySequence{QStringLiteral("Ctrl+2")});

    auto* paskiNarzSub = menuNarzedzia->addMenu(tl("T&oolbars"));
    auto* autocadToolbarsMenu = paskiNarzSub->addMenu(QStringLiteral("&MicroCAD"));
    populateAutoCadToolbarsSubmenu(autocadToolbarsMenu);

    auto* cmdLineToggleAct = addMenuItem(
        menuNarzedzia,
        tl("&Command Line"),
        QStringLiteral("WIERSZPOLECENIA"),
        CadIconId::CommandLineIcon,
        QKeySequence{QStringLiteral("Ctrl+9")}
    );
    connect(cmdLineToggleAct, &QAction::triggered, this, [this]() {
        if (commandDock_) {
            commandDock_->setVisible(!commandDock_->isVisible());
        }
    });

    addMenuItem(menuNarzedzia, tl("&Clean Screen"), QStringLiteral("CZYŚĆEKRAN"), std::nullopt, QKeySequence{QStringLiteral("Ctrl+0")});
    menuNarzedzia->addSeparator();
    addMenuItem(menuNarzedzia, tl("Spellin&g"), QStringLiteral("PISOWNIA"), CadIconId::SpellCheck);
    addMenuItem(menuNarzedzia, tl("&Quick Select..."), QStringLiteral("SZYBKIWYBÓR"), CadIconId::QuickSelect);

    auto* porzadekSub = menuNarzedzia->addMenu(tl("D&raw Order"));
    addDrawOrderActions(porzadekSub);

    auto* zapytaniaSub = menuNarzedzia->addMenu(tl("In&quiry"));
    addMenuItem(zapytaniaSub, tl("&Measure Geometry"), QStringLiteral("ZMIERZGEOM"), CadIconId::DimAligned);
    zapytaniaSub->addSeparator();
    addMenuItem(zapytaniaSub, tl("&Distance"), QStringLiteral("ODLEG"), CadIconId::DimAligned);
    addMenuItem(zapytaniaSub, tl("&Radius"), QStringLiteral("ZMIERZPROMIEŃ"), CadIconId::DimRadius);
    addMenuItem(zapytaniaSub, tl("&Angle"), QStringLiteral("ZMIERZKĄT"), CadIconId::DimAngular);
    addMenuItem(zapytaniaSub, tl("Ar&ea"), QStringLiteral("POLE"), CadIconId::DrawBoundary);
    addMenuItem(zapytaniaSub, tl("&ID Point"), QStringLiteral("ID"), CadIconId::DrawPoint);
    addMenuItem(zapytaniaSub, tl("&List"), QStringLiteral("LISTA"), CadIconId::QuickSelect);

    addMenuItem(menuNarzedzia, tl("Update Fiel&ds"), QStringLiteral("AKTUALIZUJPOLA"), CadIconId::UpdateFields);
    menuNarzedzia->addSeparator();
    addMenuItem(menuNarzedzia, tl("&Block Editor"), QStringLiteral("EDYTORBLOKU"), CadIconId::BlockEditor);

    auto* edycjaLokalnaSub = menuNarzedzia->addMenu(tl("Xref and Block In-place Editing"));
    addMenuItem(edycjaLokalnaSub, tl("&Edit Reference or Block"), QStringLiteral("EDYTUJODN"));

    addMenuItem(menuNarzedzia, tl("Data E&xtraction..."), QStringLiteral("WYODRĘBNIANIEDANYCH"), CadIconId::DataExtraction);

    auto* laczaDanychSub = menuNarzedzia->addMenu(tl("Data Lin&ks"));
    addMenuItem(laczaDanychSub, tl("&Data Link Manager..."), QStringLiteral("ŁĄCZADANYCH"));

    menuNarzedzia->addSeparator();
    auto* rejestratorSub = menuNarzedzia->addMenu(tl("Action Recor&der"));
    addMenuItem(rejestratorSub, tl("&Record"), QStringLiteral("REJOPER"));

    addMenuItem(menuNarzedzia, tl("&Load Application..."), QStringLiteral("WCZYTAJAPL"), CadIconId::LoadApp);
    addMenuItem(menuNarzedzia, tl("Run Sc&ript..."), QStringLiteral("SKRYPT"), CadIconId::ScriptRun);

    auto* makroSub = menuNarzedzia->addMenu(tl("M&acro"));
    addMenuItem(makroSub, tl("&Macros..."), QStringLiteral("MAKRA"));

    auto* autolispSub = menuNarzedzia->addMenu(QStringLiteral("AutoLI&SP"));
    addMenuItem(autolispSub, tl("&Visual LISP Editor"), QStringLiteral("VLIDE"));

    menuNarzedzia->addSeparator();
    auto* wyswietlObrazSub = menuNarzedzia->addMenu(tl("Displa&y Image"));
    addMenuItem(wyswietlObrazSub, tl("&View..."), QStringLiteral("ODTWARZAJ"));

    menuNarzedzia->addSeparator();
    auto* nowyLuwSub = menuNarzedzia->addMenu(tl("New &UCS"));
    addMenuItem(nowyLuwSub, tl("&World"), QStringLiteral("LUWŚWIAT"));
    addMenuItem(nowyLuwSub, tl("&Origin"), QStringLiteral("LUWPOCZĄTEK"));
    addMenuItem(nowyLuwSub, tl("&3 Point"), QStringLiteral("LUW3P"));

    addMenuItem(menuNarzedzia, tl("N&amed UCS..."), QStringLiteral("MENEDŻERLUW"), CadIconId::NamedUcs);
    menuNarzedzia->addSeparator();
    addMenuItem(menuNarzedzia, tl("&Geographic Location..."), QStringLiteral("GEOPOŁOŻENIE"), CadIconId::GeoLocation);
    menuNarzedzia->addSeparator();

    auto* standardySub = menuNarzedzia->addMenu(tl("CAD &Standards"));
    addMenuItem(standardySub, tl("&Configure..."), QStringLiteral("STANDARDY"));

    auto* kreatorySub = menuNarzedzia->addMenu(tl("Wi&zards"));
    addMenuItem(kreatorySub, tl("Add &Plotter..."), QStringLiteral("DODAJPLOTER"));

    addMenuItem(menuNarzedzia, tl("Dra&fting Settings..."), QStringLiteral("USTRYS"));

    auto* pulpitSub = menuNarzedzia->addMenu(tl("Ta&blet"));
    addMenuItem(pulpitSub, tl("Customize..."), QStringLiteral("DOSTOSUJ"));

    auto* dostosujSub = menuNarzedzia->addMenu(tl("&Customize"));
    addMenuItem(dostosujSub, tl("&Interface..."), QStringLiteral("CUI"));
    addMenuItem(dostosujSub, tl("T&oolbars..."), QStringLiteral("DOSTOSUJ"));

    addMenuItem(menuNarzedzia, tl("&Options..."), QStringLiteral("OPCJE"), CadIconId::OptionsCheck);

    auto* licencjaSub = menuNarzedzia->addMenu(tl("License Borrowin&g"));
    addMenuItem(licencjaSub, tl("&Borrow License..."), QStringLiteral("LICENCJA"));

    // 7. Rysuj
    auto* menuRysuj = mb->addMenu(tl("&Draw"));

    auto* modelowanieSub = menuRysuj->addMenu(tl("&Modeling"));
    addMenuItem(modelowanieSub, tl("&Box"), QStringLiteral("KOSTKA"));
    addMenuItem(modelowanieSub, tl("&Cylinder"), QStringLiteral("WALEC"));
    addMenuItem(modelowanieSub, tl("&Sphere"), QStringLiteral("KULA"));

    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, tl("&Line"), QStringLiteral("LINIA"), CadIconId::DrawLine);
    addMenuItem(menuRysuj, tl("&Ray"), QStringLiteral("PÓŁPROSTA"), CadIconId::DrawRay);
    addMenuItem(menuRysuj, tl("Cons&truction Line"), QStringLiteral("PROSTA"), CadIconId::DrawXLine);
    addMenuItem(menuRysuj, tl("&Multiline"), QStringLiteral("MLINIA"), CadIconId::DrawMLine);
    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, tl("&Polyline"), QStringLiteral("PLINIA"), CadIconId::DrawPolyline);
    addMenuItem(menuRysuj, tl("&3D Polyline"), QStringLiteral("PLINIA3D"), CadIconId::Draw3DPoly);
    addMenuItem(menuRysuj, tl("Pol&ygon"), QStringLiteral("WIELOBOK"), CadIconId::DrawPolygon);
    addMenuItem(menuRysuj, tl("Rectan&gle"), QStringLiteral("PROSTOKĄT"), CadIconId::DrawRectangle);
    addMenuItem(menuRysuj, tl("&Helix"), QStringLiteral("SPIRALA"), CadIconId::DrawHelix);
    menuRysuj->addSeparator();

    auto* lukSub = menuRysuj->addMenu(tl("&Arc"));
    addMenuItem(lukSub, tl("&3 Point"), QStringLiteral("ŁUK"), CadIconId::DrawArc);
    addMenuItem(lukSub, tl("&Start, Center, End"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, tl("Start, Center, &Angle"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, tl("Start, Center, &Length"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, tl("Start, &End, Angle"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, tl("Start, End, &Direction"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, tl("Start, End, &Radius"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, tl("&Center, Start, End"), QStringLiteral("ŁUK"));

    auto* okragSub = menuRysuj->addMenu(tl("&Circle"));
    addMenuItem(okragSub, tl("Center, &Radius"), QStringLiteral("OKRĄG"), CadIconId::DrawCircle);
    addMenuItem(okragSub, tl("Center, &Diameter"), QStringLiteral("OKRĄG"));
    addMenuItem(okragSub, tl("&2 Points"), QStringLiteral("OKRĄG"));
    addMenuItem(okragSub, tl("&3 Point"), QStringLiteral("OKRĄG"));
    addMenuItem(okragSub, tl("&Tan, Tan, Radius"), QStringLiteral("OKRĄG"));
    addMenuItem(okragSub, tl("T&an, Tan, Tan"), QStringLiteral("OKRĄG"));

    addMenuItem(menuRysuj, tl("&Donut"), QStringLiteral("PIERŚCIEŃ"), CadIconId::DrawDonut);
    addMenuItem(menuRysuj, tl("Spl&ine"), QStringLiteral("SPLAJN"), CadIconId::DrawSpline);

    auto* elipsaSub = menuRysuj->addMenu(tl("&Ellipse"));
    addMenuItem(elipsaSub, tl("&Center"), QStringLiteral("ELIPSAŚRODEK"), CadIconId::DrawEllipse);
    addMenuItem(elipsaSub, tl("&Axis, End"), QStringLiteral("ELIPSA"));
    addMenuItem(elipsaSub, tl("&Arc"), QStringLiteral("ŁUKELIPT"), CadIconId::DrawEllipseArc);

    auto* blokSub = menuRysuj->addMenu(tl("Bloc&k"));
    addMenuItem(blokSub, tl("&Make..."), QStringLiteral("BLOK"), CadIconId::DrawMakeBlock);
    addMenuItem(blokSub, tl("&Edit Content"), QStringLiteral("EDYTORBLOKU"), CadIconId::BlockEditor);
    addMenuItem(blokSub, tl("Manage &Blocks..."), QStringLiteral("BLOKI"), CadIconId::DrawInsertBlock);
    addMenuItem(blokSub, tl("Save &Package..."), QStringLiteral("PACZKA"), CadIconId::Library);
    addMenuItem(blokSub, tl("&Base"), QStringLiteral("BAZA"));
    addMenuItem(blokSub, tl("&Define Attribute"), QStringLiteral("DEFATR"));

    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, tl("Ta&ble..."), QStringLiteral("TABELA"), CadIconId::DrawTable);

    auto* punktSub = menuRysuj->addMenu(tl("Poin&t"));
    addMenuItem(punktSub, tl("&Single Point"), QStringLiteral("PUNKT"), CadIconId::DrawPoint);
    addMenuItem(punktSub, tl("&Multiple Points"), QStringLiteral("PUNKTYWIELE"), CadIconId::DrawPoint);
    addMenuItem(punktSub, tl("&Divide"), QStringLiteral("PODZIEL"), CadIconId::DrawPoint);
    addMenuItem(punktSub, tl("M&easure"), QStringLiteral("ZMIERZ"), CadIconId::DrawPoint);

    addMenuItem(menuRysuj, tl("&Hatch..."), QStringLiteral("KRESKUJ"), CadIconId::DrawHatch);
    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, tl("Gradie&nt..."), QStringLiteral("GRADIENT"), CadIconId::DrawGradient);
    addMenuItem(menuRysuj, tl("&Boundary"), QStringLiteral("OBWIEDNIA"), CadIconId::DrawBoundary);
    addMenuItem(menuRysuj, tl("Slo&pe"), QStringLiteral("SKARPA"), CadIconId::DrawSlope);
    addMenuItem(menuRysuj, tl("Regio&n"), QStringLiteral("REGION"), CadIconId::DrawRegion);
    addMenuItem(menuRysuj, tl("&Wipeout"), QStringLiteral("PRZYKRYJ"), CadIconId::DrawWipeout);
    addMenuItem(menuRysuj, tl("Re&vision Cloud"), QStringLiteral("CHMURKA"), CadIconId::DrawRevCloud);
    menuRysuj->addSeparator();

    auto* tekstSub = menuRysuj->addMenu(tl("Te&xt"));
    addMenuItem(tekstSub, tl("&Multiline Text..."), QStringLiteral("WTEKST"), CadIconId::DrawMText);
    addMenuItem(tekstSub, tl("&Single Line Text"), QStringLiteral("TEKST"));

    // 8. Wymiar
    auto* menuWymiar = mb->addMenu(tl("Dime&nsion"));
    addMenuItem(menuWymiar, tl("&Quick Dimension"), QStringLiteral("SWYMIAR"), CadIconId::DimQuick);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("Pic&ked Object"), QStringLiteral("WYMIAR"), CadIconId::DimLinear);
    addMenuItem(menuWymiar, tl("&Linear"), QStringLiteral("WYMLINIOWY"), CadIconId::DimLinear);
    addMenuItem(menuWymiar, tl("Ali&gned"), QStringLiteral("WYMNORMALNY"), CadIconId::DimAligned);
    addMenuItem(menuWymiar, tl("Arc Lengt&h"), QStringLiteral("WYMŁUK"), CadIconId::DimArcLength);
    addMenuItem(menuWymiar, tl("&Ordinate"), QStringLiteral("WYMWSP"), CadIconId::DimOrdinate);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("&Radius"), QStringLiteral("WYMPROMIEŃ"), CadIconId::DimRadius);
    addMenuItem(menuWymiar, tl("&Jogged"), QStringLiteral("WYMZŁAM"), CadIconId::DimJogged);
    addMenuItem(menuWymiar, tl("&Diameter"), QStringLiteral("WYMŚREDNICA"), CadIconId::DimDiameter);
    addMenuItem(menuWymiar, tl("&Angular"), QStringLiteral("WYMKĄT"), CadIconId::DimAngular);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("&Base"), QStringLiteral("WYMBAZA"), CadIconId::DimBaseline);
    addMenuItem(menuWymiar, tl("&Continue"), QStringLiteral("WYMSZEREG"), CadIconId::DimContinue);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("Dimension &Space"), QStringLiteral("WYMOBSZAR"), CadIconId::DimSpace);
    addMenuItem(menuWymiar, tl("Dimension Brea&k"), QStringLiteral("WYMPRZERWIJ"), CadIconId::DimBreak);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("Multilead&er"), QStringLiteral("WLODN"), CadIconId::MLeaderStyle);
    addMenuItem(menuWymiar, tl("&Tolerance..."), QStringLiteral("TOLERANCJA"), CadIconId::DimTolerance);
    addMenuItem(menuWymiar, tl("Center &Mark"), QStringLiteral("WYMŚRODEK"), CadIconId::DimCenterMark);
    addMenuItem(menuWymiar, tl("&Inspection"), QStringLiteral("WYMKONTROLA"), CadIconId::DimInspection);
    addMenuItem(menuWymiar, tl("Jogged Linear"), QStringLiteral("WYMLINZŁAM"), CadIconId::DimJoggedLinear);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("Obli&que"), QStringLiteral("WYMPOCHYL"), CadIconId::DimOblique);

    auto* polTekstuSub = menuWymiar->addMenu(tl("Te&xt Position"));
    addMenuItem(polTekstuSub, tl("&Home"), QStringLiteral("WYMTEKSTSTART"), CadIconId::DimTextHome);
    addMenuItem(polTekstuSub, tl("&Angle"), QStringLiteral("WYMTEKSTKĄT"), CadIconId::DimTextAngle);
    polTekstuSub->addSeparator();
    addMenuItem(polTekstuSub, tl("L&eft"), QStringLiteral("WYMTEKSTLEWA"), CadIconId::DimTextLeft);
    addMenuItem(polTekstuSub, tl("Ce&nter"), QStringLiteral("WYMTEKSTCENTRUM"), CadIconId::DimTextCenter);
    addMenuItem(polTekstuSub, tl("R&ight"), QStringLiteral("WYMTEKSTPRAWA"), CadIconId::DimTextRight);

    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("Dimension &Style..."), QStringLiteral("STYLWYM"), CadIconId::DimStyle);
    addMenuItem(menuWymiar, tl("&Override"), QStringLiteral("WYMZAMIEŃ"), CadIconId::DimOverride);
    addMenuItem(menuWymiar, tl("&Update"), QStringLiteral("WYMAKTUALIZUJ"), CadIconId::DimUpdate);
    addMenuItem(menuWymiar, tl("Reassociate Dime&nsions"), QStringLiteral("WYMSKOJARZ"), CadIconId::DimReassociate);

    // 9. Zmiana
    auto* menuZmiana = mb->addMenu(tl("&Modify"));
    addMenuItem(menuZmiana, tl("&Properties"), QStringLiteral("WŁAŚCIWOŚCI"), CadIconId::PropertiesPalette);
    addMenuItem(menuZmiana, tl("&Match Properties"), QStringLiteral("UZGODNIJ"), CadIconId::MatchProperties);
    addMenuItem(menuZmiana, tl("Change to B&yLayer"), QStringLiteral("USTJAKWARSTWA"), CadIconId::SetByLayer);

    auto* obiektSub = menuZmiana->addMenu(tl("&Object"));
    addMenuItem(obiektSub, tl("&Polyline"), QStringLiteral("EDPLIN"));
    addMenuItem(obiektSub, tl("&Spline"), QStringLiteral("EDSPLAJN"));
    addMenuItem(obiektSub, tl("Hatc&h..."), QStringLiteral("EDKRESK"));

    auto* przytnijSub = menuZmiana->addMenu(tl("&Clip"));
    addMenuItem(przytnijSub, tl("&Image"), QStringLiteral("PRZYTNIJOBRAZ"));
    addMenuItem(przytnijSub, tl("&Reference"), QStringLiteral("PRZYTNIJODN"));

    menuZmiana->addSeparator();
    auto* skalaOpisSub = menuZmiana->addMenu(tl("Annotative &Object Scale"));
    addMenuItem(skalaOpisSub, tl("&Add/Delete Scales..."), QStringLiteral("SKALAOBIEKTU"));

    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, tl("&Erase"), QStringLiteral("WYMAŻ"), CadIconId::ModErase);
    addMenuItem(menuZmiana, tl("&Copy"), QStringLiteral("KOPIUJ"), CadIconId::ModCopy);
    addMenuItem(menuZmiana, tl("M&irror"), QStringLiteral("LUSTRO"), CadIconId::ModMirror);
    addMenuItem(menuZmiana, tl("Off&set"), QStringLiteral("ODSUŃ"), CadIconId::ModOffset);
    addMenuItem(menuZmiana, tl("&Array..."), QStringLiteral("SZYK"), CadIconId::ModArray);
    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, tl("Mo&ve"), QStringLiteral("PRZESUŃ"), CadIconId::ModMove);
    addMenuItem(menuZmiana, tl("&Rotate"), QStringLiteral("OBRÓĆ"), CadIconId::ModRotate);
    addMenuItem(menuZmiana, tl("Sca&le"), QStringLiteral("SKALA"), CadIconId::ModScale);
    addMenuItem(menuZmiana, tl("Stretc&h"), QStringLiteral("ROZCIĄGNIJ"), CadIconId::ModStretch);
    addMenuItem(menuZmiana, tl("Len&gthen"), QStringLiteral("PRZEDŁUŻ"), CadIconId::ModLengthen);
    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, tl("&Trim"), QStringLiteral("UTNIJ"), CadIconId::ModTrim);
    addMenuItem(menuZmiana, tl("Exten&d"), QStringLiteral("WYDŁUŻ"), CadIconId::ModExtend);
    addMenuItem(menuZmiana, tl("Brea&k"), QStringLiteral("PRZERWIJ"), CadIconId::ModBreak);
    addMenuItem(menuZmiana, tl("&Join"), QStringLiteral("POŁĄCZ"), CadIconId::ModJoin);
    addMenuItem(menuZmiana, tl("&Chamfer"), QStringLiteral("FAZUJ"), CadIconId::ModChamfer);
    addMenuItem(menuZmiana, tl("&Fillet"), QStringLiteral("ZAOKRĄGLIJ"), CadIconId::ModFillet);
    menuZmiana->addSeparator();

    auto* operacje3dSub = menuZmiana->addMenu(tl("&3D Operations"));
    addMenuItem(operacje3dSub, tl("&3D Rotate"), QStringLiteral("OBRÓT3D"));
    addMenuItem(operacje3dSub, tl("3D &Mirror"), QStringLiteral("LUSTRO3D"));

    auto* edycjaRegionowSub = menuZmiana->addMenu(tl("Regio&n Editing"));
    addMenuItem(edycjaRegionowSub, tl("&Union"), QStringLiteral("SUMA"));
    addMenuItem(edycjaRegionowSub, tl("&Subtract"), QStringLiteral("RÓŻNICA"));
    addMenuItem(edycjaRegionowSub, tl("&Intersect"), QStringLiteral("ILOCZYN"));

    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, tl("Cha&nge Space"), QStringLiteral("ZMIEŃOBSZAR"), CadIconId::ChangeSpace);
    addMenuItem(menuZmiana, tl("E&xplode"), QStringLiteral("ROZBIJ"), CadIconId::ModExplode);

    // 10. Okno
    auto* menuOkno = mb->addMenu(tl("&Window"));
    addMenuItem(menuOkno, tl("&Close"), QStringLiteral("ZAMKNIJ"), std::nullopt, QKeySequence{QStringLiteral("Ctrl+F4")});
    addMenuItem(menuOkno, tl("C&lose All"), QStringLiteral("ZAMKNIJWSZYSTKO"));
    menuOkno->addSeparator();

    auto* zablokujPolSub = menuOkno->addMenu(tl("Loc&k Location"));
    populateLockPositionSubmenu(zablokujPolSub, false);

    menuOkno->addSeparator();
    addMenuItem(menuOkno, tl("&Cascade"), QStringLiteral("OKNAKASKADOWO"));
    addMenuItem(menuOkno, tl("Tile &Horizontally"), QStringLiteral("OKNAPOZIOMO"));
    addMenuItem(menuOkno, tl("Tile &Vertically"), QStringLiteral("OKNAPIONOWO"));
    addMenuItem(menuOkno, tl("&Arrange Icons"), QStringLiteral("UPORZĄDKUJIKONY"));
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
    addMenuItem(menuPomoc, tl("&Help"), QStringLiteral("HELP"), CadIconId::HelpQuestion, QKeySequence{QStringLiteral("F1")});
    addMenuItem(menuPomoc, tl("&New Features Workshop"), QStringLiteral("WARSZTAT"));
    menuPomoc->addSeparator();

    auto* zasobySub = menuPomoc->addMenu(tl("Additional &Resources"));
    addMenuItem(zasobySub, tl("&Support Knowledge Base"), QStringLiteral("BAZAWIEDZY"));
    addMenuItem(zasobySub, tl("&Online Training Resources"), QStringLiteral("SZKOLENIA"));
    addMenuItem(zasobySub, tl("Online &Developer Center"), QStringLiteral("CENTRUMDEV"));
    addMenuItem(zasobySub, tl("Developer &Help"), QStringLiteral("POMOCDEV"));
    addMenuItem(zasobySub, tl("&International User Groups"), QStringLiteral("GRUPYUŻYTKOWNIKÓW"));

    menuPomoc->addSeparator();
    addMenuItem(menuPomoc, tl("Send &Feedback"), QStringLiteral("OPINIA"));
    menuPomoc->addSeparator();
    addMenuItem(menuPomoc, tl("&Customer Involvement Program..."), QStringLiteral("ZAANGAŻOWANIEKLIENTÓW"));
    menuPomoc->addSeparator();
    addMenuItem(menuPomoc, tl("&About"), QStringLiteral("O_PROGRAMIE"));

    // =========================================================================
    // Right corner: Collapsible Search Box (▸ [Type a keyword or phrase] 🔍) + '? ▾' Help Dropdown
    // (1:1 as in Screenshots 3 & 4!)
    // =========================================================================
    auto* rightCorner = new QWidget{mb};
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
    // No help system yet.
    searchEdit_->setEnabled(false);
    searchEdit_->setToolTip(comingSoonToolTip(tl("Search Help")));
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
        tl("Click to open the manual, download offline help, language packs or the performance analyzer."),
        QStringLiteral("HELP")
    ));
    connect(helpDropdownButton_, &QToolButton::clicked, this, &MainWindow::showHelpDropdownMenu);
    rightLayout->addWidget(helpDropdownButton_);

    mb->setCornerWidget(rightCorner, Qt::TopRightCorner);
}


} // namespace microcad::ui
