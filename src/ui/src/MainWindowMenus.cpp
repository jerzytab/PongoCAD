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
        auto* lockSub = menu.addMenu(QStringLiteral("Zablokuj położenie"));
        populateLockPositionSubmenu(lockSub, true);
        auto* customizeAct = menu.addAction(QStringLiteral("Dostosuj..."));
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
        {QStringLiteral("Dopasowanie kamery"), nullptr},
        {QStringLiteral("Edycja brył"), nullptr},
        {QStringLiteral("Edycja odnośnika"), nullptr},
        {QStringLiteral("Lokalizacja"), nullptr},
        {QStringLiteral("LUW"), nullptr},
        {QStringLiteral("LUW II"), nullptr},
        {QStringLiteral("Modelowanie"), nullptr},
        {QStringLiteral("Nawigacja 3D"), nullptr},
        {QStringLiteral("Obszary robocze"), workspacesToolbar_},
        {QStringLiteral("Odniesienie"), nullptr},
        {QStringLiteral("Odwzorowanie"), nullptr},
        {QStringLiteral("Orbita"), nullptr},
        {QStringLiteral("Porządek rysowania"), drawOrderToolbar_},
        {QStringLiteral("Renderowanie"), nullptr},
        {QStringLiteral("Rysuj"), drawToolbar_},
        {QStringLiteral("Rzutnie"), nullptr},
        {QStringLiteral("Spacer i przelot"), nullptr},
        {QStringLiteral("Standard"), standardToolbar_},
        {QStringLiteral("Standardowy opis"), nullptr},
        {QStringLiteral("Standardy CAD"), nullptr},
        {QStringLiteral("Style"), stylesToolbar_},
        {QStringLiteral("Style wizualne"), nullptr},
        {QStringLiteral("Światła"), nullptr},
        {QStringLiteral("Tekst"), nullptr},
        {QStringLiteral("Układy"), nullptr},
        {QStringLiteral("Warstwy"), layersToolbar_},
        {QStringLiteral("Warstwy II"), nullptr},
        {QStringLiteral("Web"), nullptr},
        {QStringLiteral("Widok"), nullptr},
        {QStringLiteral("Wielolinia odniesienia"), nullptr},
        {QStringLiteral("Właściwości"), propertiesToolbar_},
        {QStringLiteral("Wstaw"), nullptr},
        {QStringLiteral("Wymiar"), nullptr},
        {QStringLiteral("Zapytania"), nullptr},
        {QStringLiteral("Zmiana II"), nullptr},
        {QStringLiteral("Zmień"), modifyToolbar_},
        {QStringLiteral("Znajdź tekst"), nullptr},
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
            ? QStringLiteral("Ruchome paski narzędzi/panele")
            : QStringLiteral("&Ruchome paski narzędzi")
    );
    floatingTbAct->setCheckable(true);
    floatingTbAct->setChecked(lockFloatingToolbars_);
    connect(floatingTbAct, &QAction::toggled, this, [this](bool checked) {
        lockFloatingToolbars_ = checked;
        applyLockState();
    });

    auto* dockedTbAct = lockMenu->addAction(
        toolbarVariant
            ? QStringLiteral("Zamocowane paski narzędzi/panele")
            : QStringLiteral("&Zamocowane paski narzędzi")
    );
    dockedTbAct->setCheckable(true);
    dockedTbAct->setChecked(lockDockedToolbars_);
    connect(dockedTbAct, &QAction::toggled, this, [this](bool checked) {
        lockDockedToolbars_ = checked;
        applyLockState();
    });

    auto* floatingWinAct = lockMenu->addAction(
        toolbarVariant
            ? QStringLiteral("Okna ruchome")
            : QStringLiteral("R&uchome okna")
    );
    floatingWinAct->setCheckable(true);
    floatingWinAct->setChecked(lockFloatingWindows_);
    connect(floatingWinAct, &QAction::toggled, this, [this](bool checked) {
        lockFloatingWindows_ = checked;
        applyLockState();
    });

    auto* dockedWinAct = lockMenu->addAction(
        toolbarVariant
            ? QStringLiteral("Okna zadokowane")
            : QStringLiteral("Z&amocowane okna")
    );
    dockedWinAct->setCheckable(true);
    dockedWinAct->setChecked(lockDockedWindows_);
    connect(dockedWinAct, &QAction::toggled, this, [this](bool checked) {
        lockDockedWindows_ = checked;
        applyLockState();
    });

    auto* allSub = lockMenu->addMenu(
        toolbarVariant ? QStringLiteral("Wszystko") : QStringLiteral("&Wszystko")
    );
    auto* lockAllAct = allSub->addAction(QStringLiteral("&Zablokuj"));
    connect(lockAllAct, &QAction::triggered, this, [this]() {
        lockFloatingToolbars_ = true;
        lockDockedToolbars_ = true;
        lockFloatingWindows_ = true;
        lockDockedWindows_ = true;
        applyLockState();
    });

    auto* unlockAllAct = allSub->addAction(QStringLiteral("&Odblokuj"));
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

    auto* autoCadSub = menu->addMenu(QStringLiteral("Paski narzędzi"));
    populateAutoCadToolbarsSubmenu(autoCadSub);

    menu->addSeparator();

    auto* lockSub = menu->addMenu(QStringLiteral("Zablokuj położenie"));
    populateLockPositionSubmenu(lockSub, true);

    auto* customizeAct = menu->addAction(QStringLiteral("Dostosuj..."));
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

    addItem(QStringLiteral("Pomoc"), QStringLiteral("HELP"));
    addItem(QStringLiteral("Pobierz pomoc w trybie offline"), QStringLiteral("POMOCOFFLINE"));
    menu.addSeparator();
    addItem(QStringLiteral("Wyślij opinię"), QStringLiteral("OPINIA"));
    addItem(QStringLiteral("Pobierz pakiety językowe"), QStringLiteral("PAKIETYJĘZYKOWE"));
    addItem(QStringLiteral("Analizator wydajności"), QStringLiteral("ANALIZATORWYDAJNOŚCI"));
    menu.addSeparator();
    addItem(QStringLiteral("Ustawienia prywatności..."), QStringLiteral("PRYWATNOŚĆ"));
    menu.addSeparator();
    addItem(QStringLiteral("MicroCAD  — informacje"), QStringLiteral("O_PROGRAMIE"));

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

    addItem(QStringLiteral("&Nowy układ"), QStringLiteral("NOWYUKŁAD"), CadIconId::DrawPoint);
    addItem(QStringLiteral("Z &szablonu..."), QStringLiteral("UKŁADSZABLON"), CadIconId::LayoutFromTemplate);
    menu.addSeparator();
    addItem(QStringLiteral("Men&edżer ustawień strony..."), QStringLiteral("USTAWIENIASTRONY"), CadIconId::PageSetup);
    addItem(QStringLiteral("Wybierz &wszystkie układy"), QStringLiteral("WYBIERZUKŁADY"), CadIconId::OptionsCheck);
    addItem(QStringLiteral("Opubliku&j wybrane układy..."), QStringLiteral("OPUBLIKUJ"), CadIconId::PlotPrint, false);
    menu.addSeparator();
    addItem(QStringLiteral("Zakotwicz p&owyżej paska stanu"), QStringLiteral("UKŁADNADPASKIEM"), CadIconId::SetByLayer);
    addItem(QStringLiteral("•  Zakotwicz w linii z paskiem stanu"), QStringLiteral("UKŁADWPASKU"), CadIconId::SetByLayer, true, true);
    menu.addSeparator();

    if (currentLayout() != nullptr) {
        auto* remove = menu.addAction(QStringLiteral("&Usuń układ"));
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
    add(QStringLiteral("Przesuń na &wierzch"), QStringLiteral("NAWIERZCH"), CadIconId::OrderFront);
    add(QStringLiteral("Przesuń na &spód"), QStringLiteral("NASPÓD"), CadIconId::OrderBack);
    add(QStringLiteral("Przesuń &nad obiekt"), QStringLiteral("NADOBIEKT"), CadIconId::OrderAbove);
    add(QStringLiteral("Przesuń &pod obiekt"), QStringLiteral("PODOBIEKT"), CadIconId::OrderBelow);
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
            addItem(QStringLiteral("Edytuj &blok"), QStringLiteral("EDYTORBLOKU"), CadIconId::BlockEditor);
            menu.addSeparator();
        } else if (entity != nullptr && std::holds_alternative<core::geometry::Table>(entity->geometry)) {
            addItem(QStringLiteral("Edytuj &tabelę..."), QStringLiteral("TABEDYCJA"), CadIconId::DrawTable);
            menu.addSeparator();
        } else if (entity != nullptr && std::holds_alternative<core::geometry::Text>(entity->geometry)) {
            addItem(QStringLiteral("Edytuj &tekst..."), QStringLiteral("TEKSTEDYCJA"), CadIconId::DrawMText);
            menu.addSeparator();
        }
    }
    addItem(QStringLiteral("&Powtórz %1").arg(lastCommand_), lastCommand_);

    auto* recentSub = menu.addMenu(QStringLiteral("&Ostatnie wprowadzenia"));
    for (const QString& recentCmd : recentCommands_) {
        auto* rAct = recentSub->addAction(recentCmd);
        bindCommand(rAct, recentCmd);
    }

    menu.addSeparator();
    addItem(QStringLiteral("W&ytnij"), QStringLiteral("WYTNIJ"), CadIconId::Cut, QKeySequence{QStringLiteral("Ctrl+X")});
    addItem(QStringLiteral("&Kopiuj"), QStringLiteral("KOPIUJSCHOWEK"), CadIconId::CopyClip, QKeySequence{QStringLiteral("Ctrl+C")});
    addItem(QStringLiteral("Kopiuj z punktem b&azowym"), QStringLiteral("KOPIUJBAZ"), CadIconId::CopyBase, QKeySequence{QStringLiteral("Ctrl+Shift+C")});
    addItem(QStringLiteral("&Wklej"), QStringLiteral("WKLEJ"), CadIconId::PasteClip, QKeySequence{QStringLiteral("Ctrl+V")});
    addItem(QStringLiteral("Wkl&ej jako blok"), QStringLiteral("WKLEJBLOK"), CadIconId::PasteBlock, QKeySequence{QStringLiteral("Ctrl+Shift+V")});
    addItem(QStringLiteral("Wklej z o&ryginalnymi współrzędnymi"), QStringLiteral("WKLEJORYG"));

    if (!canvasWidget_->selectedEntityIds().empty()) {
        menu.addSeparator();
        addDrawOrderActions(menu.addMenu(QStringLiteral("Porządek &wyświetlania")));
        auto* layers = menu.addMenu(QStringLiteral("Warst&wa obiektu"));
        const auto add = [&](const QString& text, const QString& command, CadIconId icon) {
            auto* action = layers->addAction(CadIcons::icon(icon, 16), text);
            action->setIconVisibleInMenu(true);
            bindCommand(action, command);
        };
        add(QStringLiteral("&Ustaw jako bieżącą"), QStringLiteral("WARSTWABIEŻ"), CadIconId::LayerMakeCurrent);
        add(QStringLiteral("&Przenieś obiekty na bieżącą"), QStringLiteral("ZMIEŃNAWARSTWĘBIEŻ"), CadIconId::LayerChangeToCurrent);
        add(QStringLiteral("&Izoluj"), QStringLiteral("IZOLUJWARSTWĘ"), CadIconId::LayerIsolate);
        add(QStringLiteral("&Wyłącz"), QStringLiteral("WYŁĄCZWARSTWĘ"), CadIconId::LayerOff);
        add(QStringLiteral("&Zamroź"), QStringLiteral("ZAMROŹWARSTWĘ"), CadIconId::LayerFreeze);
        add(QStringLiteral("Za&blokuj"), QStringLiteral("ZABLOKUJWARSTWĘ"), CadIconId::LayerLock);
    }

    menu.addSeparator();
    addItem(QStringLiteral("Co&faj Nowy fragment i zoom"), QStringLiteral("COFNIJ"), CadIconId::Undo);
    addItem(QStringLiteral("O&dtwórz"), QStringLiteral("PONÓW"), CadIconId::Redo, QKeySequence{QStringLiteral("Ctrl+Y")}, false);
    addItem(QStringLiteral("&Nowy fragment"), QStringLiteral("PAN"), CadIconId::Pan);
    addItem(QStringLiteral("Zoo&m"), QStringLiteral("ZOOM"), CadIconId::ZoomRealtime);
    addItem(QStringLiteral("&SteeringWheels"), QStringLiteral("NAVWHEEL"), CadIconId::SteeringWheels);

    menu.addSeparator();
    auto* rejSub = menu.addMenu(QStringLiteral("&Rejestrator operacji"));
    auto* recAct = rejSub->addAction(QStringLiteral("&Nagraj"));
    bindCommand(recAct, QStringLiteral("REJOPER"));

    menu.addSeparator();
    addItem(QStringLiteral("Szy&bki wybór..."), QStringLiteral("SZYBKIWYBÓR"), CadIconId::QuickSelect);
    addItem(QStringLiteral("&Kalkulator"), QStringLiteral(" SZYBKIKALK"), CadIconId::Calculator);
    addItem(QStringLiteral("&Znajdź..."), QStringLiteral("ZNAJDŹ"), CadIconId::FindText);
    addItem(QStringLiteral("&Opcje..."), QStringLiteral("OPCJE"), CadIconId::OptionsCheck);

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
    searchEdit->setPlaceholderText(QStringLiteral("Wyszukaj polecenie..."));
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

    addAppMenuRow(CadIconId::NewFile, QStringLiteral("Nowy"), QStringLiteral("NOWY"), true);
    addAppMenuRow(CadIconId::OpenFile, QStringLiteral("Otwórz"), QStringLiteral("OTWÓRZ"), true);
    addAppMenuRow(CadIconId::SaveFile, QStringLiteral("Zapisz"), QStringLiteral("ZAPISZ"), false);
    addAppMenuRow(CadIconId::SaveAsFile, QStringLiteral("Zapisz jako"), QStringLiteral("ZAPISZJAKO"), true);
    addAppMenuRow(CadIconId::DwgRef, QStringLiteral("Import"), QStringLiteral("IMPORTUJ"), true);
    addAppMenuRow(CadIconId::ExportFile, QStringLiteral("Eksportuj"), QStringLiteral("EKSPORTUJ"), true);

    auto* sep1 = new QFrame{leftCol};
    sep1->setFrameShape(QFrame::HLine);
    sep1->setStyleSheet(QStringLiteral("color: #4e5157;"));
    leftLayout->addWidget(sep1);

    addAppMenuRow(CadIconId::Publish, QStringLiteral("Opublikuj"), QStringLiteral("OPUBLIKUJ"), true);
    addAppMenuRow(CadIconId::PlotPrint, QStringLiteral("Drukuj"), QStringLiteral("DRUKUJ"), true);
    addAppMenuRow(CadIconId::DrawingProps, QStringLiteral("Narzędzia\n  rysunkowe"), QStringLiteral("NARZĘDZIARYS"), true);

    auto* sep2 = new QFrame{leftCol};
    sep2->setFrameShape(QFrame::HLine);
    sep2->setStyleSheet(QStringLiteral("color: #4e5157;"));
    leftLayout->addWidget(sep2);

    addAppMenuRow(CadIconId::LayerDelete, QStringLiteral("Zamknij"), QStringLiteral("ZAMKNIJ"), true);
    leftLayout->addStretch();

    auto* rightCol = new QWidget{centerFrame};
    rightCol->setStyleSheet(QStringLiteral("background-color: #393b40; border: none;"));
    auto* rightLayout = new QVBoxLayout{rightCol};
    rightLayout->setContentsMargins(14, 12, 14, 12);
    rightLayout->setSpacing(8);

    auto* headerLabel = new QLabel{QStringLiteral("📄  Najnowsze dokumenty"), rightCol};
    headerLabel->setStyleSheet(QStringLiteral("font-size: 12px; font-weight: bold; color: #dfe1e5;"));
    rightLayout->addWidget(headerLabel);

    auto* subHeaderLabel = new QLabel{QStringLiteral("Według listy uporządkowanej ▾"), rightCol};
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

    auto* optionsBtn = new QPushButton{QStringLiteral("Opcje"), popup};
    optionsBtn->setStyleSheet(bottomBtnStyle);
    connect(optionsBtn, &QPushButton::clicked, popup, &QWidget::close);
    bindCommand(optionsBtn, QStringLiteral("OPCJE"));

    auto* exitBtn = new QPushButton{QStringLiteral("Zakończ MicroCAD"), popup};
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
        QStringLiteral("Menu aplikacji"),
        QStringLiteral("Zapewnia dostęp do narzędzi związanych z zarządzaniem rysunkami i plikami"),
        QStringLiteral("Kliknij, aby otworzyć menu aplikacji z listą najnowszych dokumentów, opcjami importu/eksportu oraz ustawieniami programu."),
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
        QStringLiteral("Nowy"),
        QStringLiteral("Tworzy nowy plik rysunku"),
        QStringLiteral("Inicjuje czysty dokument 2D z domyślną warstwą 0 i jednostkami metrycznymi."),
        QStringLiteral("NOWY")
    );
    addQatBtn(
        CadIconId::OpenFile,
        QStringLiteral("Otwórz"),
        QStringLiteral("Otwiera istniejący plik rysunku"),
        QStringLiteral("Wczytuje rysunek w formacie natywnym JSON lub wymiany DXF."),
        QStringLiteral("OTWÓRZ")
    );
    addQatBtn(
        CadIconId::SaveFile,
        QStringLiteral("Zapisz"),
        QStringLiteral("Zapisuje bieżący rysunek"),
        QStringLiteral("Zapisuje wszystkie wprowadzone zmiany w bieżącym pliku dokumentu."),
        QStringLiteral("ZAPISZ")
    );
    addQatBtn(
        CadIconId::SaveAsFile,
        QStringLiteral("Zapisz jako"),
        QStringLiteral("Zapisuje kopię bieżącego rysunku pod nową nazwą"),
        QStringLiteral("Pozwala wybrać nową lokalizację oraz format zapisu pliku (JSON lub DXF)."),
        QStringLiteral("ZAPISZJAKO")
    );
    addQatBtn(
        CadIconId::PlotPrint,
        QStringLiteral("Drukuj"),
        QStringLiteral("Drukuje rysunek na ploterze, drukarce lub do pliku"),
        QStringLiteral("Konfiguruje obszar wydruku, skalę oraz tabelę stylów wydruku."),
        QStringLiteral("DRUKUJ")
    );
    addQatBtn(
        CadIconId::Undo,
        QStringLiteral("Cofnij"),
        QStringLiteral("Cofa ostatnią operację edycyjną lub rysunkową"),
        QStringLiteral("Przywraca stan dokumentu sprzed wykonania ostatniego polecenia na stosie UndoStack."),
        QStringLiteral("COFNIJ")
    );
    addQatBtn(
        CadIconId::Redo,
        QStringLiteral("Ponów"),
        QStringLiteral("Ponawia ostatnio cofnięte polecenie"),
        QStringLiteral("Odtwarza działanie polecenia wycofanego za pomocą polecenia COFNIJ."),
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
    auto* menuPlik = mb->addMenu(QStringLiteral("&Plik"));
    addMenuItem(menuPlik, QStringLiteral("&Nowy..."), QStringLiteral("NOWY"), CadIconId::NewFile, QKeySequence{QStringLiteral("Ctrl+N")});
    addMenuItem(menuPlik, QStringLiteral("Now&y zestaw arkuszy..."), QStringLiteral("NOWYZESTAWARKUSZY"));
    addMenuItem(menuPlik, QStringLiteral("&Otwórz..."), QStringLiteral("OTWÓRZ"), CadIconId::OpenFile, QKeySequence{QStringLiteral("Ctrl+O")});
    addMenuItem(menuPlik, QStringLiteral("Otwórz zest&aw arkuszy..."), QStringLiteral("OTWÓRZZESTAW"));
    addMenuItem(menuPlik, QStringLiteral("Wczytaj zestaw znaczn&ików..."), QStringLiteral("OTWÓRZZNACZNIKI"), CadIconId::MarkupSet);
    addMenuItem(menuPlik, QStringLiteral("Za&mknij"), QStringLiteral("ZAMKNIJ"));
    addMenuItem(menuPlik, QStringLiteral("Wczytaj &częściowo"), QStringLiteral("WCZYTAJCZĘŚCIOWO"), std::nullopt, {}, false);
    menuPlik->addSeparator();
    addMenuItem(menuPlik, QStringLiteral("&Importuj..."), QStringLiteral("IMPORTUJ"));
    menuPlik->addSeparator();
    addMenuItem(menuPlik, QStringLiteral("&Zapisz"), QStringLiteral("ZAPISZ"), CadIconId::SaveFile, QKeySequence{QStringLiteral("Ctrl+S")});
    addMenuItem(menuPlik, QStringLiteral("Zapisz &jako..."), QStringLiteral("ZAPISZJAKO"), CadIconId::SaveAsFile, QKeySequence{QStringLiteral("Ctrl+Shift+S")});
    addMenuItem(menuPlik, QStringLiteral("e&Transmit..."), QStringLiteral("ETRANSMIT"), CadIconId::ETransmit);
    addMenuItem(menuPlik, QStringLiteral("Op&ublikuj w sieci WWW..."), QStringLiteral("PUBLIKUJWWW"), CadIconId::PublishWeb);
    addMenuItem(menuPlik, QStringLiteral("&Eksportuj..."), QStringLiteral("EKSPORTUJ"), CadIconId::ExportFile);
    addMenuItem(menuPlik, QStringLiteral("Eksportuj ukła&d do modelu..."), QStringLiteral("EKSPORTUJUKŁAD"), CadIconId::ExportLayout, {}, false);
    menuPlik->addSeparator();
    addMenuItem(menuPlik, QStringLiteral("Menedżer ustawień stron&y..."), QStringLiteral("USTAWIENIASTRONY"), CadIconId::PageSetup);
    addMenuItem(menuPlik, QStringLiteral("Menedżer p&loterów..."), QStringLiteral("MENEDŻERPLOTERÓW"), CadIconId::PlotterMgr);
    addMenuItem(menuPlik, QStringLiteral("Menedżer &stylów wydruku..."), QStringLiteral("STYLEWYDRUKU"), CadIconId::PlotStyleMgr);
    addMenuItem(menuPlik, QStringLiteral("Pod&gląd wydruku"), QStringLiteral("PODGLĄD"), CadIconId::PrintPreview);
    addMenuItem(menuPlik, QStringLiteral("&Drukuj..."), QStringLiteral("DRUKUJ"), CadIconId::PlotPrint, QKeySequence{QStringLiteral("Ctrl+P")});
    addMenuItem(menuPlik, QStringLiteral("Opu&blikuj..."), QStringLiteral("OPUBLIKUJ"), CadIconId::Publish);
    addMenuItem(menuPlik, QStringLiteral("Pokaż szczegóły wydruku i publikacji..."), QStringLiteral("SZCZEGÓŁYWYDRUKU"), CadIconId::PublishDetails);
    menuPlik->addSeparator();

    auto* narzedziaRysMenu = menuPlik->addMenu(QStringLiteral("Narzędzia &rysunkowe"));
    addMenuItem(narzedziaRysMenu, QStringLiteral("&Testuj"), QStringLiteral("TESTUJ"));
    addMenuItem(narzedziaRysMenu, QStringLiteral("&Odzyskaj..."), QStringLiteral("ODZYSKAJ"));
    addMenuItem(narzedziaRysMenu, QStringLiteral("Odzyskaj z rysunkami &Xref..."), QStringLiteral("ODZYSKAJWSZYSTKO"));
    addMenuItem(narzedziaRysMenu, QStringLiteral("&Menedżer odzyskiwania rysunku..."), QStringLiteral("ODZYSKIWANIERYS"));
    addMenuItem(narzedziaRysMenu, QStringLiteral("&Usuń..."), QStringLiteral("OCZYŚĆ"));

    addMenuItem(menuPlik, QStringLiteral("&Wyślij..."), QStringLiteral("WYŚLIJ"));
    addMenuItem(menuPlik, QStringLiteral("Właściwoś&ci projektu..."), QStringLiteral("WŁAŚCIWOŚCIRYS"), CadIconId::DrawingProps);
    menuPlik->addSeparator();
    auto* recentMenu = menuPlik->addMenu(QStringLiteral("Ostatnie &rysunki"));
    connect(recentMenu, &QMenu::aboutToShow, this, [this, recentMenu] { populateRecentFilesMenu(recentMenu); });
    menuPlik->addSeparator();
    auto* exitAction = addMenuItem(menuPlik, QStringLiteral("Zakoń&cz"), QStringLiteral("ZAKOŃCZ"), std::nullopt, QKeySequence{QStringLiteral("Ctrl+Q")});
    connect(exitAction, &QAction::triggered, this, &QWidget::close);

    // 2. Edycja
    auto* menuEdycja = mb->addMenu(QStringLiteral("&Edycja"));
    addMenuItem(menuEdycja, QStringLiteral("Co&faj Nowy fragment i zoom"), QStringLiteral("COFNIJ"), CadIconId::Undo, QKeySequence{QStringLiteral("Ctrl+Z")});
    addMenuItem(menuEdycja, QStringLiteral("O&dtwórz"), QStringLiteral("PONÓW"), CadIconId::Redo, QKeySequence{QStringLiteral("Ctrl+Y")}, false);
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, QStringLiteral("W&ytnij"), QStringLiteral("WYTNIJ"), CadIconId::Cut, QKeySequence{QStringLiteral("Ctrl+X")});
    addMenuItem(menuEdycja, QStringLiteral("&Kopiuj"), QStringLiteral("KOPIUJSCHOWEK"), CadIconId::CopyClip, QKeySequence{QStringLiteral("Ctrl+C")});
    addMenuItem(menuEdycja, QStringLiteral("Kopiuj z punktem b&azowym"), QStringLiteral("KOPIUJBAZ"), CadIconId::CopyBase, QKeySequence{QStringLiteral("Ctrl+Shift+C")});
    addMenuItem(menuEdycja, QStringLiteral("Kopiuj p&ołączenie"), QStringLiteral("KOPIUJPOŁ"), CadIconId::CopyLink);
    addMenuItem(menuEdycja, QStringLiteral("&Wklej"), QStringLiteral("WKLEJ"), CadIconId::PasteClip, QKeySequence{QStringLiteral("Ctrl+V")});
    addMenuItem(menuEdycja, QStringLiteral("Wkl&ej jako blok"), QStringLiteral("WKLEJBLOK"), CadIconId::PasteBlock, QKeySequence{QStringLiteral("Ctrl+Shift+V")});
    addMenuItem(menuEdycja, QStringLiteral("Wklej jako &hiperłącze"), QStringLiteral("WKLEJHIPERŁ"), std::nullopt, {}, false);
    addMenuItem(menuEdycja, QStringLiteral("Wklej z o&ryginalnymi współrzędnymi"), QStringLiteral("WKLEJORYG"));
    addMenuItem(menuEdycja, QStringLiteral("Wklej &specjalnie..."), QStringLiteral("WKLEJSPEC"), CadIconId::PasteSpecial);
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, QStringLiteral("Wy&czyść"), QStringLiteral("WYMAŻ"), CadIconId::ModErase, QKeySequence{QStringLiteral("Del")});
    addMenuItem(menuEdycja, QStringLiteral("Wy&bierz wszystko"), QStringLiteral("WYBIERZWSZYSTKO"), CadIconId::SelectAll, QKeySequence{QStringLiteral("Ctrl+A")});
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, QStringLiteral("Połączenia &OLE..."), QStringLiteral("POŁĄCZENIAOLE"), std::nullopt, {}, false);
    menuEdycja->addSeparator();
    addMenuItem(menuEdycja, QStringLiteral("&Znajdź..."), QStringLiteral("ZNAJDŹ"), CadIconId::FindText);

    // 3. Widok
    auto* menuWidok = mb->addMenu(QStringLiteral("&Widok"));
    addMenuItem(menuWidok, QStringLiteral("Prz&erysuj"), QStringLiteral("PRZERYSUJ"), CadIconId::Redraw);
    addMenuItem(menuWidok, QStringLiteral("&Regen"), QStringLiteral("REGEN"));
    addMenuItem(menuWidok, QStringLiteral("Regen &wszystko"), QStringLiteral("REGENWSZYSTKO"));
    menuWidok->addSeparator();

    auto* zoomSub = menuWidok->addMenu(QStringLiteral("&Zoom"));
    addMenuItem(zoomSub, QStringLiteral("&Czas rzeczywisty"), QStringLiteral("ZOOMCZAS"), CadIconId::ZoomRealtime);
    addMenuItem(zoomSub, QStringLiteral("&Poprzedni"), QStringLiteral("ZOOMPOPRZ"), CadIconId::ZoomPrevious);
    addMenuItem(zoomSub, QStringLiteral("&Okno"), QStringLiteral("ZOOMOKNO"), CadIconId::ZoomWindow);
    zoomSub->addSeparator();
    auto* zoomExtAct = addMenuItem(zoomSub, QStringLiteral("&Zakres"), QStringLiteral("ZOOMZAKRES"));
    connect(zoomExtAct, &QAction::triggered, this, [this]() {
        if (canvasWidget_) {
            canvasWidget_->zoomExtents();
        }
    });

    auto* panSub = menuWidok->addMenu(QStringLiteral("Nowy &fragment"));
    addMenuItem(panSub, QStringLiteral("&Czas rzeczywisty"), QStringLiteral("PAN"), CadIconId::Pan);
    addMenuItem(panSub, QStringLiteral("&Punkt"), QStringLiteral("PANPUNKT"));

    addMenuItem(menuWidok, QStringLiteral("&SteeringWheels"), QStringLiteral("NAVWHEEL"), CadIconId::SteeringWheels);
    addMenuItem(menuWidok, QStringLiteral("Show&Motion"), QStringLiteral("SHOWMOTION"), CadIconId::ShowMotion);

    auto* orbitaSub = menuWidok->addMenu(QStringLiteral("Or&bita"));
    addMenuItem(orbitaSub, QStringLiteral("&Ograniczona orbita"), QStringLiteral("3DORBITA"));
    addMenuItem(orbitaSub, QStringLiteral("&Swobodna orbita"), QStringLiteral("3DFORBITA"));
    addMenuItem(orbitaSub, QStringLiteral("&Ciągła orbita"), QStringLiteral("3DCORBITA"));

    auto* kameraSub = menuWidok->addMenu(QStringLiteral("&Kamera"));
    addMenuItem(kameraSub, QStringLiteral("Dostosuj &odległość"), QStringLiteral("KAMERAODL"));

    auto* spacerSub = menuWidok->addMenu(QStringLiteral("Spacer i prze&lot"));
    addMenuItem(spacerSub, QStringLiteral("&Spacer"), QStringLiteral("3DSPACER"));
    addMenuItem(spacerSub, QStringLiteral("&Przelot"), QStringLiteral("3DPRZELOT"));

    addMenuItem(menuWidok, QStringLiteral("Pod&gląd"), QStringLiteral("PODGLĄDWIDOKU"));
    menuWidok->addSeparator();
    addMenuItem(menuWidok, QStringLiteral("Wy&czyść ekran"), QStringLiteral("CZYŚĆEKRAN"), std::nullopt, QKeySequence{QStringLiteral("Ctrl+0")});
    menuWidok->addSeparator();

    auto* rzutnieSub = menuWidok->addMenu(QStringLiteral("Rzu&tnie"));
    addMenuItem(rzutnieSub, QStringLiteral("&1 rzutnia"), QStringLiteral("RZUTNIE1"));
    addMenuItem(rzutnieSub, QStringLiteral("&2 rzutnie"), QStringLiteral("RZUTNIE2"));
    addMenuItem(rzutnieSub, QStringLiteral("&3 rzutnie"), QStringLiteral("RZUTNIE3"));
    addMenuItem(rzutnieSub, QStringLiteral("&4 rzutnie"), QStringLiteral("RZUTNIE4"));

    addMenuItem(menuWidok, QStringLiteral("&Nazwane widoki..."), QStringLiteral("WIDOK"), CadIconId::NamedViews);

    auto* widoki3dSub = menuWidok->addMenu(QStringLiteral("Widoki &3D"));
    addMenuItem(widoki3dSub, QStringLiteral("&Góra"), QStringLiteral("WIDOKGÓRA"));
    addMenuItem(widoki3dSub, QStringLiteral("&Dół"), QStringLiteral("WIDOKDÓŁ"));
    addMenuItem(widoki3dSub, QStringLiteral("&Lewy"), QStringLiteral("WIDOKLEWY"));
    addMenuItem(widoki3dSub, QStringLiteral("&Prawy"), QStringLiteral("WIDOKPRAWY"));
    addMenuItem(widoki3dSub, QStringLiteral("&Przód"), QStringLiteral("WIDOKPRZÓD"));
    addMenuItem(widoki3dSub, QStringLiteral("&Tył"), QStringLiteral("WIDOKTYŁ"));

    addMenuItem(menuWidok, QStringLiteral("&Utwórz kamerę"), QStringLiteral("KAMERA"), CadIconId::CreateCamera);
    menuWidok->addSeparator();

    auto* opisoweSub = menuWidok->addMenu(QStringLiteral("Pokaż ob&iekty opisowe"));
    addMenuItem(opisoweSub, QStringLiteral("&Zawsze"), QStringLiteral("ANNOALLVISIBLE"));

    menuWidok->addSeparator();
    addMenuItem(menuWidok, QStringLiteral("Ukry&j"), QStringLiteral("UKRYJ"), CadIconId::Hide3D);

    auto* styleWizSub = menuWidok->addMenu(QStringLiteral("&Style wizualne"));
    addMenuItem(styleWizSub, QStringLiteral("&Model szkieletowy 2D"), QStringLiteral("STYLWIZ2D"));
    addMenuItem(styleWizSub, QStringLiteral("&Szkieletowy"), QStringLiteral("STYLWIZ3D"));
    addMenuItem(styleWizSub, QStringLiteral("&Ukryty"), QStringLiteral("STYLWIZUKRYTY"));

    auto* renderujSub = menuWidok->addMenu(QStringLiteral("Ren&deruj"));
    addMenuItem(renderujSub, QStringLiteral("&Renderuj"), QStringLiteral("RENDERUJ"));

    addMenuItem(menuWidok, QStringLiteral("&Animacje na torze ruchu..."), QStringLiteral("ANIMACJATORU"), CadIconId::MotionPath);
    menuWidok->addSeparator();

    auto* wyswietlSub = menuWidok->addMenu(QStringLiteral("&Wyświetl"));
    addMenuItem(wyswietlSub, QStringLiteral("Ikona &LUW"), QStringLiteral("IKONALUW"));
    addMenuItem(wyswietlSub, QStringLiteral("&ViewCube"), QStringLiteral("NAVVCUBE"));
    addMenuItem(wyswietlSub, QStringLiteral("Okno &tekstowe"), QStringLiteral("OKNOTEKST"));

    addMenuItem(menuWidok, QStringLiteral("&Paski narzędzi..."), QStringLiteral("DOSTOSUJ"), CadIconId::ToolbarsConfig);

    // 4. Wstaw
    auto* menuWstaw = mb->addMenu(QStringLiteral("W&staw"));
    addMenuItem(menuWstaw, QStringLiteral("&Blok..."), QStringLiteral("WSTAW"), CadIconId::DrawInsertBlock);
    addMenuItem(menuWstaw, QStringLiteral("Z b&iblioteki"), QStringLiteral("BIBLIOTEKA"), CadIconId::Library);
    addMenuItem(menuWstaw, QStringLiteral("&Marketplace..."), QStringLiteral("MARKETPLACE"), CadIconId::Marketplace);
    addMenuItem(menuWstaw, QStringLiteral("Od&niesienie do pliku DWG..."), QStringLiteral("XDOŁĄCZ"), CadIconId::DwgRef);
    addMenuItem(menuWstaw, QStringLiteral("Podkładanie DW&F..."), QStringLiteral("DOŁĄCZDWF"), CadIconId::DwfUnderlay);
    addMenuItem(menuWstaw, QStringLiteral("Podkładanie D&GN..."), QStringLiteral("DOŁĄCZDGN"), CadIconId::DgnUnderlay);
    addMenuItem(menuWstaw, QStringLiteral("&Odniesienie do obrazu rastrowego..."), QStringLiteral("DOŁĄCZOBRAZ"), CadIconId::RasterImage);
    addMenuItem(menuWstaw, QStringLiteral("Dopasu&j obraz dwoma punktami"), QStringLiteral("DOPASUJOBRAZ"), CadIconId::RasterImage);
    addMenuItem(menuWstaw, QStringLiteral("&Pole..."), QStringLiteral("WSTAWPOLE"), CadIconId::FieldText);
    menuWstaw->addSeparator();

    auto* ukladSub = menuWstaw->addMenu(QStringLiteral("&Układ"));
    addMenuItem(ukladSub, QStringLiteral("&Nowy układ"), QStringLiteral("NOWYUKŁAD"), CadIconId::NewLayout);
    addMenuItem(ukladSub, QStringLiteral("Układ z &szablonu..."), QStringLiteral("UKŁADSZABLON"), CadIconId::LayoutFromTemplate);
    addMenuItem(ukladSub, QStringLiteral("Kreator Utwórz &układ"), QStringLiteral("KREATORUKŁADU"));

    menuWstaw->addSeparator();
    addMenuItem(menuWstaw, QStringLiteral("&3D Studio..."), QStringLiteral("3DSIN"), CadIconId::Import3ds);
    addMenuItem(menuWstaw, QStringLiteral("Plik &ACIS..."), QStringLiteral("ACISIN"), CadIconId::ImportSat);
    addMenuItem(menuWstaw, QStringLiteral("Drawing &Exchange Binary (DXB)..."), QStringLiteral("DXBIN"), CadIconId::ImportDxb);
    addMenuItem(menuWstaw, QStringLiteral("Metaplik &Windows..."), QStringLiteral("WMFIN"), CadIconId::ImportWmf);
    addMenuItem(menuWstaw, QStringLiteral("Obiekt O&LE..."), QStringLiteral("WSTAWOBIEKT"), CadIconId::OleObject);
    menuWstaw->addSeparator();
    addMenuItem(menuWstaw, QStringLiteral("&Dołącz odnośnik..."), QStringLiteral("DOŁĄCZODNOŚNIK"), CadIconId::ExternalRefs);
    addMenuItem(menuWstaw, QStringLiteral("Prz&ytnij odnośnik"), QStringLiteral("PRZYTNIJODNOŚNIK"), CadIconId::ExternalRefs);
    addMenuItem(menuWstaw, QStringLiteral("Odnoś&niki..."), QStringLiteral("ODNOŚNIKI"), CadIconId::ExternalRefs);
    menuWstaw->addSeparator();
    addMenuItem(menuWstaw, QStringLiteral("&Hiperłącze..."), QStringLiteral("HIPERŁĄCZE"), CadIconId::Hyperlink, QKeySequence{QStringLiteral("Ctrl+K")});

    // 5. Format
    auto* menuFormat = mb->addMenu(QStringLiteral("F&ormat"));
    addMenuItem(menuFormat, QStringLiteral("&Warstwa..."), QStringLiteral("WARSTWA"), CadIconId::LayerProps);
    addMenuItem(menuFormat, QStringLiteral("&Menedżer stanów warstw..."), QStringLiteral("STANWARSTW"), CadIconId::LayerStateMgr);

    auto* obrobkaWarstwySub = menuFormat->addMenu(QStringLiteral("&Narzędzia obróbki warstwy"));
    addMenuItem(obrobkaWarstwySub, QStringLiteral("Ust&al warstwę obiektu jako bieżącą"), QStringLiteral("WARSTWABIEŻ"), CadIconId::LayerMakeCurrent);
    addMenuItem(obrobkaWarstwySub, QStringLiteral("Pop&rzednia warstwa"), QStringLiteral("WARSTWAPOPRZ"), CadIconId::LayerPrevious);
    addMenuItem(obrobkaWarstwySub, QStringLiteral("&Spacer warstwowy..."), QStringLiteral("SPACERWARSTW"), CadIconId::LayerWalk);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, QStringLiteral("&Dopasowanie warstw"), QStringLiteral("DOPASUJWARSTWĘ"), CadIconId::LayerMatch);
    addMenuItem(obrobkaWarstwySub, QStringLiteral("&Zmień na warstwę bieżącą"), QStringLiteral("ZMIEŃNAWARSTWĘBIEŻ"), CadIconId::LayerChangeToCurrent);
    addMenuItem(obrobkaWarstwySub, QStringLiteral("&Kopiuj obiekty na nową warstwę"), QStringLiteral("KOPIUJNAWARSTWĘ"), CadIconId::LayerCopyObjects);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, QStringLiteral("&Izolowanie warstwy"), QStringLiteral("IZOLUJWARSTWĘ"), CadIconId::LayerIsolate);
    addMenuItem(obrobkaWarstwySub, QStringLiteral("Izo&luj warstwę w bieżącej rzutni"), QStringLiteral("IZOLUJWRZUTNI"), CadIconId::LayerVpFreeze);
    addMenuItem(obrobkaWarstwySub, QStringLiteral("&Anuluj izolowanie warstwy"), QStringLiteral("ODIZOLUJWARSTWĘ"), CadIconId::LayerUnisolate);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, QStringLiteral("&Wyłączenie warstwy"), QStringLiteral("WYŁĄCZWARSTWĘ"), CadIconId::LayerOff);
    addMenuItem(obrobkaWarstwySub, QStringLiteral("Włą&cz wszystkie warstwy"), QStringLiteral("WŁĄCZWSZYSTKIE"), CadIconId::LayerOnAll);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, QStringLiteral("Za&mrożenie warstwy"), QStringLiteral("ZAMROŹWARSTWĘ"), CadIconId::LayerFreeze);
    addMenuItem(obrobkaWarstwySub, QStringLiteral("Rozmroź wszystkie wars&twy"), QStringLiteral("ROZMROŹWSZYSTKIE"), CadIconId::LayerThawAll);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, QStringLiteral("Za&blokowanie warstwy"), QStringLiteral("ZABLOKUJWARSTWĘ"), CadIconId::LayerLock);
    addMenuItem(obrobkaWarstwySub, QStringLiteral("&Odblokowanie warstwy"), QStringLiteral("ODBLOKUJWARSTWĘ"), CadIconId::LayerUnlock);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, QStringLiteral("Scale&nie warstw"), QStringLiteral("SCALWARSTWY"), CadIconId::LayerMerge);
    addMenuItem(obrobkaWarstwySub, QStringLiteral("&Usunięcie warstwy"), QStringLiteral("USUŃWARSTWĘ"), CadIconId::LayerDelete);

    addMenuItem(menuFormat, QStringLiteral("&Kolor..."), QStringLiteral("KOLOR"), CadIconId::ColorWheel);
    addMenuItem(menuFormat, QStringLiteral("Ro&dzaj linii..."), QStringLiteral("RODZAJLINII"));
    addMenuItem(menuFormat, QStringLiteral("Ska&la rodzajów linii..."), QStringLiteral("SKALARL"));
    addMenuItem(menuFormat, QStringLiteral("Pokaż szero&kości linii"), QStringLiteral("SZERLINII"), CadIconId::PropLineweightDefault);
    addMenuItem(menuFormat, QStringLiteral("P&rzygaszaj zablokowane warstwy"), QStringLiteral("PRZYGASZANIE"), CadIconId::LayerLock);
    addMenuItem(menuFormat, QStringLiteral("&Lista skal..."), QStringLiteral("EDYTUJLISTĘSKAL"), CadIconId::ScaleList);
    menuFormat->addSeparator();
    addMenuItem(menuFormat, QStringLiteral("Styl &tekstu..."), QStringLiteral("STYL"), CadIconId::TextStyle);
    addMenuItem(menuFormat, QStringLiteral("Styl &wymiarowania..."), QStringLiteral("STYLWYM"), CadIconId::DimStyle);
    addMenuItem(menuFormat, QStringLiteral("Styl ta&beli..."), QStringLiteral("STYLTABELI"), CadIconId::TableStyle);
    addMenuItem(menuFormat, QStringLiteral("&Styl wielolinii odniesienia"), QStringLiteral("STYLWLODN"), CadIconId::MLeaderStyle);
    addMenuItem(menuFormat, QStringLiteral("Styl wydruku..."), QStringLiteral("STYLWYDRUKU"), CadIconId::PlotStyleIcon, {}, false);
    addMenuItem(menuFormat, QStringLiteral("Styl &punktu..."), QStringLiteral("STYLPD"), CadIconId::PointStyle);
    addMenuItem(menuFormat, QStringLiteral("Styl &multilinii..."), QStringLiteral("STYLML"), CadIconId::MLineStyle);
    menuFormat->addSeparator();
    addMenuItem(menuFormat, QStringLiteral("&Jednostki..."), QStringLiteral("JEDN"), CadIconId::UnitsIcon);
    addMenuItem(menuFormat, QStringLiteral("&Grubość"), QStringLiteral("GRUBOŚĆ"), CadIconId::ThicknessIcon);
    addMenuItem(menuFormat, QStringLiteral("&Granice rysunku"), QStringLiteral("GRANICE"));
    menuFormat->addSeparator();
    addMenuItem(menuFormat, QStringLiteral("&Zmień nazwę..."), QStringLiteral("ZMIEŃNAZWĘ"), CadIconId::RenameIcon);

    // 6. Narzędzia
    auto* menuNarzedzia = mb->addMenu(QStringLiteral("&Narzędzia"));

    auto* obszaryRobSub = menuNarzedzia->addMenu(QStringLiteral("&Obszary robocze"));
    addMenuItem(obszaryRobSub, QStringLiteral("MicroCAD 2D"), QStringLiteral("OBSZARROBOCZY"));
    obszaryRobSub->addSeparator();
    addMenuItem(obszaryRobSub, QStringLiteral("&Ustawienia obszaru roboczego..."), QStringLiteral("USTOBSZARU"), CadIconId::WorkspaceGear);

    auto* paletySub = menuNarzedzia->addMenu(QStringLiteral("&Palety"));
    addMenuItem(paletySub, QStringLiteral("&Właściwości"), QStringLiteral("WŁAŚCIWOŚCI"), CadIconId::PropertiesPalette, QKeySequence{QStringLiteral("Ctrl+1")});
    addMenuItem(paletySub, QStringLiteral("&Biblioteka"), QStringLiteral("BIBLIOTEKA"), CadIconId::Library);
    addMenuItem(paletySub, QStringLiteral("W&arstwy"), QStringLiteral("WARSTWA"), CadIconId::LayerManager);
    addMenuItem(paletySub, QStringLiteral("Palety &narzędzi"), QStringLiteral("PALETYNARZ"), CadIconId::ToolPalettes, QKeySequence{QStringLiteral("Ctrl+3")});
    addMenuItem(paletySub, QStringLiteral("&DesignCenter"), QStringLiteral("ADCENTER"), CadIconId::DesignCenter, QKeySequence{QStringLiteral("Ctrl+2")});

    auto* paskiNarzSub = menuNarzedzia->addMenu(QStringLiteral("&Paski narzędzi"));
    auto* autocadToolbarsMenu = paskiNarzSub->addMenu(QStringLiteral("&MicroCAD"));
    populateAutoCadToolbarsSubmenu(autocadToolbarsMenu);

    auto* cmdLineToggleAct = addMenuItem(
        menuNarzedzia,
        QStringLiteral("&Wiersz polecenia"),
        QStringLiteral("WIERSZPOLECENIA"),
        CadIconId::CommandLineIcon,
        QKeySequence{QStringLiteral("Ctrl+9")}
    );
    connect(cmdLineToggleAct, &QAction::triggered, this, [this]() {
        if (commandDock_) {
            commandDock_->setVisible(!commandDock_->isVisible());
        }
    });

    addMenuItem(menuNarzedzia, QStringLiteral("Wy&czyść ekran"), QStringLiteral("CZYŚĆEKRAN"), std::nullopt, QKeySequence{QStringLiteral("Ctrl+0")});
    menuNarzedzia->addSeparator();
    addMenuItem(menuNarzedzia, QStringLiteral("Pisow&nia"), QStringLiteral("PISOWNIA"), CadIconId::SpellCheck);
    addMenuItem(menuNarzedzia, QStringLiteral("Szy&bki wybór..."), QStringLiteral("SZYBKIWYBÓR"), CadIconId::QuickSelect);

    auto* porzadekSub = menuNarzedzia->addMenu(QStringLiteral("Por&ządek wyświetlania"));
    addDrawOrderActions(porzadekSub);

    auto* zapytaniaSub = menuNarzedzia->addMenu(QStringLiteral("&Zapytania"));
    addMenuItem(zapytaniaSub, QStringLiteral("&Zmierz geometrię"), QStringLiteral("ZMIERZGEOM"), CadIconId::DimAligned);
    zapytaniaSub->addSeparator();
    addMenuItem(zapytaniaSub, QStringLiteral("&Odległość"), QStringLiteral("ODLEG"), CadIconId::DimAligned);
    addMenuItem(zapytaniaSub, QStringLiteral("P&romień"), QStringLiteral("ZMIERZPROMIEŃ"), CadIconId::DimRadius);
    addMenuItem(zapytaniaSub, QStringLiteral("&Kąt"), QStringLiteral("ZMIERZKĄT"), CadIconId::DimAngular);
    addMenuItem(zapytaniaSub, QStringLiteral("&Pole"), QStringLiteral("POLE"), CadIconId::DrawBoundary);
    addMenuItem(zapytaniaSub, QStringLiteral("&Współrzędne punktu"), QStringLiteral("ID"), CadIconId::DrawPoint);
    addMenuItem(zapytaniaSub, QStringLiteral("&Lista"), QStringLiteral("LISTA"), CadIconId::QuickSelect);

    addMenuItem(menuNarzedzia, QStringLiteral("Ak&tualizuj pola"), QStringLiteral("AKTUALIZUJPOLA"), CadIconId::UpdateFields);
    menuNarzedzia->addSeparator();
    addMenuItem(menuNarzedzia, QStringLiteral("&Edytor bloku"), QStringLiteral("EDYTORBLOKU"), CadIconId::BlockEditor);

    auto* edycjaLokalnaSub = menuNarzedzia->addMenu(QStringLiteral("Edycja lokalna odnośników i bloków"));
    addMenuItem(edycjaLokalnaSub, QStringLiteral("&Edytuj odnośnik lub blok"), QStringLiteral("EDYTUJODN"));

    addMenuItem(menuNarzedzia, QStringLiteral("Wyodrębnianie danyc&h..."), QStringLiteral("WYODRĘBNIANIEDANYCH"), CadIconId::DataExtraction);

    auto* laczaDanychSub = menuNarzedzia->addMenu(QStringLiteral("Łącza danyc&h"));
    addMenuItem(laczaDanychSub, QStringLiteral("&Menedżer łączy danych..."), QStringLiteral("ŁĄCZADANYCH"));

    menuNarzedzia->addSeparator();
    auto* rejestratorSub = menuNarzedzia->addMenu(QStringLiteral("&Rejestrator operacji"));
    addMenuItem(rejestratorSub, QStringLiteral("&Nagraj"), QStringLiteral("REJOPER"));

    addMenuItem(menuNarzedzia, QStringLiteral("&Wczytaj aplikację..."), QStringLiteral("WCZYTAJAPL"), CadIconId::LoadApp);
    addMenuItem(menuNarzedzia, QStringLiteral("Uruchom s&krypt..."), QStringLiteral("SKRYPT"), CadIconId::ScriptRun);

    auto* makroSub = menuNarzedzia->addMenu(QStringLiteral("&Makro"));
    addMenuItem(makroSub, QStringLiteral("&Makra..."), QStringLiteral("MAKRA"));

    auto* autolispSub = menuNarzedzia->addMenu(QStringLiteral("AutoLI&SP"));
    addMenuItem(autolispSub, QStringLiteral("&Edytor Visual LISP"), QStringLiteral("VLIDE"));

    menuNarzedzia->addSeparator();
    auto* wyswietlObrazSub = menuNarzedzia->addMenu(QStringLiteral("Wyświetl &obraz"));
    addMenuItem(wyswietlObrazSub, QStringLiteral("&Wyświetl..."), QStringLiteral("ODTWARZAJ"));

    menuNarzedzia->addSeparator();
    auto* nowyLuwSub = menuNarzedzia->addMenu(QStringLiteral("Nowy &LUW"));
    addMenuItem(nowyLuwSub, QStringLiteral("&Świat"), QStringLiteral("LUWŚWIAT"));
    addMenuItem(nowyLuwSub, QStringLiteral("&Początek"), QStringLiteral("LUWPOCZĄTEK"));
    addMenuItem(nowyLuwSub, QStringLiteral("&3 punkty"), QStringLiteral("LUW3P"));

    addMenuItem(menuNarzedzia, QStringLiteral("N&azwane LUW..."), QStringLiteral("MENEDŻERLUW"), CadIconId::NamedUcs);
    menuNarzedzia->addSeparator();
    addMenuItem(menuNarzedzia, QStringLiteral("Położenie &geograficzne..."), QStringLiteral("GEOPOŁOŻENIE"), CadIconId::GeoLocation);
    menuNarzedzia->addSeparator();

    auto* standardySub = menuNarzedzia->addMenu(QStringLiteral("Standardy &CAD"));
    addMenuItem(standardySub, QStringLiteral("&Konfiguruj..."), QStringLiteral("STANDARDY"));

    auto* kreatorySub = menuNarzedzia->addMenu(QStringLiteral("&Kreatory"));
    addMenuItem(kreatorySub, QStringLiteral("Dodaj &ploter..."), QStringLiteral("DODAJPLOTER"));

    addMenuItem(menuNarzedzia, QStringLiteral("Ustaw&ienia rysunkowe..."), QStringLiteral("USTRYS"));

    auto* pulpitSub = menuNarzedzia->addMenu(QStringLiteral("&Pulpit"));
    addMenuItem(pulpitSub, QStringLiteral("Dostosuj..."), QStringLiteral("DOSTOSUJ"));

    auto* dostosujSub = menuNarzedzia->addMenu(QStringLiteral("&Dostosuj"));
    addMenuItem(dostosujSub, QStringLiteral("&Interfejs..."), QStringLiteral("CUI"));
    addMenuItem(dostosujSub, QStringLiteral("&Paski narzędzi..."), QStringLiteral("DOSTOSUJ"));

    addMenuItem(menuNarzedzia, QStringLiteral("&Opcje..."), QStringLiteral("OPCJE"), CadIconId::OptionsCheck);

    auto* licencjaSub = menuNarzedzia->addMenu(QStringLiteral("Wypożyczanie &licencji"));
    addMenuItem(licencjaSub, QStringLiteral("&Wypożycz licencję..."), QStringLiteral("LICENCJA"));

    // 7. Rysuj
    auto* menuRysuj = mb->addMenu(QStringLiteral("&Rysuj"));

    auto* modelowanieSub = menuRysuj->addMenu(QStringLiteral("Mo&delowanie"));
    addMenuItem(modelowanieSub, QStringLiteral("&Kostka"), QStringLiteral("KOSTKA"));
    addMenuItem(modelowanieSub, QStringLiteral("&Walec"), QStringLiteral("WALEC"));
    addMenuItem(modelowanieSub, QStringLiteral("&Kula"), QStringLiteral("KULA"));

    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, QStringLiteral("&Linia"), QStringLiteral("LINIA"), CadIconId::DrawLine);
    addMenuItem(menuRysuj, QStringLiteral("Półprost&a"), QStringLiteral("PÓŁPROSTA"), CadIconId::DrawRay);
    addMenuItem(menuRysuj, QStringLiteral("Linia konst&rukcyjna"), QStringLiteral("PROSTA"), CadIconId::DrawXLine);
    addMenuItem(menuRysuj, QStringLiteral("&Multilinia"), QStringLiteral("MLINIA"), CadIconId::DrawMLine);
    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, QStringLiteral("&Polilinia"), QStringLiteral("PLINIA"), CadIconId::DrawPolyline);
    addMenuItem(menuRysuj, QStringLiteral("Polilinia &3D"), QStringLiteral("PLINIA3D"), CadIconId::Draw3DPoly);
    addMenuItem(menuRysuj, QStringLiteral("&Wielobok"), QStringLiteral("WIELOBOK"), CadIconId::DrawPolygon);
    addMenuItem(menuRysuj, QStringLiteral("Prosto&kąt"), QStringLiteral("PROSTOKĄT"), CadIconId::DrawRectangle);
    addMenuItem(menuRysuj, QStringLiteral("&Spirala"), QStringLiteral("SPIRALA"), CadIconId::DrawHelix);
    menuRysuj->addSeparator();

    auto* lukSub = menuRysuj->addMenu(QStringLiteral("Ł&uk"));
    addMenuItem(lukSub, QStringLiteral("&3 punkty"), QStringLiteral("ŁUK"), CadIconId::DrawArc);
    addMenuItem(lukSub, QStringLiteral("&Początek, środek, koniec"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, QStringLiteral("Początek, środek, &kąt"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, QStringLiteral("Początek, środek, &długość"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, QStringLiteral("Początek, &koniec, kąt"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, QStringLiteral("Początek, koniec, ki&erunek"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, QStringLiteral("Początek, koniec, p&romień"), QStringLiteral("ŁUK"));
    addMenuItem(lukSub, QStringLiteral("&Środek, początek, koniec"), QStringLiteral("ŁUK"));

    auto* okragSub = menuRysuj->addMenu(QStringLiteral("&Okrąg"));
    addMenuItem(okragSub, QStringLiteral("Środek, &promień"), QStringLiteral("OKRĄG"), CadIconId::DrawCircle);
    addMenuItem(okragSub, QStringLiteral("Środek, &średnica"), QStringLiteral("OKRĄG"));
    addMenuItem(okragSub, QStringLiteral("&2 punkty"), QStringLiteral("OKRĄG"));
    addMenuItem(okragSub, QStringLiteral("&3 punkty"), QStringLiteral("OKRĄG"));
    addMenuItem(okragSub, QStringLiteral("&Styczny, styczny, promień"), QStringLiteral("OKRĄG"));
    addMenuItem(okragSub, QStringLiteral("Styczny, styczny, s&tyczny"), QStringLiteral("OKRĄG"));

    addMenuItem(menuRysuj, QStringLiteral("&Pierścień"), QStringLiteral("PIERŚCIEŃ"), CadIconId::DrawDonut);
    addMenuItem(menuRysuj, QStringLiteral("Spla&jn"), QStringLiteral("SPLAJN"), CadIconId::DrawSpline);

    auto* elipsaSub = menuRysuj->addMenu(QStringLiteral("&Elipsa"));
    addMenuItem(elipsaSub, QStringLiteral("&Środek"), QStringLiteral("ELIPSAŚRODEK"), CadIconId::DrawEllipse);
    addMenuItem(elipsaSub, QStringLiteral("&Oś, koniec"), QStringLiteral("ELIPSA"));
    addMenuItem(elipsaSub, QStringLiteral("Ł&uk"), QStringLiteral("ŁUKELIPT"), CadIconId::DrawEllipseArc);

    auto* blokSub = menuRysuj->addMenu(QStringLiteral("&Blok"));
    addMenuItem(blokSub, QStringLiteral("&Utwórz..."), QStringLiteral("BLOK"), CadIconId::DrawMakeBlock);
    addMenuItem(blokSub, QStringLiteral("&Edytuj zawartość"), QStringLiteral("EDYTORBLOKU"), CadIconId::BlockEditor);
    addMenuItem(blokSub, QStringLiteral("&Zarządzaj blokami..."), QStringLiteral("BLOKI"), CadIconId::DrawInsertBlock);
    addMenuItem(blokSub, QStringLiteral("Zapisz &paczkę..."), QStringLiteral("PACZKA"), CadIconId::Library);
    addMenuItem(blokSub, QStringLiteral("&Baza"), QStringLiteral("BAZA"));
    addMenuItem(blokSub, QStringLiteral("&Definiuj atrybut"), QStringLiteral("DEFATR"));

    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, QStringLiteral("&Tabela..."), QStringLiteral("TABELA"), CadIconId::DrawTable);

    auto* punktSub = menuRysuj->addMenu(QStringLiteral("Pu&nkt"));
    addMenuItem(punktSub, QStringLiteral("&Pojedynczy punkt"), QStringLiteral("PUNKT"), CadIconId::DrawPoint);
    addMenuItem(punktSub, QStringLiteral("&Wiele punktów"), QStringLiteral("PUNKTYWIELE"), CadIconId::DrawPoint);
    addMenuItem(punktSub, QStringLiteral("Po&dziel"), QStringLiteral("PODZIEL"), CadIconId::DrawPoint);
    addMenuItem(punktSub, QStringLiteral("&Zmierz"), QStringLiteral("ZMIERZ"), CadIconId::DrawPoint);

    addMenuItem(menuRysuj, QStringLiteral("&Kreskuj..."), QStringLiteral("KRESKUJ"), CadIconId::DrawHatch);
    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, QStringLiteral("Gradie&nt..."), QStringLiteral("GRADIENT"), CadIconId::DrawGradient);
    addMenuItem(menuRysuj, QStringLiteral("O&bwiednia"), QStringLiteral("OBWIEDNIA"), CadIconId::DrawBoundary);
    addMenuItem(menuRysuj, QStringLiteral("&Skarpa"), QStringLiteral("SKARPA"), CadIconId::DrawSlope);
    addMenuItem(menuRysuj, QStringLiteral("&Region"), QStringLiteral("REGION"), CadIconId::DrawRegion);
    addMenuItem(menuRysuj, QStringLiteral("Pr&zykryj"), QStringLiteral("PRZYKRYJ"), CadIconId::DrawWipeout);
    addMenuItem(menuRysuj, QStringLiteral("&Chmurka wersji"), QStringLiteral("CHMURKA"), CadIconId::DrawRevCloud);
    menuRysuj->addSeparator();

    auto* tekstSub = menuRysuj->addMenu(QStringLiteral("&Tekst"));
    addMenuItem(tekstSub, QStringLiteral("Tekst &wielowierszowy..."), QStringLiteral("WTEKST"), CadIconId::DrawMText);
    addMenuItem(tekstSub, QStringLiteral("Tekst &jednowierszowy"), QStringLiteral("TEKST"));

    // 8. Wymiar
    auto* menuWymiar = mb->addMenu(QStringLiteral("W&ymiar"));
    addMenuItem(menuWymiar, QStringLiteral("&Szybki wymiar"), QStringLiteral("SWYMIAR"), CadIconId::DimQuick);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, QStringLiteral("Wskazany obi&ekt"), QStringLiteral("WYMIAR"), CadIconId::DimLinear);
    addMenuItem(menuWymiar, QStringLiteral("&Liniowy"), QStringLiteral("WYMLINIOWY"), CadIconId::DimLinear);
    addMenuItem(menuWymiar, QStringLiteral("&Normalny"), QStringLiteral("WYMNORMALNY"), CadIconId::DimAligned);
    addMenuItem(menuWymiar, QStringLiteral("&Długość łuku"), QStringLiteral("WYMŁUK"), CadIconId::DimArcLength);
    addMenuItem(menuWymiar, QStringLiteral("&Współrzędne"), QStringLiteral("WYMWSP"), CadIconId::DimOrdinate);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, QStringLiteral("P&romień"), QStringLiteral("WYMPROMIEŃ"), CadIconId::DimRadius);
    addMenuItem(menuWymiar, QStringLiteral("&Ucięty"), QStringLiteral("WYMZŁAM"), CadIconId::DimJogged);
    addMenuItem(menuWymiar, QStringLiteral("Średni&ca"), QStringLiteral("WYMŚREDNICA"), CadIconId::DimDiameter);
    addMenuItem(menuWymiar, QStringLiteral("&Kątowy"), QStringLiteral("WYMKĄT"), CadIconId::DimAngular);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, QStringLiteral("&Baza"), QStringLiteral("WYMBAZA"), CadIconId::DimBaseline);
    addMenuItem(menuWymiar, QStringLiteral("K&ontynuuj"), QStringLiteral("WYMSZEREG"), CadIconId::DimContinue);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, QStringLiteral("&Obszar wymiaru"), QStringLiteral("WYMOBSZAR"), CadIconId::DimSpace);
    addMenuItem(menuWymiar, QStringLiteral("&Przerwanie wymiaru"), QStringLiteral("WYMPRZERWIJ"), CadIconId::DimBreak);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, QStringLiteral("&Wielolinia odniesienia"), QStringLiteral("WLODN"), CadIconId::MLeaderStyle);
    addMenuItem(menuWymiar, QStringLiteral("&Tolerancja..."), QStringLiteral("TOLERANCJA"), CadIconId::DimTolerance);
    addMenuItem(menuWymiar, QStringLiteral("Znacznik śro&dka"), QStringLiteral("WYMŚRODEK"), CadIconId::DimCenterMark);
    addMenuItem(menuWymiar, QStringLiteral("&Kontrola"), QStringLiteral("WYMKONTROLA"), CadIconId::DimInspection);
    addMenuItem(menuWymiar, QStringLiteral("U&cięty liniowy"), QStringLiteral("WYMLINZŁAM"), CadIconId::DimJoggedLinear);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, QStringLiteral("Poc&hyl"), QStringLiteral("WYMPOCHYL"), CadIconId::DimOblique);

    auto* polTekstuSub = menuWymiar->addMenu(QStringLiteral("Położenie &tekstu"));
    addMenuItem(polTekstuSub, QStringLiteral("&Start"), QStringLiteral("WYMTEKSTSTART"), CadIconId::DimTextHome);
    addMenuItem(polTekstuSub, QStringLiteral("&Kąt"), QStringLiteral("WYMTEKSTKĄT"), CadIconId::DimTextAngle);
    polTekstuSub->addSeparator();
    addMenuItem(polTekstuSub, QStringLiteral("&Lewa"), QStringLiteral("WYMTEKSTLEWA"), CadIconId::DimTextLeft);
    addMenuItem(polTekstuSub, QStringLiteral("&Centrum"), QStringLiteral("WYMTEKSTCENTRUM"), CadIconId::DimTextCenter);
    addMenuItem(polTekstuSub, QStringLiteral("&Prawa"), QStringLiteral("WYMTEKSTPRAWA"), CadIconId::DimTextRight);

    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, QStringLiteral("Styl wy&miarowania..."), QStringLiteral("STYLWYM"), CadIconId::DimStyle);
    addMenuItem(menuWymiar, QStringLiteral("&Zamień"), QStringLiteral("WYMZAMIEŃ"), CadIconId::DimOverride);
    addMenuItem(menuWymiar, QStringLiteral("&Aktualizuj"), QStringLiteral("WYMAKTUALIZUJ"), CadIconId::DimUpdate);
    addMenuItem(menuWymiar, QStringLiteral("Ponowne skojarzenie wymi&arów"), QStringLiteral("WYMSKOJARZ"), CadIconId::DimReassociate);

    // 9. Zmiana
    auto* menuZmiana = mb->addMenu(QStringLiteral("&Zmiana"));
    addMenuItem(menuZmiana, QStringLiteral("&Właściwości"), QStringLiteral("WŁAŚCIWOŚCI"), CadIconId::PropertiesPalette);
    addMenuItem(menuZmiana, QStringLiteral("Uz&godnij właściwości"), QStringLiteral("UZGODNIJ"), CadIconId::MatchProperties);
    addMenuItem(menuZmiana, QStringLiteral("Zmień na &JakWarstwa"), QStringLiteral("USTJAKWARSTWA"), CadIconId::SetByLayer);

    auto* obiektSub = menuZmiana->addMenu(QStringLiteral("O&biekt"));
    addMenuItem(obiektSub, QStringLiteral("&Polilinia"), QStringLiteral("EDPLIN"));
    addMenuItem(obiektSub, QStringLiteral("&Splajn"), QStringLiteral("EDSPLAJN"));
    addMenuItem(obiektSub, QStringLiteral("&Kreskowanie..."), QStringLiteral("EDKRESK"));

    auto* przytnijSub = menuZmiana->addMenu(QStringLiteral("&Przytnij"));
    addMenuItem(przytnijSub, QStringLiteral("&Obraz"), QStringLiteral("PRZYTNIJOBRAZ"));
    addMenuItem(przytnijSub, QStringLiteral("O&dnośnik"), QStringLiteral("PRZYTNIJODN"));

    menuZmiana->addSeparator();
    auto* skalaOpisSub = menuZmiana->addMenu(QStringLiteral("Skala ob&iektu opisowego"));
    addMenuItem(skalaOpisSub, QStringLiteral("&Dodaj/usuń skale..."), QStringLiteral("SKALAOBIEKTU"));

    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, QStringLiteral("Wy&maż"), QStringLiteral("WYMAŻ"), CadIconId::ModErase);
    addMenuItem(menuZmiana, QStringLiteral("&Kopiuj"), QStringLiteral("KOPIUJ"), CadIconId::ModCopy);
    addMenuItem(menuZmiana, QStringLiteral("&Lustro"), QStringLiteral("LUSTRO"), CadIconId::ModMirror);
    addMenuItem(menuZmiana, QStringLiteral("&Odsuń"), QStringLiteral("ODSUŃ"), CadIconId::ModOffset);
    addMenuItem(menuZmiana, QStringLiteral("&Szyk..."), QStringLiteral("SZYK"), CadIconId::ModArray);
    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, QStringLiteral("&Przesuń"), QStringLiteral("PRZESUŃ"), CadIconId::ModMove);
    addMenuItem(menuZmiana, QStringLiteral("O&brót"), QStringLiteral("OBRÓĆ"), CadIconId::ModRotate);
    addMenuItem(menuZmiana, QStringLiteral("Sk&ala"), QStringLiteral("SKALA"), CadIconId::ModScale);
    addMenuItem(menuZmiana, QStringLiteral("&Rozciągnij"), QStringLiteral("ROZCIĄGNIJ"), CadIconId::ModStretch);
    addMenuItem(menuZmiana, QStringLiteral("Prze&dłuż"), QStringLiteral("PRZEDŁUŻ"), CadIconId::ModLengthen);
    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, QStringLiteral("&Utnij"), QStringLiteral("UTNIJ"), CadIconId::ModTrim);
    addMenuItem(menuZmiana, QStringLiteral("&Wydłuż"), QStringLiteral("WYDŁUŻ"), CadIconId::ModExtend);
    addMenuItem(menuZmiana, QStringLiteral("&Przerwij"), QStringLiteral("PRZERWIJ"), CadIconId::ModBreak);
    addMenuItem(menuZmiana, QStringLiteral("Dołą&cz"), QStringLiteral("POŁĄCZ"), CadIconId::ModJoin);
    addMenuItem(menuZmiana, QStringLiteral("&Fazuj"), QStringLiteral("FAZUJ"), CadIconId::ModChamfer);
    addMenuItem(menuZmiana, QStringLiteral("&Zaokrąglaj"), QStringLiteral("ZAOKRĄGLIJ"), CadIconId::ModFillet);
    menuZmiana->addSeparator();

    auto* operacje3dSub = menuZmiana->addMenu(QStringLiteral("Operacje &3D"));
    addMenuItem(operacje3dSub, QStringLiteral("&Obrót 3D"), QStringLiteral("OBRÓT3D"));
    addMenuItem(operacje3dSub, QStringLiteral("&Lustro 3D"), QStringLiteral("LUSTRO3D"));

    auto* edycjaRegionowSub = menuZmiana->addMenu(QStringLiteral("Edycja re&gionów"));
    addMenuItem(edycjaRegionowSub, QStringLiteral("&Suma"), QStringLiteral("SUMA"));
    addMenuItem(edycjaRegionowSub, QStringLiteral("&Różnica"), QStringLiteral("RÓŻNICA"));
    addMenuItem(edycjaRegionowSub, QStringLiteral("&Iloczyn"), QStringLiteral("ILOCZYN"));

    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, QStringLiteral("&Zmień obszar"), QStringLiteral("ZMIEŃOBSZAR"), CadIconId::ChangeSpace);
    addMenuItem(menuZmiana, QStringLiteral("&Rozbij"), QStringLiteral("ROZBIJ"), CadIconId::ModExplode);

    // 10. Okno
    auto* menuOkno = mb->addMenu(QStringLiteral("&Okno"));
    addMenuItem(menuOkno, QStringLiteral("Za&mknij"), QStringLiteral("ZAMKNIJ"), std::nullopt, QKeySequence{QStringLiteral("Ctrl+F4")});
    addMenuItem(menuOkno, QStringLiteral("Zamk&nij wszystko"), QStringLiteral("ZAMKNIJWSZYSTKO"));
    menuOkno->addSeparator();

    auto* zablokujPolSub = menuOkno->addMenu(QStringLiteral("&Zablokuj położenie"));
    populateLockPositionSubmenu(zablokujPolSub, false);

    menuOkno->addSeparator();
    addMenuItem(menuOkno, QStringLiteral("&Kaskadowo"), QStringLiteral("OKNAKASKADOWO"));
    addMenuItem(menuOkno, QStringLiteral("Sąsiadujące p&oziomo"), QStringLiteral("OKNAPOZIOMO"));
    addMenuItem(menuOkno, QStringLiteral("Sąsiadujące p&ionowo"), QStringLiteral("OKNAPIONOWO"));
    addMenuItem(menuOkno, QStringLiteral("&Uporządkuj ikony"), QStringLiteral("UPORZĄDKUJIKONY"));
    menuOkno->addSeparator();

    connect(menuOkno, &QMenu::aboutToShow, this, [this, menuOkno] {
        qDeleteAll(std::exchange(windowListActions_, {}));
        const auto before = menuOkno->actions();
        fillDrawingList(menuOkno);
        windowListActions_ = menuOkno->actions().mid(before.size());
    });
    // 11. Pomoc
    auto* menuPomoc = mb->addMenu(QStringLiteral("Pomo&c"));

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
    addMenuItem(menuPomoc, QStringLiteral("&Pomoc"), QStringLiteral("HELP"), CadIconId::HelpQuestion, QKeySequence{QStringLiteral("F1")});
    addMenuItem(menuPomoc, QStringLiteral("W&arsztat nowych możliwości"), QStringLiteral("WARSZTAT"));
    menuPomoc->addSeparator();

    auto* zasobySub = menuPomoc->addMenu(QStringLiteral("Dodatkowe &zasoby"));
    addMenuItem(zasobySub, QStringLiteral("&Baza wiedzy pomocy technicznej"), QStringLiteral("BAZAWIEDZY"));
    addMenuItem(zasobySub, QStringLiteral("B&ezpośrednie zasoby szkoleniowe"), QStringLiteral("SZKOLENIA"));
    addMenuItem(zasobySub, QStringLiteral("Be&zpośrednie centrum programisty"), QStringLiteral("CENTRUMDEV"));
    addMenuItem(zasobySub, QStringLiteral("&Pomoc programisty"), QStringLiteral("POMOCDEV"));
    addMenuItem(zasobySub, QStringLiteral("&Międzynarodowe grupy użytkowników"), QStringLiteral("GRUPYUŻYTKOWNIKÓW"));

    menuPomoc->addSeparator();
    addMenuItem(menuPomoc, QStringLiteral("&Wyślij opinię"), QStringLiteral("OPINIA"));
    menuPomoc->addSeparator();
    addMenuItem(menuPomoc, QStringLiteral("&Program na rzecz zaangażowania Klientów..."), QStringLiteral("ZAANGAŻOWANIEKLIENTÓW"));
    menuPomoc->addSeparator();
    addMenuItem(menuPomoc, QStringLiteral("&Informacje"), QStringLiteral("O_PROGRAMIE"));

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
    searchCollapseBtn_->setToolTip(QStringLiteral("Zwiń / rozwiń pole wyszukiwania"));
    searchCollapseBtn_->setStyleSheet(QStringLiteral(
        "QToolButton { color: #ced0d6; border: none; font-size: 11px; }"
        "QToolButton:hover { color: #ffffff; }"
    ));
    rightLayout->addWidget(searchCollapseBtn_);

    searchEdit_ = new QLineEdit{rightCorner};
    searchEdit_->setPlaceholderText(QStringLiteral("Wpisz słowo kluczowe lub frazę"));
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
    searchEdit_->setToolTip(comingSoonToolTip(QStringLiteral("Szukaj w pomocy")));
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
    searchMagBtn->setToolTip(QStringLiteral("Szukaj w pomocy"));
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
        QStringLiteral("Pomoc"),
        QStringLiteral("Menu pomocy MicroCAD"),
        QStringLiteral("Kliknij, aby otworzyć podręcznik, pobrać pomoc offline, pakiety językowe lub analizator wydajności."),
        QStringLiteral("HELP")
    ));
    connect(helpDropdownButton_, &QToolButton::clicked, this, &MainWindow::showHelpDropdownMenu);
    rightLayout->addWidget(helpDropdownButton_);

    mb->setCornerWidget(rightCorner, Qt::TopRightCorner);
}


} // namespace microcad::ui
