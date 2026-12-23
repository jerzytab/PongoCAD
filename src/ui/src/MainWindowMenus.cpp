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
    // show the flat list of all 38 AutoCAD toolbars + separator + Zablokuj położenie > + Dostosuj...
    // (1:1 as in Screenshot 2).
    // When user right-clicks on empty toolbar space/handle, show the compact 3-item menu (AutoCAD >).
    if (toolbar->actionAt(localPos) != nullptr) {
        QMenu menu{this};
        populateAutoCadToolbarsSubmenu(&menu);
        menu.addSeparator();
        auto* lockSub = menu.addMenu(tl("Zablokuj położenie"));
        populateLockPositionSubmenu(lockSub, true);
        auto* customizeAct = menu.addAction(tl("Dostosuj..."));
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
        {tl("Dopasowanie kamery"), nullptr},
        {tl("Edycja brył"), nullptr},
        {tl("Edycja odnośnika"), nullptr},
        {tl("Lokalizacja"), nullptr},
        {QStringLiteral("LUW"), nullptr},
        {tl("LUW II"), nullptr},
        {tl("Modelowanie"), nullptr},
        {tl("Nawigacja 3D"), nullptr},
        {tl("Obszary robocze"), workspacesToolbar_},
        {tl("Odniesienie"), nullptr},
        {tl("Odwzorowanie"), nullptr},
        {tl("Orbita"), nullptr},
        {tl("Porządek rysowania"), drawOrderToolbar_},
        {tl("Renderowanie"), nullptr},
        {tl("Rysuj"), drawToolbar_},
        {tl("Rzutnie"), nullptr},
        {tl("Spacer i przelot"), nullptr},
        {QStringLiteral("Standard"), standardToolbar_},
        {tl("Standardowy opis"), nullptr},
        {tl("Standardy CAD"), nullptr},
        {tl("Style"), stylesToolbar_},
        {tl("Style wizualne"), nullptr},
        {tl("Światła"), nullptr},
        {tl("Tekst"), nullptr},
        {tl("Układy"), nullptr},
        {tl("Warstwy"), layersToolbar_},
        {tl("Warstwy II"), nullptr},
        {QStringLiteral("Web"), nullptr},
        {tl("Widok"), nullptr},
        {tl("Wielolinia odniesienia"), nullptr},
        {tl("Właściwości"), propertiesToolbar_},
        {tl("Wstaw"), nullptr},
        {tl("Wymiar"), nullptr},
        {tl("Zapytania"), nullptr},
        {tl("Zmiana II"), nullptr},
        {tl("Zmień"), modifyToolbar_},
        {tl("Znajdź tekst"), nullptr},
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
            ? tl("Ruchome paski narzędzi/panele")
            : tl("&Ruchome paski narzędzi")
    );
    floatingTbAct->setCheckable(true);
    floatingTbAct->setChecked(lockFloatingToolbars_);
    connect(floatingTbAct, &QAction::toggled, this, [this](bool checked) {
        lockFloatingToolbars_ = checked;
        applyLockState();
    });

    auto* dockedTbAct = lockMenu->addAction(
        toolbarVariant
            ? tl("Zamocowane paski narzędzi/panele")
            : tl("&Zamocowane paski narzędzi")
    );
    dockedTbAct->setCheckable(true);
    dockedTbAct->setChecked(lockDockedToolbars_);
    connect(dockedTbAct, &QAction::toggled, this, [this](bool checked) {
        lockDockedToolbars_ = checked;
        applyLockState();
    });

    auto* floatingWinAct = lockMenu->addAction(
        toolbarVariant
            ? tl("Okna ruchome")
            : tl("R&uchome okna")
    );
    floatingWinAct->setCheckable(true);
    floatingWinAct->setChecked(lockFloatingWindows_);
    connect(floatingWinAct, &QAction::toggled, this, [this](bool checked) {
        lockFloatingWindows_ = checked;
        applyLockState();
    });

    auto* dockedWinAct = lockMenu->addAction(
        toolbarVariant
            ? tl("Okna zadokowane")
            : tl("Z&amocowane okna")
    );
    dockedWinAct->setCheckable(true);
    dockedWinAct->setChecked(lockDockedWindows_);
    connect(dockedWinAct, &QAction::toggled, this, [this](bool checked) {
        lockDockedWindows_ = checked;
        applyLockState();
    });

    auto* allSub = lockMenu->addMenu(
        toolbarVariant ? tl("Wszystko") : tl("&Wszystko")
    );
    auto* lockAllAct = allSub->addAction(tl("&Zablokuj"));
    connect(lockAllAct, &QAction::triggered, this, [this]() {
        lockFloatingToolbars_ = true;
        lockDockedToolbars_ = true;
        lockFloatingWindows_ = true;
        lockDockedWindows_ = true;
        applyLockState();
    });

    auto* unlockAllAct = allSub->addAction(tl("&Odblokuj"));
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

    auto* autoCadSub = menu->addMenu(tl("Paski narzędzi"));
    populateAutoCadToolbarsSubmenu(autoCadSub);

    menu->addSeparator();

    auto* lockSub = menu->addMenu(tl("Zablokuj położenie"));
    populateLockPositionSubmenu(lockSub, true);

    auto* customizeAct = menu->addAction(tl("Dostosuj..."));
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

    addItem(tl("Pomoc"), QStringLiteral("HELP"));
    addItem(tl("Pobierz pomoc w trybie offline"), QStringLiteral("POMOCOFFLINE"));
    menu.addSeparator();
    addItem(tl("Wyślij opinię"), QStringLiteral("OPINIA"));
    addItem(tl("Pobierz pakiety językowe"), QStringLiteral("PAKIETYJĘZYKOWE"));
    addItem(tl("Analizator wydajności"), QStringLiteral("ANALIZATORWYDAJNOŚCI"));
    menu.addSeparator();
    addItem(tl("Ustawienia prywatności..."), QStringLiteral("PRYWATNOŚĆ"));
    menu.addSeparator();
    addItem(tl("MicroCAD  — informacje"), QStringLiteral("O_PROGRAMIE"));

    if (helpDropdownButton_) {
        menu.exec(helpDropdownButton_->mapToGlobal(QPoint{0, helpDropdownButton_->height()}));
    }
}

void MainWindow::showLayoutTabsMenu(const QPoint& globalPos) {
    // Dark popup menu for bottom-left Model / Układ1 / Układ2 bar (1:1 as in Screenshot 1)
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

    addItem(tl("&Nowy układ"), QStringLiteral("NOWYUKŁAD"), CadIconId::DrawPoint);
    addItem(tl("Z &szablonu..."), QStringLiteral("UKŁADSZABLON"), CadIconId::LayoutFromTemplate);
    menu.addSeparator();
    addItem(tl("Men&edżer ustawień strony..."), QStringLiteral("USTAWIENIASTRONY"), CadIconId::PageSetup);
    addItem(tl("Wybierz &wszystkie układy"), QStringLiteral("WYBIERZUKŁADY"), CadIconId::OptionsCheck);
    addItem(tl("Opubliku&j wybrane układy..."), QStringLiteral("OPUBLIKUJ"), CadIconId::PlotPrint, false);
    menu.addSeparator();
    addItem(tl("Zakotwicz p&owyżej paska stanu"), QStringLiteral("UKŁADNADPASKIEM"), CadIconId::SetByLayer);
    addItem(tl("•  Zakotwicz w linii z paskiem stanu"), QStringLiteral("UKŁADWPASKU"), CadIconId::SetByLayer, true, true);
    menu.addSeparator();

    if (currentLayout() != nullptr) {
        auto* remove = menu.addAction(tl("&Usuń układ"));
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
    add(tl("Przesuń na &wierzch"), QStringLiteral("NAWIERZCH"), CadIconId::OrderFront);
    add(tl("Przesuń na &spód"), QStringLiteral("NASPÓD"), CadIconId::OrderBack);
    add(tl("Przesuń &nad obiekt"), QStringLiteral("NADOBIEKT"), CadIconId::OrderAbove);
    add(tl("Przesuń &pod obiekt"), QStringLiteral("PODOBIEKT"), CadIconId::OrderBelow);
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
            addItem(tl("Edytuj &blok"), QStringLiteral("EDYTORBLOKU"), CadIconId::BlockEditor);
            menu.addSeparator();
        } else if (entity != nullptr && std::holds_alternative<core::geometry::Table>(entity->geometry)) {
            addItem(tl("Edytuj &tabelę..."), QStringLiteral("TABEDYCJA"), CadIconId::DrawTable);
            menu.addSeparator();
        } else if (entity != nullptr && std::holds_alternative<core::geometry::Text>(entity->geometry)) {
            addItem(tl("Edytuj &tekst..."), QStringLiteral("TEKSTEDYCJA"), CadIconId::DrawMText);
            menu.addSeparator();
        }
    }
    addItem(tl("&Powtórz %1").arg(shownCommand(lastCommand_)), lastCommand_);

    auto* recentSub = menu.addMenu(tl("&Ostatnie wprowadzenia"));
    for (const QString& recentCmd : recentCommands_) {
        auto* rAct = recentSub->addAction(shownCommand(recentCmd));
        bindCommand(rAct, recentCmd);
    }

    menu.addSeparator();
    addItem(tl("W&ytnij"), QStringLiteral("WYTNIJ"), CadIconId::Cut, QKeySequence{QStringLiteral("Ctrl+X")});
    addItem(tl("&Kopiuj"), QStringLiteral("KOPIUJSCHOWEK"), CadIconId::CopyClip, QKeySequence{QStringLiteral("Ctrl+C")});
    addItem(tl("Kopiuj z punktem b&azowym"), QStringLiteral("KOPIUJBAZ"), CadIconId::CopyBase, QKeySequence{QStringLiteral("Ctrl+Shift+C")});
    addItem(tl("&Wklej"), QStringLiteral("WKLEJ"), CadIconId::PasteClip, QKeySequence{QStringLiteral("Ctrl+V")});
    addItem(tl("Wkl&ej jako blok"), QStringLiteral("WKLEJBLOK"), CadIconId::PasteBlock, QKeySequence{QStringLiteral("Ctrl+Shift+V")});
    addItem(tl("Wklej z o&ryginalnymi współrzędnymi"), QStringLiteral("WKLEJORYG"));

    if (!canvasWidget_->selectedEntityIds().empty()) {
        menu.addSeparator();
        addDrawOrderActions(menu.addMenu(tl("Porządek &wyświetlania")));
        auto* layers = menu.addMenu(tl("Warst&wa obiektu"));
        const auto add = [&](const QString& text, const QString& command, CadIconId icon) {
            auto* action = layers->addAction(CadIcons::icon(icon, 16), text);
            action->setIconVisibleInMenu(true);
            bindCommand(action, command);
        };
        add(tl("&Ustaw jako bieżącą"), QStringLiteral("WARSTWABIEŻ"), CadIconId::LayerMakeCurrent);
        add(tl("&Przenieś obiekty na bieżącą"), QStringLiteral("ZMIEŃNAWARSTWĘBIEŻ"), CadIconId::LayerChangeToCurrent);
        add(tl("&Izoluj"), QStringLiteral("IZOLUJWARSTWĘ"), CadIconId::LayerIsolate);
        add(tl("&Wyłącz"), QStringLiteral("WYŁĄCZWARSTWĘ"), CadIconId::LayerOff);
        add(tl("&Zamroź"), QStringLiteral("ZAMROŹWARSTWĘ"), CadIconId::LayerFreeze);
        add(tl("Za&blokuj"), QStringLiteral("ZABLOKUJWARSTWĘ"), CadIconId::LayerLock);
    }

    menu.addSeparator();
    addItem(tl("Co&faj Nowy fragment i zoom"), QStringLiteral("COFNIJ"), CadIconId::Undo);
    addItem(tl("O&dtwórz"), QStringLiteral("PONÓW"), CadIconId::Redo, QKeySequence{QStringLiteral("Ctrl+Y")}, false);
    addItem(tl("&Nowy fragment"), QStringLiteral("PAN"), CadIconId::Pan);
    addItem(tl("Zoo&m"), QStringLiteral("ZOOM"), CadIconId::ZoomRealtime);
    addItem(QStringLiteral("&SteeringWheels"), QStringLiteral("NAVWHEEL"), CadIconId::SteeringWheels);

    menu.addSeparator();
    auto* rejSub = menu.addMenu(tl("&Rejestrator operacji"));
    auto* recAct = rejSub->addAction(tl("&Nagraj"));
    bindCommand(recAct, QStringLiteral("REJOPER"));

    menu.addSeparator();
    addItem(tl("Szy&bki wybór..."), QStringLiteral("SZYBKIWYBÓR"), CadIconId::QuickSelect);
    addItem(tl("&Kalkulator"), QStringLiteral(" SZYBKIKALK"), CadIconId::Calculator);
    addItem(tl("&Znajdź..."), QStringLiteral("ZNAJDŹ"), CadIconId::FindText);
    addItem(tl("&Opcje..."), QStringLiteral("OPCJE"), CadIconId::OptionsCheck);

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
    searchEdit->setPlaceholderText(tl("Wyszukaj polecenie..."));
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

    addAppMenuRow(CadIconId::NewFile, tl("Nowy"), QStringLiteral("NOWY"), true);
    addAppMenuRow(CadIconId::OpenFile, tl("Otwórz"), QStringLiteral("OTWÓRZ"), true);
    addAppMenuRow(CadIconId::SaveFile, tl("Zapisz"), QStringLiteral("ZAPISZ"), false);
    addAppMenuRow(CadIconId::SaveAsFile, tl("Zapisz jako"), QStringLiteral("ZAPISZJAKO"), true);
    addAppMenuRow(CadIconId::DwgRef, tl("Import"), QStringLiteral("IMPORTUJ"), true);
    addAppMenuRow(CadIconId::ExportFile, tl("Eksportuj"), QStringLiteral("EKSPORTUJ"), true);

    auto* sep1 = new QFrame{leftCol};
    sep1->setFrameShape(QFrame::HLine);
    sep1->setStyleSheet(QStringLiteral("color: #4e5157;"));
    leftLayout->addWidget(sep1);

    addAppMenuRow(CadIconId::Publish, tl("Opublikuj"), QStringLiteral("OPUBLIKUJ"), true);
    addAppMenuRow(CadIconId::PlotPrint, tl("Drukuj"), QStringLiteral("DRUKUJ"), true);
    addAppMenuRow(CadIconId::DrawingProps, tl("Narzędzia\n  rysunkowe"), QStringLiteral("NARZĘDZIARYS"), true);

    auto* sep2 = new QFrame{leftCol};
    sep2->setFrameShape(QFrame::HLine);
    sep2->setStyleSheet(QStringLiteral("color: #4e5157;"));
    leftLayout->addWidget(sep2);

    addAppMenuRow(CadIconId::LayerDelete, tl("Zamknij"), QStringLiteral("ZAMKNIJ"), true);
    leftLayout->addStretch();

    auto* rightCol = new QWidget{centerFrame};
    rightCol->setStyleSheet(QStringLiteral("background-color: #393b40; border: none;"));
    auto* rightLayout = new QVBoxLayout{rightCol};
    rightLayout->setContentsMargins(14, 12, 14, 12);
    rightLayout->setSpacing(8);

    auto* headerLabel = new QLabel{tl("📄  Najnowsze dokumenty"), rightCol};
    headerLabel->setStyleSheet(QStringLiteral("font-size: 12px; font-weight: bold; color: #dfe1e5;"));
    rightLayout->addWidget(headerLabel);

    auto* subHeaderLabel = new QLabel{tl("Według listy uporządkowanej ▾"), rightCol};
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

    auto* optionsBtn = new QPushButton{tl("Opcje"), popup};
    optionsBtn->setStyleSheet(bottomBtnStyle);
    connect(optionsBtn, &QPushButton::clicked, popup, &QWidget::close);
    bindCommand(optionsBtn, QStringLiteral("OPCJE"));

    auto* exitBtn = new QPushButton{tl("Zakończ MicroCAD"), popup};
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
        tl("Menu aplikacji"),
        tl("Zapewnia dostęp do narzędzi związanych z zarządzaniem rysunkami i plikami"),
        tl("Kliknij, aby otworzyć menu aplikacji z listą najnowszych dokumentów, opcjami importu/eksportu oraz ustawieniami programu."),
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
        tl("Nowy"),
        tl("Tworzy nowy plik rysunku"),
        tl("Inicjuje czysty dokument 2D z domyślną warstwą 0 i jednostkami metrycznymi."),
        QStringLiteral("NOWY")
    );
    addQatBtn(
        CadIconId::OpenFile,
        tl("Otwórz"),
        tl("Otwiera istniejący plik rysunku"),
        tl("Wczytuje rysunek w formacie natywnym JSON lub wymiany DXF."),
        QStringLiteral("OTWÓRZ")
    );
    addQatBtn(
        CadIconId::SaveFile,
        tl("Zapisz"),
        tl("Zapisuje bieżący rysunek"),
        tl("Zapisuje wszystkie wprowadzone zmiany w bieżącym pliku dokumentu."),
        QStringLiteral("ZAPISZ")
    );
    addQatBtn(
        CadIconId::SaveAsFile,
        tl("Zapisz jako"),
        tl("Zapisuje kopię bieżącego rysunku pod nową nazwą"),
        tl("Pozwala wybrać nową lokalizację oraz format zapisu pliku (JSON lub DXF)."),
        QStringLiteral("ZAPISZJAKO")
    );
    addQatBtn(
        CadIconId::PlotPrint,
        tl("Drukuj"),
        tl("Drukuje rysunek na ploterze, drukarce lub do pliku"),
        tl("Konfiguruje obszar wydruku, skalę oraz tabelę stylów wydruku."),
        QStringLiteral("DRUKUJ")
    );
    addQatBtn(
        CadIconId::Undo,
        tl("Cofnij"),
        tl("Cofa ostatnią operację edycyjną lub rysunkową"),
        tl("Przywraca stan dokumentu sprzed wykonania ostatniego polecenia na stosie UndoStack."),
        QStringLiteral("COFNIJ")
    );
    addQatBtn(
        CadIconId::Redo,
        tl("Ponów"),
        tl("Ponawia ostatnio cofnięte polecenie"),
        tl("Odtwarza działanie polecenia wycofanego za pomocą polecenia COFNIJ."),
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
    auto* menuPlik = mb->addMenu(tl("&Plik"));
    addMenuItem(menuPlik, tl("&Nowy..."), QStringLiteral("NOWY"), CadIconId::NewFile, QKeySequence{QStringLiteral("Ctrl+N")});
    addMenuItem(menuPlik, tl("Now&y zestaw arkuszy..."), QStringLiteral("NOWYZESTAWARKUSZY"));
    addMenuItem(menuPlik, tl("&Otwórz..."), QStringLiteral("OTWÓRZ"), CadIconId::OpenFile, QKeySequence{QStringLiteral("Ctrl+O")});
    addMenuItem(menuPlik, tl("Otwórz zest&aw arkuszy..."), QStringLiteral("OTWÓRZZESTAW"));
    addMenuItem(menuPlik, tl("Wczytaj zestaw znaczn&ików..."), QStringLiteral("OTWÓRZZNACZNIKI"), CadIconId::MarkupSet);
    addMenuItem(menuPlik, tl("Za&mknij"), QStringLiteral("ZAMKNIJ"));
    addMenuItem(menuPlik, tl("Wczytaj &częściowo"), QStringLiteral("WCZYTAJCZĘŚCIOWO"), std::nullopt, {}, false);
    menuPlik->addSeparator();
    addMenuItem(menuPlik, tl("&Importuj..."), QStringLiteral("IMPORTUJ"));
    menuPlik->addSeparator();
    addMenuItem(menuPlik, tl("&Zapisz"), QStringLiteral("ZAPISZ"), CadIconId::SaveFile, QKeySequence{QStringLiteral("Ctrl+S")});
    addMenuItem(menuPlik, tl("Zapisz &jako..."), QStringLiteral("ZAPISZJAKO"), CadIconId::SaveAsFile, QKeySequence{QStringLiteral("Ctrl+Shift+S")});
    addMenuItem(menuPlik, QStringLiteral("e&Transmit..."), QStringLiteral("ETRANSMIT"), CadIconId::ETransmit);
    addMenuItem(menuPlik, tl("Op&ublikuj w sieci WWW..."), QStringLiteral("PUBLIKUJWWW"), CadIconId::PublishWeb);
    addMenuItem(menuPlik, tl("&Eksportuj..."), QStringLiteral("EKSPORTUJ"), CadIconId::ExportFile);
    addMenuItem(menuPlik, tl("Eksportuj ukła&d do modelu..."), QStringLiteral("EKSPORTUJUKŁAD"), CadIconId::ExportLayout, {}, false);
    menuPlik->addSeparator();
    addMenuItem(menuPlik, tl("Menedżer ustawień stron&y..."), QStringLiteral("USTAWIENIASTRONY"), CadIconId::PageSetup);
    addMenuItem(menuPlik, tl("Menedżer p&loterów..."), QStringLiteral("MENEDŻERPLOTERÓW"), CadIconId::PlotterMgr);
    addMenuItem(menuPlik, tl("Menedżer &stylów wydruku..."), QStringLiteral("STYLEWYDRUKU"), CadIconId::PlotStyleMgr);
    addMenuItem(menuPlik, tl("Pod&gląd wydruku"), QStringLiteral("PODGLĄD"), CadIconId::PrintPreview);
    addMenuItem(menuPlik, tl("&Drukuj..."), QStringLiteral("DRUKUJ"), CadIconId::PlotPrint, QKeySequence{QStringLiteral("Ctrl+P")});
    addMenuItem(menuPlik, tl("Opu&blikuj..."), QStringLiteral("OPUBLIKUJ"), CadIconId::Publish);
    addMenuItem(menuPlik, tl("Pokaż szczegóły wydruku i publikacji..."), QStringLiteral("SZCZEGÓŁYWYDRUKU"), CadIconId::PublishDetails);
    menuPlik->addSeparator();

    auto* narzedziaRysMenu = menuPlik->addMenu(tl("Narzędzia &rysunkowe"));
    addMenuItem(narzedziaRysMenu, tl("&Testuj"), QStringLiteral("TESTUJ"));
    addMenuItem(narzedziaRysMenu, tl("&Odzyskaj..."), QStringLiteral("ODZYSKAJ"));
    addMenuItem(narzedziaRysMenu, tl("Odzyskaj z rysunkami &Xref..."), QStringLiteral("ODZYSKAJWSZYSTKO"));
    addMenuItem(narzedziaRysMenu, tl("&Menedżer odzyskiwania rysunku..."), QStringLiteral("ODZYSKIWANIERYS"));
    addMenuItem(narzedziaRysMenu, tl("&Usuń..."), QStringLiteral("OCZYŚĆ"));

    addMenuItem(menuPlik, tl("&Wyślij..."), QStringLiteral("WYŚLIJ"));
    addMenuItem(menuPlik, tl("Właściwoś&ci projektu..."), QStringLiteral("WŁAŚCIWOŚCIRYS"), CadIconId::DrawingProps);
    menuPlik->addSeparator();
    auto* recentMenu = menuPlik->addMenu(tl("Ostatnie &rysunki"));
    connect(recentMenu, &QMenu::aboutToShow, this, [this, recentMenu] { populateRecentFilesMenu(recentMenu); });
    menuPlik->addSeparator();
    auto* exitAction = addMenuItem(menuPlik, tl("Zakoń&cz"), QStringLiteral("ZAKOŃCZ"), std::nullopt, QKeySequence{QStringLiteral("Ctrl+Q")});
    connect(exitAction, &QAction::triggered, this, &QWidget::close);

    // 2. Edycja
    auto* menuEdycja = mb->addMenu(tl("&Edycja"));
    addMenuItem(menuEdycja, tl("Co&faj Nowy fragment i zoom"), QStringLiteral("COFNIJ"), CadIconId::Undo, QKeySequence{QStringLiteral("Ctrl+Z")});
    addMenuItem(menuEdycja, tl("O&dtwórz"), QStringLiteral("PONÓW"), CadIconId::Redo, QKeySequence{QStringLiteral("Ctrl+Y")}, false);
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, tl("W&ytnij"), QStringLiteral("WYTNIJ"), CadIconId::Cut, QKeySequence{QStringLiteral("Ctrl+X")});
    addMenuItem(menuEdycja, tl("&Kopiuj"), QStringLiteral("KOPIUJSCHOWEK"), CadIconId::CopyClip, QKeySequence{QStringLiteral("Ctrl+C")});
    addMenuItem(menuEdycja, tl("Kopiuj z punktem b&azowym"), QStringLiteral("KOPIUJBAZ"), CadIconId::CopyBase, QKeySequence{QStringLiteral("Ctrl+Shift+C")});
    addMenuItem(menuEdycja, tl("Kopiuj p&ołączenie"), QStringLiteral("KOPIUJPOŁ"), CadIconId::CopyLink);
    addMenuItem(menuEdycja, tl("&Wklej"), QStringLiteral("WKLEJ"), CadIconId::PasteClip, QKeySequence{QStringLiteral("Ctrl+V")});
    addMenuItem(menuEdycja, tl("Wkl&ej jako blok"), QStringLiteral("WKLEJBLOK"), CadIconId::PasteBlock, QKeySequence{QStringLiteral("Ctrl+Shift+V")});
    addMenuItem(menuEdycja, tl("Wklej jako &hiperłącze"), QStringLiteral("WKLEJHIPERŁ"), std::nullopt, {}, false);
    addMenuItem(menuEdycja, tl("Wklej z o&ryginalnymi współrzędnymi"), QStringLiteral("WKLEJORYG"));
    addMenuItem(menuEdycja, tl("Wklej &specjalnie..."), QStringLiteral("WKLEJSPEC"), CadIconId::PasteSpecial);
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, tl("Wy&czyść"), QStringLiteral("WYMAŻ"), CadIconId::ModErase, QKeySequence{QStringLiteral("Del")});
    addMenuItem(menuEdycja, tl("Wy&bierz wszystko"), QStringLiteral("WYBIERZWSZYSTKO"), CadIconId::SelectAll, QKeySequence{QStringLiteral("Ctrl+A")});
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, tl("Połączenia &OLE..."), QStringLiteral("POŁĄCZENIAOLE"), std::nullopt, {}, false);
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, tl("&Znajdź..."), QStringLiteral("ZNAJDŹ"), CadIconId::FindText);

    // 3. Widok
    auto* menuWidok = mb->addMenu(tl("&Widok"));
    addMenuItem(menuWidok, tl("Prz&erysuj"), QStringLiteral("PRZERYSUJ"), CadIconId::Redraw);
    addMenuItem(menuWidok, tl("&Regen"), QStringLiteral("REGEN"));
    addMenuItem(menuWidok, tl("Regen &wszystko"), QStringLiteral("REGENWSZYSTKO"));
    menuWidok->addSeparator();

    auto* zoomSub = menuWidok->addMenu(tl("&Zoom"));
    addMenuItem(zoomSub, tl("&Czas rzeczywisty"), QStringLiteral("ZOOMCZAS"), CadIconId::ZoomRealtime);
    addMenuItem(zoomSub, tl("&Poprzedni"), QStringLiteral("ZOOMPOPRZ"), CadIconId::ZoomPrevious);
    addMenuItem(zoomSub, tl("&Okno"), QStringLiteral("ZOOMOKNO"), CadIconId::ZoomWindow);
    zoomSub->addSeparator();
    auto* zoomExtAct = addMenuItem(zoomSub, tl("&Zakres"), QStringLiteral("ZOOMZAKRES"));
    connect(zoomExtAct, &QAction::triggered, this, [this]() {
        if (canvasWidget_) {
            canvasWidget_->zoomExtents();
        }
    });

    auto* panSub = menuWidok->addMenu(tl("Nowy &fragment"));
    addMenuItem(panSub, tl("&Czas rzeczywisty"), QStringLiteral("PAN"), CadIconId::Pan);
    addMenuItem(panSub, tl("&Punkt"), QStringLiteral("PANPUNKT"));

    addMenuItem(menuWidok, QStringLiteral("&SteeringWheels"), QStringLiteral("NAVWHEEL"), CadIconId::SteeringWheels);
    addMenuItem(menuWidok, QStringLiteral("Show&Motion"), QStringLiteral("SHOWMOTION"), CadIconId::ShowMotion);

    auto* orbitaSub = menuWidok->addMenu(tl("Or&bita"));
    addMenuItem(orbitaSub, tl("&Ograniczona orbita"), QStringLiteral("3DORBITA"));
    addMenuItem(orbitaSub, tl("&Swobodna orbita"), QStringLiteral("3DFORBITA"));
    addMenuItem(orbitaSub, tl("&Ciągła orbita"), QStringLiteral("3DCORBITA"));

    auto* kameraSub = menuWidok->addMenu(tl("&Kamera"));
    addMenuItem(kameraSub, tl("Dostosuj &odległość"), QStringLiteral("KAMERAODL"));

    auto* spacerSub = menuWidok->addMenu(tl("Spacer i prze&lot"));
    addMenuItem(spacerSub, tl("&Spacer"), QStringLiteral("3DSPACER"));
    addMenuItem(spacerSub, tl("&Przelot"), QStringLiteral("3DPRZELOT"));

    addMenuItem(menuWidok, tl("Pod&gląd"), QStringLiteral("PODGLĄDWIDOKU"));
    menuWidok->addSeparator();
    addMenuItem(menuWidok, tl("Wy&czyść ekran"), QStringLiteral("CZYŚĆEKRAN"), std::nullopt, QKeySequence{QStringLiteral("Ctrl+0")});
    menuWidok->addSeparator();

    auto* rzutnieSub = menuWidok->addMenu(tl("Rzu&tnie"));
    addMenuItem(rzutnieSub, tl("&1 rzutnia"), QStringLiteral("RZUTNIE1"));
    addMenuItem(rzutnieSub, tl("&2 rzutnie"), QStringLiteral("RZUTNIE2"));
    addMenuItem(rzutnieSub, tl("&3 rzutnie"), QStringLiteral("RZUTNIE3"));
    addMenuItem(rzutnieSub, tl("&4 rzutnie"), QStringLiteral("RZUTNIE4"));

    addMenuItem(menuWidok, tl("&Nazwane widoki..."), QStringLiteral("WIDOK"), CadIconId::NamedViews);

    auto* widoki3dSub = menuWidok->addMenu(tl("Widoki &3D"));
    addMenuItem(widoki3dSub, tl("&Góra"), QStringLiteral("WIDOKGÓRA"));
    addMenuItem(widoki3dSub, tl("&Dół"), QStringLiteral("WIDOKDÓŁ"));
    addMenuItem(widoki3dSub, tl("&Lewy"), QStringLiteral("WIDOKLEWY"));
    addMenuItem(widoki3dSub, tl("&Prawy"), QStringLiteral("WIDOKPRAWY"));
    addMenuItem(widoki3dSub, tl("&Przód"), QStringLiteral("WIDOKPRZÓD"));
    addMenuItem(widoki3dSub, tl("&Tył"), QStringLiteral("WIDOKTYŁ"));

    addMenuItem(menuWidok, tl("&Utwórz kamerę"), QStringLiteral("KAMERA"), CadIconId::CreateCamera);
    menuWidok->addSeparator();

    auto* opisoweSub = menuWidok->addMenu(tl("Pokaż ob&iekty opisowe"));
    addMenuItem(opisoweSub, tl("&Zawsze"), QStringLiteral("ANNOALLVISIBLE"));

    menuWidok->addSeparator();
    addMenuItem(menuWidok, tl("Ukry&j"), QStringLiteral("UKRYJ"), CadIconId::Hide3D);

    auto* styleWizSub = menuWidok->addMenu(tl("&Style wizualne"));
    addMenuItem(styleWizSub, tl("&Model szkieletowy 2D"), QStringLiteral("STYLWIZ2D"));
    addMenuItem(styleWizSub, tl("&Szkieletowy"), QStringLiteral("STYLWIZ3D"));
    addMenuItem(styleWizSub, tl("&Ukryty"), QStringLiteral("STYLWIZUKRYTY"));

    auto* renderujSub = menuWidok->addMenu(tl("Ren&deruj"));
    addMenuItem(renderujSub, tl("&Renderuj"), QStringLiteral("RENDERUJ"));

    addMenuItem(menuWidok, tl("&Animacje na torze ruchu..."), QStringLiteral("ANIMACJATORU"), CadIconId::MotionPath);
    menuWidok->addSeparator();

    auto* wyswietlSub = menuWidok->addMenu(tl("&Wyświetl"));
    addMenuItem(wyswietlSub, tl("Ikona &LUW"), QStringLiteral("IKONALUW"));
    addMenuItem(wyswietlSub, QStringLiteral("&ViewCube"), QStringLiteral("NAVVCUBE"));
    addMenuItem(wyswietlSub, tl("Okno &tekstowe"), QStringLiteral("OKNOTEKST"));

    addMenuItem(menuWidok, tl("&Paski narzędzi..."), QStringLiteral("DOSTOSUJ"), CadIconId::ToolbarsConfig);

    // 4. Wstaw
    auto* menuWstaw = mb->addMenu(tl("W&staw"));
    addMenuItem(menuWstaw, tl("&Blok..."), QStringLiteral("WSTAW"), CadIconId::DrawInsertBlock);
    addMenuItem(menuWstaw, tl("Z b&iblioteki"), QStringLiteral("BIBLIOTEKA"), CadIconId::Library);
    addMenuItem(menuWstaw, tl("&Marketplace..."), QStringLiteral("MARKETPLACE"), CadIconId::Marketplace);
    addMenuItem(menuWstaw, tl("Od&niesienie do pliku DWG..."), QStringLiteral("XDOŁĄCZ"), CadIconId::DwgRef);
    addMenuItem(menuWstaw, tl("Podkładanie DW&F..."), QStringLiteral("DOŁĄCZDWF"), CadIconId::DwfUnderlay);
    addMenuItem(menuWstaw, tl("Podkładanie D&GN..."), QStringLiteral("DOŁĄCZDGN"), CadIconId::DgnUnderlay);
    addMenuItem(menuWstaw, tl("&Odniesienie do obrazu rastrowego..."), QStringLiteral("DOŁĄCZOBRAZ"), CadIconId::RasterImage);
    addMenuItem(menuWstaw, tl("Dopasu&j obraz dwoma punktami"), QStringLiteral("DOPASUJOBRAZ"), CadIconId::RasterImage);
    addMenuItem(menuWstaw, tl("&Pole..."), QStringLiteral("WSTAWPOLE"), CadIconId::FieldText);
    menuWstaw->addSeparator();

    auto* ukladSub = menuWstaw->addMenu(tl("&Układ"));
    addMenuItem(ukladSub, tl("&Nowy układ"), QStringLiteral("NOWYUKŁAD"), CadIconId::NewLayout);
    addMenuItem(ukladSub, tl("Układ z &szablonu..."), QStringLiteral("UKŁADSZABLON"), CadIconId::LayoutFromTemplate);
    addMenuItem(ukladSub, tl("Kreator Utwórz &układ"), QStringLiteral("KREATORUKŁADU"));

    menuWstaw->addSeparator();
    addMenuItem(menuWstaw, QStringLiteral("&3D Studio..."), QStringLiteral("3DSIN"), CadIconId::Import3ds);
    addMenuItem(menuWstaw, tl("Plik &ACIS..."), QStringLiteral("ACISIN"), CadIconId::ImportSat);
    addMenuItem(menuWstaw, tl("Drawing &Exchange Binary (DXB)..."), QStringLiteral("DXBIN"), CadIconId::ImportDxb);
    addMenuItem(menuWstaw, tl("Metaplik &Windows..."), QStringLiteral("WMFIN"), CadIconId::ImportWmf);
    addMenuItem(menuWstaw, tl("Obiekt O&LE..."), QStringLiteral("WSTAWOBIEKT"), CadIconId::OleObject);
    menuWstaw->addSeparator();
    addMenuItem(menuWstaw, tl("&Dołącz odnośnik..."), QStringLiteral("DOŁĄCZODNOŚNIK"), CadIconId::ExternalRefs);
    addMenuItem(menuWstaw, tl("Prz&ytnij odnośnik"), QStringLiteral("PRZYTNIJODNOŚNIK"), CadIconId::ExternalRefs);
    addMenuItem(menuWstaw, tl("Odnoś&niki..."), QStringLiteral("ODNOŚNIKI"), CadIconId::ExternalRefs);
    menuWstaw->addSeparator();
    addMenuItem(menuWstaw, tl("&Hiperłącze..."), QStringLiteral("HIPERŁĄCZE"), CadIconId::Hyperlink, QKeySequence{QStringLiteral("Ctrl+K")});

    // 5. Format
    auto* menuFormat = mb->addMenu(tl("F&ormat"));
    addMenuItem(menuFormat, tl("&Warstwa..."), QStringLiteral("WARSTWA"), CadIconId::LayerProps);
    addMenuItem(menuFormat, tl("&Menedżer stanów warstw..."), QStringLiteral("STANWARSTW"), CadIconId::LayerStateMgr);

    auto* obrobkaWarstwySub = menuFormat->addMenu(tl("&Narzędzia obróbki warstwy"));
    addMenuItem(obrobkaWarstwySub, tl("Ust&al warstwę obiektu jako bieżącą"), QStringLiteral("WARSTWABIEŻ"), CadIconId::LayerMakeCurrent);
    addMenuItem(obrobkaWarstwySub, tl("Pop&rzednia warstwa"), QStringLiteral("WARSTWAPOPRZ"), CadIconId::LayerPrevious);
    addMenuItem(obrobkaWarstwySub, tl("&Spacer warstwowy..."), QStringLiteral("SPACERWARSTW"), CadIconId::LayerWalk);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("&Dopasowanie warstw"), QStringLiteral("DOPASUJWARSTWĘ"), CadIconId::LayerMatch);
    addMenuItem(obrobkaWarstwySub, tl("&Zmień na warstwę bieżącą"), QStringLiteral("ZMIEŃNAWARSTWĘBIEŻ"), CadIconId::LayerChangeToCurrent);
    addMenuItem(obrobkaWarstwySub, tl("&Kopiuj obiekty na nową warstwę"), QStringLiteral("KOPIUJNAWARSTWĘ"), CadIconId::LayerCopyObjects);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("&Izolowanie warstwy"), QStringLiteral("IZOLUJWARSTWĘ"), CadIconId::LayerIsolate);
    addMenuItem(obrobkaWarstwySub, tl("Izo&luj warstwę w bieżącej rzutni"), QStringLiteral("IZOLUJWRZUTNI"), CadIconId::LayerVpFreeze);
    addMenuItem(obrobkaWarstwySub, tl("&Anuluj izolowanie warstwy"), QStringLiteral("ODIZOLUJWARSTWĘ"), CadIconId::LayerUnisolate);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("&Wyłączenie warstwy"), QStringLiteral("WYŁĄCZWARSTWĘ"), CadIconId::LayerOff);
    addMenuItem(obrobkaWarstwySub, tl("Włą&cz wszystkie warstwy"), QStringLiteral("WŁĄCZWSZYSTKIE"), CadIconId::LayerOnAll);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("Za&mrożenie warstwy"), QStringLiteral("ZAMROŹWARSTWĘ"), CadIconId::LayerFreeze);
    addMenuItem(obrobkaWarstwySub, tl("Rozmroź wszystkie wars&twy"), QStringLiteral("ROZMROŹWSZYSTKIE"), CadIconId::LayerThawAll);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("Za&blokowanie warstwy"), QStringLiteral("ZABLOKUJWARSTWĘ"), CadIconId::LayerLock);
    addMenuItem(obrobkaWarstwySub, tl("&Odblokowanie warstwy"), QStringLiteral("ODBLOKUJWARSTWĘ"), CadIconId::LayerUnlock);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, tl("Scale&nie warstw"), QStringLiteral("SCALWARSTWY"), CadIconId::LayerMerge);
    addMenuItem(obrobkaWarstwySub, tl("&Usunięcie warstwy"), QStringLiteral("USUŃWARSTWĘ"), CadIconId::LayerDelete);

    addMenuItem(menuFormat, tl("&Kolor..."), QStringLiteral("KOLOR"), CadIconId::ColorWheel);
    addMenuItem(menuFormat, tl("Ro&dzaj linii..."), QStringLiteral("RODZAJLINII"));
    addMenuItem(menuFormat, tl("Ska&la rodzajów linii..."), QStringLiteral("SKALARL"));
    addMenuItem(menuFormat, tl("Pokaż szero&kości linii"), QStringLiteral("SZERLINII"), CadIconId::PropLineweightDefault);
    addMenuItem(menuFormat, tl("P&rzygaszaj zablokowane warstwy"), QStringLiteral("PRZYGASZANIE"), CadIconId::LayerLock);
    addMenuItem(menuFormat, tl("&Lista skal..."), QStringLiteral("EDYTUJLISTĘSKAL"), CadIconId::ScaleList);
    menuFormat->addSeparator();
    addMenuItem(menuFormat, tl("Styl &tekstu..."), QStringLiteral("STYL"), CadIconId::TextStyle);
    addMenuItem(menuFormat, tl("Styl &wymiarowania..."), QStringLiteral("STYLWYM"), CadIconId::DimStyle);
    addMenuItem(menuFormat, tl("Styl ta&beli..."), QStringLiteral("STYLTABELI"), CadIconId::TableStyle);
    addMenuItem(menuFormat, tl("&Styl wielolinii odniesienia"), QStringLiteral("STYLWLODN"), CadIconId::MLeaderStyle);
    addMenuItem(menuFormat, tl("Styl wydruku..."), QStringLiteral("STYLWYDRUKU"), CadIconId::PlotStyleIcon, {}, false);
    addMenuItem(menuFormat, tl("Styl &punktu..."), QStringLiteral("STYLPD"), CadIconId::PointStyle);
    addMenuItem(menuFormat, tl("Styl &multilinii..."), QStringLiteral("STYLML"), CadIconId::MLineStyle);
    menuFormat->addSeparator();
    addMenuItem(menuFormat, tl("&Jednostki..."), QStringLiteral("JEDN"), CadIconId::UnitsIcon);
    addMenuItem(menuFormat, tl("&Grubość"), QStringLiteral("GRUBOŚĆ"), CadIconId::ThicknessIcon);
    addMenuItem(menuFormat, tl("&Granice rysunku"), QStringLiteral("GRANICE"));
    menuFormat->addSeparator();
    addMenuItem(menuFormat, tl("&Zmień nazwę..."), QStringLiteral("ZMIEŃNAZWĘ"), CadIconId::RenameIcon);

    // 6. Narzędzia
    auto* menuNarzedzia = mb->addMenu(tl("&Narzędzia"));

    auto* obszaryRobSub = menuNarzedzia->addMenu(tl("&Obszary robocze"));
    addMenuItem(obszaryRobSub, QStringLiteral("MicroCAD 2D"), QStringLiteral("OBSZARROBOCZY"));
    obszaryRobSub->addSeparator();
    addMenuItem(obszaryRobSub, tl("&Ustawienia obszaru roboczego..."), QStringLiteral("USTOBSZARU"), CadIconId::WorkspaceGear);

    auto* paletySub = menuNarzedzia->addMenu(tl("&Palety"));
    addMenuItem(paletySub, tl("&Właściwości"), QStringLiteral("WŁAŚCIWOŚCI"), CadIconId::PropertiesPalette, QKeySequence{QStringLiteral("Ctrl+1")});
    addMenuItem(paletySub, tl("&Biblioteka"), QStringLiteral("BIBLIOTEKA"), CadIconId::Library);
    addMenuItem(paletySub, tl("W&arstwy"), QStringLiteral("WARSTWA"), CadIconId::LayerManager);
    addMenuItem(paletySub, tl("Palety &narzędzi"), QStringLiteral("PALETYNARZ"), CadIconId::ToolPalettes, QKeySequence{QStringLiteral("Ctrl+3")});
    addMenuItem(paletySub, QStringLiteral("&DesignCenter"), QStringLiteral("ADCENTER"), CadIconId::DesignCenter, QKeySequence{QStringLiteral("Ctrl+2")});

    auto* paskiNarzSub = menuNarzedzia->addMenu(tl("&Paski narzędzi"));
    auto* autocadToolbarsMenu = paskiNarzSub->addMenu(QStringLiteral("&MicroCAD"));
    populateAutoCadToolbarsSubmenu(autocadToolbarsMenu);

    auto* cmdLineToggleAct = addMenuItem(
        menuNarzedzia,
        tl("&Wiersz polecenia"),
        QStringLiteral("WIERSZPOLECENIA"),
        CadIconId::CommandLineIcon,
        QKeySequence{QStringLiteral("Ctrl+9")}
    );
    connect(cmdLineToggleAct, &QAction::triggered, this, [this]() {
        if (commandDock_) {
            commandDock_->setVisible(!commandDock_->isVisible());
        }
    });

    addMenuItem(menuNarzedzia, tl("Wy&czyść ekran"), QStringLiteral("CZYŚĆEKRAN"), std::nullopt, QKeySequence{QStringLiteral("Ctrl+0")});
    menuNarzedzia->addSeparator();
    addMenuItem(menuNarzedzia, tl("Pisow&nia"), QStringLiteral("PISOWNIA"), CadIconId::SpellCheck);
    addMenuItem(menuNarzedzia, tl("Szy&bki wybór..."), QStringLiteral("SZYBKIWYBÓR"), CadIconId::QuickSelect);

    auto* porzadekSub = menuNarzedzia->addMenu(tl("Por&ządek wyświetlania"));
    addDrawOrderActions(porzadekSub);

    auto* zapytaniaSub = menuNarzedzia->addMenu(tl("&Zapytania"));
    addMenuItem(zapytaniaSub, tl("&Zmierz geometrię"), QStringLiteral("ZMIERZGEOM"), CadIconId::DimAligned);
    zapytaniaSub->addSeparator();
    addMenuItem(zapytaniaSub, tl("&Odległość"), QStringLiteral("ODLEG"), CadIconId::DimAligned);
    addMenuItem(zapytaniaSub, tl("P&romień"), QStringLiteral("ZMIERZPROMIEŃ"), CadIconId::DimRadius);
    addMenuItem(zapytaniaSub, tl("&Kąt"), QStringLiteral("ZMIERZKĄT"), CadIconId::DimAngular);
    addMenuItem(zapytaniaSub, tl("&Pole"), QStringLiteral("POLE"), CadIconId::DrawBoundary);
    addMenuItem(zapytaniaSub, tl("&Współrzędne punktu"), QStringLiteral("ID"), CadIconId::DrawPoint);
    addMenuItem(zapytaniaSub, tl("&Lista"), QStringLiteral("LISTA"), CadIconId::QuickSelect);

    addMenuItem(menuNarzedzia, tl("Ak&tualizuj pola"), QStringLiteral("AKTUALIZUJPOLA"), CadIconId::UpdateFields);
    menuNarzedzia->addSeparator();
    addMenuItem(menuNarzedzia, tl("&Edytor bloku"), QStringLiteral("EDYTORBLOKU"), CadIconId::BlockEditor);

    auto* edycjaLokalnaSub = menuNarzedzia->addMenu(tl("Edycja lokalna odnośników i bloków"));
    addMenuItem(edycjaLokalnaSub, tl("&Edytuj odnośnik lub blok"), QStringLiteral("EDYTUJODN"));

    addMenuItem(menuNarzedzia, tl("Wyodrębnianie danyc&h..."), QStringLiteral("WYODRĘBNIANIEDANYCH"), CadIconId::DataExtraction);

    auto* laczaDanychSub = menuNarzedzia->addMenu(tl("Łącza danyc&h"));
    addMenuItem(laczaDanychSub, tl("&Menedżer łączy danych..."), QStringLiteral("ŁĄCZADANYCH"));

    menuNarzedzia->addSeparator();
    auto* rejestratorSub = menuNarzedzia->addMenu(tl("&Rejestrator operacji"));
    addMenuItem(rejestratorSub, tl("&Nagraj"), QStringLiteral("REJOPER"));

    addMenuItem(menuNarzedzia, tl("&Wczytaj aplikację..."), QStringLiteral("WCZYTAJAPL"), CadIconId::LoadApp);
    addMenuItem(menuNarzedzia, tl("Uruchom s&krypt..."), QStringLiteral("SKRYPT"), CadIconId::ScriptRun);

    auto* makroSub = menuNarzedzia->addMenu(tl("&Makro"));
    addMenuItem(makroSub, tl("&Makra..."), QStringLiteral("MAKRA"));

    auto* autolispSub = menuNarzedzia->addMenu(QStringLiteral("AutoLI&SP"));
    addMenuItem(autolispSub, tl("&Edytor Visual LISP"), QStringLiteral("VLIDE"));

    menuNarzedzia->addSeparator();
    auto* wyswietlObrazSub = menuNarzedzia->addMenu(tl("Wyświetl &obraz"));
    addMenuItem(wyswietlObrazSub, tl("&Wyświetl..."), QStringLiteral("ODTWARZAJ"));

    menuNarzedzia->addSeparator();
    auto* nowyLuwSub = menuNarzedzia->addMenu(tl("Nowy &LUW"));
    addMenuItem(nowyLuwSub, tl("&Świat"), QStringLiteral("LUWŚWIAT"));
    addMenuItem(nowyLuwSub, tl("&Początek"), QStringLiteral("LUWPOCZĄTEK"));
    addMenuItem(nowyLuwSub, tl("&3 punkty"), QStringLiteral("LUW3P"));

    addMenuItem(menuNarzedzia, tl("N&azwane LUW..."), QStringLiteral("MENEDŻERLUW"), CadIconId::NamedUcs);
    menuNarzedzia->addSeparator();
    addMenuItem(menuNarzedzia, tl("Położenie &geograficzne..."), QStringLiteral("GEOPOŁOŻENIE"), CadIconId::GeoLocation);
    menuNarzedzia->addSeparator();

    auto* standardySub = menuNarzedzia->addMenu(tl("Standardy &CAD"));
    addMenuItem(standardySub, tl("&Konfiguruj..."), QStringLiteral("STANDARDY"));

    auto* kreatorySub = menuNarzedzia->addMenu(tl("&Kreatory"));
    addMenuItem(kreatorySub, tl("Dodaj &ploter..."), QStringLiteral("DODAJPLOTER"));

    addMenuItem(menuNarzedzia, tl("Ustaw&ienia rysunkowe..."), QStringLiteral("USTRYS"));

    auto* pulpitSub = menuNarzedzia->addMenu(tl("&Pulpit"));
    addMenuItem(pulpitSub, tl("Dostosuj..."), QStringLiteral("DOSTOSUJ"));

    auto* dostosujSub = menuNarzedzia->addMenu(tl("&Dostosuj"));
    addMenuItem(dostosujSub, tl("&Interfejs..."), QStringLiteral("CUI"));
    addMenuItem(dostosujSub, tl("&Paski narzędzi..."), QStringLiteral("DOSTOSUJ"));

    addMenuItem(menuNarzedzia, tl("&Opcje..."), QStringLiteral("OPCJE"), CadIconId::OptionsCheck);

    auto* licencjaSub = menuNarzedzia->addMenu(tl("Wypożyczanie &licencji"));
    addMenuItem(licencjaSub, tl("&Wypożycz licencję..."), QStringLiteral("LICENCJA"));

    // 7. Rysuj
    auto* menuRysuj = mb->addMenu(tl("&Rysuj"));

    auto* modelowanieSub = menuRysuj->addMenu(tl("Mo&delowanie"));
    addMenuItem(modelowanieSub, tl("&Kostka"), QStringLiteral("KOSTKA"));
    addMenuItem(modelowanieSub, tl("&Walec"), QStringLiteral("WALEC"));
    addMenuItem(modelowanieSub, tl("&Kula"), QStringLiteral("KULA"));

    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, tl("&Linia"), QStringLiteral("LINIA"), CadIconId::DrawLine);
    addMenuItem(menuRysuj, tl("Półprost&a"), QStringLiteral("PÓŁPROSTA"), CadIconId::DrawRay);
    addMenuItem(menuRysuj, tl("Linia konst&rukcyjna"), QStringLiteral("PROSTA"), CadIconId::DrawXLine);
    addMenuItem(menuRysuj, tl("&Multilinia"), QStringLiteral("MLINIA"), CadIconId::DrawMLine);
    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, tl("&Polilinia"), QStringLiteral("PLINIA"), CadIconId::DrawPolyline);
    addMenuItem(menuRysuj, tl("Polilinia &3D"), QStringLiteral("PLINIA3D"), CadIconId::Draw3DPoly);
    addMenuItem(menuRysuj, tl("&Wielobok"), QStringLiteral("WIELOBOK"), CadIconId::DrawPolygon);
    addMenuItem(menuRysuj, tl("Prosto&kąt"), QStringLiteral("PROSTOKĄT"), CadIconId::DrawRectangle);
    addMenuItem(menuRysuj, tl("&Spirala"), QStringLiteral("SPIRALA"), CadIconId::DrawHelix);
    menuRysuj->addSeparator();

    auto* lukSub = menuRysuj->addMenu(tl("Ł&uk"));
    addMenuItem(lukSub, tl("&3 punkty"), QStringLiteral("ŁUK"), CadIconId::DrawArc);
    addMenuItem(lukSub, tl("&Początek, środek, koniec"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, tl("Początek, środek, &kąt"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, tl("Początek, środek, &długość"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, tl("Początek, &koniec, kąt"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, tl("Początek, koniec, ki&erunek"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, tl("Początek, koniec, p&romień"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, tl("&Środek, początek, koniec"), QStringLiteral("ŁUK"));

    auto* okragSub = menuRysuj->addMenu(tl("&Okrąg"));
    addMenuItem(okragSub, tl("Środek, &promień"), QStringLiteral("OKRĄG"), CadIconId::DrawCircle);
    addMenuItem(okragSub, tl("Środek, &średnica"), QStringLiteral("OKRĄG"));
    addMenuItem(okragSub, tl("&2 punkty"), QStringLiteral("OKRĄG"));
    addMenuItem(okragSub, tl("&3 punkty"), QStringLiteral("OKRĄG"));
    addMenuItem(okragSub, tl("&Styczny, styczny, promień"), QStringLiteral("OKRĄG"));
    addMenuItem(okragSub, tl("Styczny, styczny, s&tyczny"), QStringLiteral("OKRĄG"));

    addMenuItem(menuRysuj, tl("&Pierścień"), QStringLiteral("PIERŚCIEŃ"), CadIconId::DrawDonut);
    addMenuItem(menuRysuj, tl("Spla&jn"), QStringLiteral("SPLAJN"), CadIconId::DrawSpline);

    auto* elipsaSub = menuRysuj->addMenu(tl("&Elipsa"));
    addMenuItem(elipsaSub, tl("&Środek"), QStringLiteral("ELIPSAŚRODEK"), CadIconId::DrawEllipse);
    addMenuItem(elipsaSub, tl("&Oś, koniec"), QStringLiteral("ELIPSA"));
    addMenuItem(elipsaSub, tl("Ł&uk"), QStringLiteral("ŁUKELIPT"), CadIconId::DrawEllipseArc);

    auto* blokSub = menuRysuj->addMenu(tl("&Blok"));
    addMenuItem(blokSub, tl("&Utwórz..."), QStringLiteral("BLOK"), CadIconId::DrawMakeBlock);
    addMenuItem(blokSub, tl("&Edytuj zawartość"), QStringLiteral("EDYTORBLOKU"), CadIconId::BlockEditor);
    addMenuItem(blokSub, tl("&Zarządzaj blokami..."), QStringLiteral("BLOKI"), CadIconId::DrawInsertBlock);
    addMenuItem(blokSub, tl("Zapisz &paczkę..."), QStringLiteral("PACZKA"), CadIconId::Library);
    addMenuItem(blokSub, tl("&Baza"), QStringLiteral("BAZA"));
    addMenuItem(blokSub, tl("&Definiuj atrybut"), QStringLiteral("DEFATR"));

    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, tl("&Tabela..."), QStringLiteral("TABELA"), CadIconId::DrawTable);

    auto* punktSub = menuRysuj->addMenu(tl("Pu&nkt"));
    addMenuItem(punktSub, tl("&Pojedynczy punkt"), QStringLiteral("PUNKT"), CadIconId::DrawPoint);
    addMenuItem(punktSub, tl("&Wiele punktów"), QStringLiteral("PUNKTYWIELE"), CadIconId::DrawPoint);
    addMenuItem(punktSub, tl("Po&dziel"), QStringLiteral("PODZIEL"), CadIconId::DrawPoint);
    addMenuItem(punktSub, tl("&Zmierz"), QStringLiteral("ZMIERZ"), CadIconId::DrawPoint);

    addMenuItem(menuRysuj, tl("&Kreskuj..."), QStringLiteral("KRESKUJ"), CadIconId::DrawHatch);
    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, tl("Gradie&nt..."), QStringLiteral("GRADIENT"), CadIconId::DrawGradient);
    addMenuItem(menuRysuj, tl("O&bwiednia"), QStringLiteral("OBWIEDNIA"), CadIconId::DrawBoundary);
    addMenuItem(menuRysuj, tl("&Skarpa"), QStringLiteral("SKARPA"), CadIconId::DrawSlope);
    addMenuItem(menuRysuj, tl("&Region"), QStringLiteral("REGION"), CadIconId::DrawRegion);
    addMenuItem(menuRysuj, tl("Pr&zykryj"), QStringLiteral("PRZYKRYJ"), CadIconId::DrawWipeout);
    addMenuItem(menuRysuj, tl("&Chmurka wersji"), QStringLiteral("CHMURKA"), CadIconId::DrawRevCloud);
    menuRysuj->addSeparator();

    auto* tekstSub = menuRysuj->addMenu(tl("&Tekst"));
    addMenuItem(tekstSub, tl("Tekst &wielowierszowy..."), QStringLiteral("WTEKST"), CadIconId::DrawMText);
    addMenuItem(tekstSub, tl("Tekst &jednowierszowy"), QStringLiteral("TEKST"));

    // 8. Wymiar
    auto* menuWymiar = mb->addMenu(tl("W&ymiar"));
    addMenuItem(menuWymiar, tl("&Szybki wymiar"), QStringLiteral("SWYMIAR"), CadIconId::DimQuick);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("Wskazany obi&ekt"), QStringLiteral("WYMIAR"), CadIconId::DimLinear);
    addMenuItem(menuWymiar, tl("&Liniowy"), QStringLiteral("WYMLINIOWY"), CadIconId::DimLinear);
    addMenuItem(menuWymiar, tl("&Normalny"), QStringLiteral("WYMNORMALNY"), CadIconId::DimAligned);
    addMenuItem(menuWymiar, tl("&Długość łuku"), QStringLiteral("WYMŁUK"), CadIconId::DimArcLength);
    addMenuItem(menuWymiar, tl("&Współrzędne"), QStringLiteral("WYMWSP"), CadIconId::DimOrdinate);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("P&romień"), QStringLiteral("WYMPROMIEŃ"), CadIconId::DimRadius);
    addMenuItem(menuWymiar, tl("&Ucięty"), QStringLiteral("WYMZŁAM"), CadIconId::DimJogged);
    addMenuItem(menuWymiar, tl("Średni&ca"), QStringLiteral("WYMŚREDNICA"), CadIconId::DimDiameter);
    addMenuItem(menuWymiar, tl("&Kątowy"), QStringLiteral("WYMKĄT"), CadIconId::DimAngular);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("&Baza"), QStringLiteral("WYMBAZA"), CadIconId::DimBaseline);
    addMenuItem(menuWymiar, tl("K&ontynuuj"), QStringLiteral("WYMSZEREG"), CadIconId::DimContinue);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("&Obszar wymiaru"), QStringLiteral("WYMOBSZAR"), CadIconId::DimSpace);
    addMenuItem(menuWymiar, tl("&Przerwanie wymiaru"), QStringLiteral("WYMPRZERWIJ"), CadIconId::DimBreak);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("&Wielolinia odniesienia"), QStringLiteral("WLODN"), CadIconId::MLeaderStyle);
    addMenuItem(menuWymiar, tl("&Tolerancja..."), QStringLiteral("TOLERANCJA"), CadIconId::DimTolerance);
    addMenuItem(menuWymiar, tl("Znacznik śro&dka"), QStringLiteral("WYMŚRODEK"), CadIconId::DimCenterMark);
    addMenuItem(menuWymiar, tl("&Kontrola"), QStringLiteral("WYMKONTROLA"), CadIconId::DimInspection);
    addMenuItem(menuWymiar, tl("U&cięty liniowy"), QStringLiteral("WYMLINZŁAM"), CadIconId::DimJoggedLinear);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("Poc&hyl"), QStringLiteral("WYMPOCHYL"), CadIconId::DimOblique);

    auto* polTekstuSub = menuWymiar->addMenu(tl("Położenie &tekstu"));
    addMenuItem(polTekstuSub, tl("&Start"), QStringLiteral("WYMTEKSTSTART"), CadIconId::DimTextHome);
    addMenuItem(polTekstuSub, tl("&Kąt"), QStringLiteral("WYMTEKSTKĄT"), CadIconId::DimTextAngle);
    polTekstuSub->addSeparator();
    addMenuItem(polTekstuSub, tl("&Lewa"), QStringLiteral("WYMTEKSTLEWA"), CadIconId::DimTextLeft);
    addMenuItem(polTekstuSub, tl("&Centrum"), QStringLiteral("WYMTEKSTCENTRUM"), CadIconId::DimTextCenter);
    addMenuItem(polTekstuSub, tl("&Prawa"), QStringLiteral("WYMTEKSTPRAWA"), CadIconId::DimTextRight);

    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, tl("Styl wy&miarowania..."), QStringLiteral("STYLWYM"), CadIconId::DimStyle);
    addMenuItem(menuWymiar, tl("&Zamień"), QStringLiteral("WYMZAMIEŃ"), CadIconId::DimOverride);
    addMenuItem(menuWymiar, tl("&Aktualizuj"), QStringLiteral("WYMAKTUALIZUJ"), CadIconId::DimUpdate);
    addMenuItem(menuWymiar, tl("Ponowne skojarzenie wymi&arów"), QStringLiteral("WYMSKOJARZ"), CadIconId::DimReassociate);

    // 9. Zmiana
    auto* menuZmiana = mb->addMenu(tl("&Zmiana"));
    addMenuItem(menuZmiana, tl("&Właściwości"), QStringLiteral("WŁAŚCIWOŚCI"), CadIconId::PropertiesPalette);
    addMenuItem(menuZmiana, tl("Uz&godnij właściwości"), QStringLiteral("UZGODNIJ"), CadIconId::MatchProperties);
    addMenuItem(menuZmiana, tl("Zmień na &JakWarstwa"), QStringLiteral("USTJAKWARSTWA"), CadIconId::SetByLayer);

    auto* obiektSub = menuZmiana->addMenu(tl("O&biekt"));
    addMenuItem(obiektSub, tl("&Polilinia"), QStringLiteral("EDPLIN"));
    addMenuItem(obiektSub, tl("&Splajn"), QStringLiteral("EDSPLAJN"));
    addMenuItem(obiektSub, tl("&Kreskowanie..."), QStringLiteral("EDKRESK"));

    auto* przytnijSub = menuZmiana->addMenu(tl("&Przytnij"));
    addMenuItem(przytnijSub, tl("&Obraz"), QStringLiteral("PRZYTNIJOBRAZ"));
    addMenuItem(przytnijSub, tl("O&dnośnik"), QStringLiteral("PRZYTNIJODN"));

    menuZmiana->addSeparator();
    auto* skalaOpisSub = menuZmiana->addMenu(tl("Skala ob&iektu opisowego"));
    addMenuItem(skalaOpisSub, tl("&Dodaj/usuń skale..."), QStringLiteral("SKALAOBIEKTU"));

    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, tl("Wy&maż"), QStringLiteral("WYMAŻ"), CadIconId::ModErase);
    addMenuItem(menuZmiana, tl("&Kopiuj"), QStringLiteral("KOPIUJ"), CadIconId::ModCopy);
    addMenuItem(menuZmiana, tl("&Lustro"), QStringLiteral("LUSTRO"), CadIconId::ModMirror);
    addMenuItem(menuZmiana, tl("&Odsuń"), QStringLiteral("ODSUŃ"), CadIconId::ModOffset);
    addMenuItem(menuZmiana, tl("&Szyk..."), QStringLiteral("SZYK"), CadIconId::ModArray);
    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, tl("&Przesuń"), QStringLiteral("PRZESUŃ"), CadIconId::ModMove);
    addMenuItem(menuZmiana, tl("O&brót"), QStringLiteral("OBRÓĆ"), CadIconId::ModRotate);
    addMenuItem(menuZmiana, tl("Sk&ala"), QStringLiteral("SKALA"), CadIconId::ModScale);
    addMenuItem(menuZmiana, tl("&Rozciągnij"), QStringLiteral("ROZCIĄGNIJ"), CadIconId::ModStretch);
    addMenuItem(menuZmiana, tl("Prze&dłuż"), QStringLiteral("PRZEDŁUŻ"), CadIconId::ModLengthen);
    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, tl("&Utnij"), QStringLiteral("UTNIJ"), CadIconId::ModTrim);
    addMenuItem(menuZmiana, tl("&Wydłuż"), QStringLiteral("WYDŁUŻ"), CadIconId::ModExtend);
    addMenuItem(menuZmiana, tl("&Przerwij"), QStringLiteral("PRZERWIJ"), CadIconId::ModBreak);
    addMenuItem(menuZmiana, tl("Dołą&cz"), QStringLiteral("POŁĄCZ"), CadIconId::ModJoin);
    addMenuItem(menuZmiana, tl("&Fazuj"), QStringLiteral("FAZUJ"), CadIconId::ModChamfer);
    addMenuItem(menuZmiana, tl("&Zaokrąglaj"), QStringLiteral("ZAOKRĄGLIJ"), CadIconId::ModFillet);
    menuZmiana->addSeparator();

    auto* operacje3dSub = menuZmiana->addMenu(tl("Operacje &3D"));
    addMenuItem(operacje3dSub, tl("&Obrót 3D"), QStringLiteral("OBRÓT3D"));
    addMenuItem(operacje3dSub, tl("&Lustro 3D"), QStringLiteral("LUSTRO3D"));

    auto* edycjaRegionowSub = menuZmiana->addMenu(tl("Edycja re&gionów"));
    addMenuItem(edycjaRegionowSub, tl("&Suma"), QStringLiteral("SUMA"));
    addMenuItem(edycjaRegionowSub, tl("&Różnica"), QStringLiteral("RÓŻNICA"));
    addMenuItem(edycjaRegionowSub, tl("&Iloczyn"), QStringLiteral("ILOCZYN"));

    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, tl("&Zmień obszar"), QStringLiteral("ZMIEŃOBSZAR"), CadIconId::ChangeSpace);
    addMenuItem(menuZmiana, tl("&Rozbij"), QStringLiteral("ROZBIJ"), CadIconId::ModExplode);

    // 10. Okno
    auto* menuOkno = mb->addMenu(tl("&Okno"));
    addMenuItem(menuOkno, tl("Za&mknij"), QStringLiteral("ZAMKNIJ"), std::nullopt, QKeySequence{QStringLiteral("Ctrl+F4")});
    addMenuItem(menuOkno, tl("Zamk&nij wszystko"), QStringLiteral("ZAMKNIJWSZYSTKO"));
    menuOkno->addSeparator();

    auto* zablokujPolSub = menuOkno->addMenu(tl("&Zablokuj położenie"));
    populateLockPositionSubmenu(zablokujPolSub, false);

    menuOkno->addSeparator();
    addMenuItem(menuOkno, tl("&Kaskadowo"), QStringLiteral("OKNAKASKADOWO"));
    addMenuItem(menuOkno, tl("Sąsiadujące p&oziomo"), QStringLiteral("OKNAPOZIOMO"));
    addMenuItem(menuOkno, tl("Sąsiadujące p&ionowo"), QStringLiteral("OKNAPIONOWO"));
    addMenuItem(menuOkno, tl("&Uporządkuj ikony"), QStringLiteral("UPORZĄDKUJIKONY"));
    menuOkno->addSeparator();

    connect(menuOkno, &QMenu::aboutToShow, this, [this, menuOkno] {
        qDeleteAll(std::exchange(windowListActions_, {}));
        const auto before = menuOkno->actions();
        fillDrawingList(menuOkno);
        windowListActions_ = menuOkno->actions().mid(before.size());
    });
    // 11. Pomoc
    auto* menuPomoc = mb->addMenu(tl("Pomo&c"));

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
    addMenuItem(menuPomoc, tl("&Pomoc"), QStringLiteral("HELP"), CadIconId::HelpQuestion, QKeySequence{QStringLiteral("F1")});
    addMenuItem(menuPomoc, tl("W&arsztat nowych możliwości"), QStringLiteral("WARSZTAT"));
    menuPomoc->addSeparator();

    auto* zasobySub = menuPomoc->addMenu(tl("Dodatkowe &zasoby"));
    addMenuItem(zasobySub, tl("&Baza wiedzy pomocy technicznej"), QStringLiteral("BAZAWIEDZY"));
    addMenuItem(zasobySub, tl("B&ezpośrednie zasoby szkoleniowe"), QStringLiteral("SZKOLENIA"));
    addMenuItem(zasobySub, tl("Be&zpośrednie centrum programisty"), QStringLiteral("CENTRUMDEV"));
    addMenuItem(zasobySub, tl("&Pomoc programisty"), QStringLiteral("POMOCDEV"));
    addMenuItem(zasobySub, tl("&Międzynarodowe grupy użytkowników"), QStringLiteral("GRUPYUŻYTKOWNIKÓW"));

    menuPomoc->addSeparator();
    addMenuItem(menuPomoc, tl("&Wyślij opinię"), QStringLiteral("OPINIA"));
    menuPomoc->addSeparator();
    addMenuItem(menuPomoc, tl("&Program na rzecz zaangażowania Klientów..."), QStringLiteral("ZAANGAŻOWANIEKLIENTÓW"));
    menuPomoc->addSeparator();
    addMenuItem(menuPomoc, tl("&Informacje"), QStringLiteral("O_PROGRAMIE"));

    // =========================================================================
    // Right corner: Collapsible Search Box (▸ [Wpisz słowo kluczowe lub frazę] 🔍) + '? ▾' Help Dropdown
    // (1:1 as in Screenshots 3 & 4!)
    // =========================================================================
    auto* rightCorner = new QWidget{mb};
    auto* rightLayout = new QHBoxLayout{rightCorner};
    rightLayout->setContentsMargins(4, 1, 6, 1);
    rightLayout->setSpacing(2);

    searchCollapseBtn_ = new QToolButton{rightCorner};
    searchCollapseBtn_->setText(QStringLiteral("▸"));
    searchCollapseBtn_->setFixedSize(16, 20);
    searchCollapseBtn_->setToolTip(tl("Zwiń / rozwiń pole wyszukiwania"));
    searchCollapseBtn_->setStyleSheet(QStringLiteral(
        "QToolButton { color: #ced0d6; border: none; font-size: 11px; }"
        "QToolButton:hover { color: #ffffff; }"
    ));
    rightLayout->addWidget(searchCollapseBtn_);

    searchEdit_ = new QLineEdit{rightCorner};
    searchEdit_->setPlaceholderText(tl("Wpisz słowo kluczowe lub frazę"));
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
    searchEdit_->setToolTip(comingSoonToolTip(tl("Szukaj w pomocy")));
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
    searchMagBtn->setToolTip(tl("Szukaj w pomocy"));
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
        tl("Pomoc"),
        tl("Menu pomocy MicroCAD"),
        tl("Kliknij, aby otworzyć podręcznik, pobrać pomoc offline, pakiety językowe lub analizator wydajności."),
        QStringLiteral("HELP")
    ));
    connect(helpDropdownButton_, &QToolButton::clicked, this, &MainWindow::showHelpDropdownMenu);
    rightLayout->addWidget(helpDropdownButton_);

    mb->setCornerWidget(rightCorner, Qt::TopRightCorner);
}


} // namespace microcad::ui
