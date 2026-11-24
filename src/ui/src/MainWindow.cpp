#include <opencad2d/ui/MainWindow.hpp>

#include <opencad2d/ui/CadIcons.hpp>
#include <opencad2d/ui/CanvasWidget.hpp>
#include <opencad2d/ui/CommandLineDock.hpp>
#include <opencad2d/ui/Theme.hpp>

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
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <QWidgetAction>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace opencad2d::ui {

namespace {

QString darkPopupMenuStyleSheet() {
    return QStringLiteral(R"(
        QMenu {
            background-color: #323842;
            color: #e4e7ec;
            border: 1px solid #525a68;
            padding: 4px 0px;
            font-family: 'Segoe UI', sans-serif;
            font-size: 12px;
        }
        QMenu::icon {
            padding-left: 4px;
        }
        QMenu::item {
            padding: 4px 20px 4px 6px;
            color: #e4e7ec;
            background-color: transparent;
        }
        QMenu::item:selected {
            background-color: #336e96;
            color: #ffffff;
        }
        QMenu::item:disabled {
            color: #7c8492;
        }
        QMenu::separator {
            height: 1px;
            background: #474f5c;
            margin: 4px 1px;
        }
    )");
}

} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow{parent} {
    setWindowTitle(QStringLiteral("MicroCAD  2D Practice Drawings.dwg"));
    resize(1440, 860);
    setStyleSheet(Theme::autoCad2027StyleSheet());

    setDockOptions(
        QMainWindow::AnimatedDocks |
        QMainWindow::AllowNestedDocks |
        QMainWindow::AllowTabbedDocks
    );

    setupTopToolbarsRow1();
    addToolBarBreak(Qt::TopToolBarArea);
    setupTopToolbarsRow2();
    setupLeftDrawToolbar();
    setupRightModifyToolbar();
    setupCentralWorkspace();
    setupCommandDock();
    setupMenuBar();
    setupStatusBar();
    switchToDrawingTab(0);

    if (qApp) {
        qApp->installEventFilter(this);
    }
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (event && event->type() == QEvent::KeyPress) {
        if (centralStack_ &&
            centralStack_->currentWidget() == drawingPageWidget_ &&
            canvasWidget_ &&
            QApplication::activePopupWidget() == nullptr &&
            QApplication::activeModalWidget() == nullptr) {
            QWidget* focused = QApplication::focusWidget();
            // Do not hijack keys if the user explicitly clicked inside a QLineEdit (e.g. search bar or bottom console)
            if (qobject_cast<QLineEdit*>(focused) == nullptr && watched != canvasWidget_) {
                auto* keyEvent = static_cast<QKeyEvent*>(event);
                if (canvasWidget_->handleDynamicKeyPress(keyEvent)) {
                    return true;
                }
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

QString MainWindow::formatRichToolTip(
    const QString& title,
    const QString& summary,
    const QString& details,
    const QString& commandName
) {
    QString html = QStringLiteral(
        "<div style='max-width: 310px; color: #353535;'>"
        "<div style='font-weight: bold; font-size: 12px; color: #262626; margin-bottom: 6px;'>%1</div>"
        "<div style='font-size: 12px; margin-bottom: 8px;'>%2</div>"
    ).arg(title.toHtmlEscaped(), summary.toHtmlEscaped());

    if (!details.isEmpty()) {
        html += QStringLiteral(
            "<div style='font-size: 11px; color: #4a4a4a; line-height: 1.35;'>%1</div>"
        ).arg(details.toHtmlEscaped());
    }
    if (!commandName.isEmpty()) {
        html += QStringLiteral(
            "<div style='font-size: 10px; color: #6e6e6e; margin-top: 6px;'>Polecenie: <b>%1</b></div>"
        ).arg(commandName.toHtmlEscaped());
    }
    html += QStringLiteral("</div>");
    return html;
}

void MainWindow::recordCommand(const QString& commandName) {
    if (commandName.isEmpty()) {
        return;
    }
    lastCommand_ = commandName;
    recentCommands_.removeAll(commandName);
    recentCommands_.prepend(commandName);
    while (recentCommands_.size() > 8) {
        recentCommands_.removeLast();
    }
    if (commandDock_) {
        commandDock_->triggerCommand(commandName);
    }
    onCommandSubmitted(commandName);
}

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
        connect(customizeAct, &QAction::triggered, this, [this]() {
            recordCommand(QStringLiteral("DOSTOSUJ"));
        });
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
            connect(dummyAct, &QAction::triggered, this, [this, name = entry.name]() {
                recordCommand(QStringLiteral("PASEK_") + name.toUpper());
            });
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

    auto* autoCadSub = menu->addMenu(QStringLiteral("AutoCAD"));
    populateAutoCadToolbarsSubmenu(autoCadSub);

    menu->addSeparator();

    auto* lockSub = menu->addMenu(QStringLiteral("Zablokuj położenie"));
    populateLockPositionSubmenu(lockSub, true);

    auto* customizeAct = menu->addAction(QStringLiteral("Dostosuj..."));
    connect(customizeAct, &QAction::triggered, this, [this]() {
        recordCommand(QStringLiteral("DOSTOSUJ"));
    });

    return menu;
}

void MainWindow::showHelpDropdownMenu() {
    // Dark Help dropdown menu under '? ▾' button (1:1 as in Screenshot 3)
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());

    auto addItem = [&](const QString& text, const QString& cmd) {
        auto* act = menu.addAction(text);
        connect(act, &QAction::triggered, this, [this, cmd]() {
            recordCommand(cmd);
        });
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
        connect(act, &QAction::triggered, this, [this, cmd]() {
            recordCommand(cmd);
        });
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

    const QStringList tabTitles{
        QStringLiteral("Model"),
        QStringLiteral("Układ1"),
        QStringLiteral("Układ2")
    };
    for (int i = 0; i < tabTitles.size(); ++i) {
        const bool isCurrent = (activeLayoutTabIndex_ == i);
        const QString prefix = isCurrent ? QStringLiteral("•  ") : QStringLiteral("    ");
        auto* act = menu.addAction(prefix + tabTitles[i]);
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
        connect(act, &QAction::triggered, this, [this, cmd]() {
            recordCommand(cmd);
        });
        return act;
    };

    addItem(QStringLiteral("&Powtórz %1").arg(lastCommand_), lastCommand_);

    auto* recentSub = menu.addMenu(QStringLiteral("&Ostatnie wprowadzenia"));
    for (const QString& recentCmd : recentCommands_) {
        auto* rAct = recentSub->addAction(recentCmd);
        connect(rAct, &QAction::triggered, this, [this, recentCmd]() {
            recordCommand(recentCmd);
        });
    }

    menu.addSeparator();
    addItem(QStringLiteral("W&ytnij"), QStringLiteral("WYTNIJ"), CadIconId::Cut, QKeySequence{QStringLiteral("Ctrl+X")});
    addItem(QStringLiteral("&Kopiuj"), QStringLiteral("KOPIUJSCHOWEK"), CadIconId::CopyClip, QKeySequence{QStringLiteral("Ctrl+C")});
    addItem(QStringLiteral("Kopiuj z punktem b&azowym"), QStringLiteral("KOPIUJBAZ"), CadIconId::CopyBase, QKeySequence{QStringLiteral("Ctrl+Shift+C")});
    addItem(QStringLiteral("&Wklej"), QStringLiteral("WKLEJ"), CadIconId::PasteClip, QKeySequence{QStringLiteral("Ctrl+V")});
    addItem(QStringLiteral("Wkl&ej jako blok"), QStringLiteral("WKLEJBLOK"), CadIconId::PasteBlock, QKeySequence{QStringLiteral("Ctrl+Shift+V")}, false);
    addItem(QStringLiteral("Wklej z o&ryginalnymi współrzędnymi"), QStringLiteral("WKLEJORYG"), std::nullopt, {}, false);

    menu.addSeparator();
    addItem(QStringLiteral("Co&faj Nowy fragment i zoom"), QStringLiteral("COFNIJ"), CadIconId::Undo);
    addItem(QStringLiteral("O&dtwórz"), QStringLiteral("PONÓW"), CadIconId::Redo, QKeySequence{QStringLiteral("Ctrl+Y")}, false);
    addItem(QStringLiteral("&Nowy fragment"), QStringLiteral("PAN"), CadIconId::Pan);
    addItem(QStringLiteral("Zoo&m"), QStringLiteral("ZOOM"), CadIconId::ZoomRealtime);
    addItem(QStringLiteral("&SteeringWheels"), QStringLiteral("NAVWHEEL"), CadIconId::SteeringWheels);

    menu.addSeparator();
    auto* rejSub = menu.addMenu(QStringLiteral("&Rejestrator operacji"));
    auto* recAct = rejSub->addAction(QStringLiteral("&Nagraj"));
    connect(recAct, &QAction::triggered, this, [this]() {
        recordCommand(QStringLiteral("REJOPER"));
    });

    menu.addSeparator();
    addItem(QStringLiteral("Szy&bki wybór..."), QStringLiteral("SZYBKIWYBÓR"), CadIconId::QuickSelect);
    addItem(QStringLiteral("&Kalkulator"), QStringLiteral(" SZYBKIKALK"), CadIconId::Calculator);
    addItem(QStringLiteral("&Znajdź..."), QStringLiteral("ZNAJDŹ"), CadIconId::FindText);
    addItem(QStringLiteral("&Opcje..."), QStringLiteral("OPCJE"), CadIconId::OptionsCheck);

    menu.exec(globalPos);
}

namespace {

void addDarkStatusMenuRow(
    QMenu* menu,
    const QString& textHtml,
    bool initialChecked,
    std::optional<CadIconId> iconId,
    bool reserveIconColumn,
    int rowHeight,
    int minWidth,
    std::function<void(QLabel* checkLabel)> onTrigger
) {
    auto* wa = new QWidgetAction{menu};
    auto* rowBtn = new QPushButton{menu};
    rowBtn->setCursor(Qt::PointingHandCursor);
    rowBtn->setFixedHeight(rowHeight);
    rowBtn->setMinimumWidth(minWidth);
    rowBtn->setStyleSheet(QStringLiteral(
        "QPushButton {"
        "  background-color: transparent;"
        "  border: none;"
        "  margin: 0px;"
        "  padding: 0px;"
        "  text-align: left;"
        "}"
        "QPushButton:hover {"
        "  background-color: #45688e;"
        "}"
    ));

    auto* layout = new QHBoxLayout{rowBtn};
    layout->setContentsMargins(6, 0, 12, 0);
    layout->setSpacing(3);

    auto* checkLbl = new QLabel{initialChecked ? QStringLiteral("✓") : QString{}, rowBtn};
    checkLbl->setFixedWidth(12);
    checkLbl->setAlignment(Qt::AlignCenter);
    checkLbl->setStyleSheet(QStringLiteral(
        "color: #d6dce5; font-size: 12px; font-weight: bold; background: transparent; border: none;"
    ));
    checkLbl->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    layout->addWidget(checkLbl);

    if (reserveIconColumn) {
        auto* iconLbl = new QLabel{rowBtn};
        iconLbl->setFixedSize(18, 18);
        iconLbl->setAlignment(Qt::AlignCenter);
        iconLbl->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
        if (iconId.has_value()) {
            iconLbl->setPixmap(CadIcons::icon(*iconId, 16).pixmap(16, 16));
        }
        iconLbl->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        layout->addWidget(iconLbl);
    }

    auto* textLbl = new QLabel{textHtml, rowBtn};
    textLbl->setTextFormat(Qt::RichText);
    textLbl->setStyleSheet(QStringLiteral(
        "color: #eef2f7; font-family: 'Segoe UI', sans-serif; font-size: 12px; background: transparent; border: none;"
    ));
    textLbl->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    layout->addWidget(textLbl, 1);

    QObject::connect(rowBtn, &QPushButton::clicked, menu, [checkLbl, cb = std::move(onTrigger)]() {
        if (cb) {
            cb(checkLbl);
        }
    });

    wa->setDefaultWidget(rowBtn);
    menu->addAction(wa);
}

void execPopupAboveButton(QMenu& menu, QWidget* anchor, bool alignRightEdge = false) {
    menu.adjustSize();
    const QSize hint = menu.sizeHint();
    if (!anchor) {
        menu.exec(QCursor::pos());
        return;
    }
    const QPoint topLeftGlobal = anchor->mapToGlobal(QPoint{0, 0});
    int x = topLeftGlobal.x();
    if (alignRightEdge) {
        x = topLeftGlobal.x() + anchor->width() - hint.width();
    }
    const int y = topLeftGlobal.y() - hint.height();
    menu.exec(QPoint{x, y});
}

} // namespace

void MainWindow::showSnapModeMenu(QWidget* anchor) {
    // Screenshot 2: Tryb skoku dropdown (Skok biegunowy / ✓ Skok siatki / Ustawienia lokalizacji...)
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());

    addDarkStatusMenuRow(
        &menu,
        QStringLiteral("Skok biegunowy"),
        polarSnapActive_,
        std::nullopt,
        false,
        26,
        195,
        [this, &menu](QLabel*) {
            polarSnapActive_ = true;
            menu.close();
            recordCommand(QStringLiteral("SNAPTYPE_POLAR"));
        }
    );
    addDarkStatusMenuRow(
        &menu,
        QStringLiteral("Skok siatki"),
        !polarSnapActive_,
        std::nullopt,
        false,
        26,
        195,
        [this, &menu](QLabel*) {
            polarSnapActive_ = false;
            menu.close();
            recordCommand(QStringLiteral("SNAPTYPE_GRID"));
        }
    );
    menu.addSeparator();
    addDarkStatusMenuRow(
        &menu,
        QStringLiteral("Ustawienia lokalizacji..."),
        false,
        std::nullopt,
        false,
        26,
        195,
        [this, &menu](QLabel*) {
            menu.close();
            recordCommand(QStringLiteral("USTRYS"));
        }
    );

    execPopupAboveButton(menu, anchor, false);
}

void MainWindow::showPolarTrackingMenu(QWidget* anchor) {
    // Screenshot 3: Śledzenie biegunowe dropdown (90, 180, 270, 360... through 5, 10, 15, 20... + Ustawienia śledzenia...)
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());

    struct PolarPreset {
        const char* lead;
        const char* rest;
    };
    constexpr PolarPreset kPresets[] = {
        {"90", ", 180, 270, 360..."},
        {"45", ", 90, 135, 180..."},
        {"30", ", 60, 90, 120..."},
        {"23", ", 45, 68, 90..."},
        {"18", ", 36, 54, 72..."},
        {"15", ", 30, 45, 60..."},
        {"10", ", 20, 30, 40..."},
        {"5", ", 10, 15, 20..."},
    };

    for (int i = 0; i < 8; ++i) {
        const QString html = QStringLiteral(
            "<span style='color:#ffffff; font-weight:600;'>%1</span>"
            "<span style='color:#b8c0cc;'>%2</span>"
        ).arg(QString::fromUtf8(kPresets[i].lead), QString::fromUtf8(kPresets[i].rest));

        addDarkStatusMenuRow(
            &menu,
            html,
            polarAnglePresetIndex_ == i,
            std::nullopt,
            false,
            26,
            195,
            [this, &menu, i, lead = QString::fromUtf8(kPresets[i].lead)](QLabel*) {
                polarAnglePresetIndex_ = i;
                if (canvasWidget_) {
                    canvasWidget_->setPolarStepDegrees(lead.toDouble());
                }
                menu.close();
                recordCommand(QStringLiteral("POLARANG_%1").arg(lead));
            }
        );
    }

    menu.addSeparator();
    addDarkStatusMenuRow(
        &menu,
        QStringLiteral("Ustawienia śledzenia..."),
        false,
        std::nullopt,
        false,
        26,
        195,
        [this, &menu](QLabel*) {
            menu.close();
            recordCommand(QStringLiteral("USTRYS"));
        }
    );

    execPopupAboveButton(menu, anchor, false);
}

void MainWindow::showIsoDraftMenu(QWidget* anchor) {
    // Screenshot 4: Kreślenie izometryczne dropdown (izopłaszczyzna, lewo / góra / prawo)
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());

    struct IsoItem {
        CadIconId icon;
        const char* label;
        const char* cmd;
    };
    constexpr IsoItem kIsoItems[] = {
        {CadIconId::StatusIsoplaneLeft, "izopłaszczyzna, lewo", "IZOPŁASZCZYZNA_LEWO"},
        {CadIconId::StatusIsoplaneTop, "izopłaszczyzna, góra", "IZOPŁASZCZYZNA_GÓRA"},
        {CadIconId::StatusIsoplaneRight, "izopłaszczyzna, prawo", "IZOPŁASZCZYZNA_PRAWO"},
    };

    for (int i = 0; i < 3; ++i) {
        addDarkStatusMenuRow(
            &menu,
            QString::fromUtf8(kIsoItems[i].label),
            isoplaneIndex_ == i,
            kIsoItems[i].icon,
            true,
            28,
            205,
            [this, &menu, i, iconId = kIsoItems[i].icon, cmd = QString::fromUtf8(kIsoItems[i].cmd)](QLabel*) {
                isoplaneIndex_ = i;
                if (statusIsoDraftBtn_) {
                    statusIsoDraftBtn_->setIcon(CadIcons::icon(iconId, 16));
                    statusIsoDraftBtn_->setChecked(true);
                }
                menu.close();
                recordCommand(cmd);
            }
        );
    }

    execPopupAboveButton(menu, anchor, false);
}

void MainWindow::showOsnapMenu(QWidget* anchor) {
    // Screenshot 5: Lokalizacja obiektu 2D (OSNAP) popup menu (14 modes with icons + Ustawienia lokalizacji względem obiektów...)
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());

    struct OsnapEntry {
        CadIconId icon;
        const char* label;
        bool* statePtr;
    };
    const OsnapEntry entries[] = {
        {CadIconId::OsnapEndpoint, "Punkt końcowy", &osnapEndpoint_},
        {CadIconId::OsnapMidpoint, "Punkt symetrii", &osnapMidpoint_},
        {CadIconId::OsnapCenter, "Środek", &osnapCenter_},
        {CadIconId::OsnapGeometricCenter, "Środek geometryczny", &osnapGeomCenter_},
        {CadIconId::OsnapNode, "Punkt", &osnapNode_},
        {CadIconId::OsnapQuadrant, "Kwadrant", &osnapQuadrant_},
        {CadIconId::OsnapIntersection, "Punkt przecięcia", &osnapIntersection_},
        {CadIconId::OsnapExtension, "Przedłużenie", &osnapExtension_},
        {CadIconId::OsnapInsertion, "Punkt wstawienia", &osnapInsertion_},
        {CadIconId::OsnapPerpendicular, "Prostopadle", &osnapPerpendicular_},
        {CadIconId::OsnapTangent, "Styczna", &osnapTangent_},
        {CadIconId::OsnapNearest, "Najbliższy punkt", &osnapNearest_},
        {CadIconId::OsnapApparentIntersection, "Pozorne przecięcie", &osnapApparentInt_},
        {CadIconId::OsnapParallel, "Równolegle", &osnapParallel_},
    };

    for (const auto& entry : entries) {
        bool* flagPtr = entry.statePtr;
        const QString labelStr = QString::fromUtf8(entry.label);
        addDarkStatusMenuRow(
            &menu,
            labelStr,
            *flagPtr,
            entry.icon,
            true,
            26,
            285,
            [this, flagPtr, labelStr](QLabel* checkLbl) {
                *flagPtr = !(*flagPtr);
                checkLbl->setText(*flagPtr ? QStringLiteral("✓") : QString{});
                if (canvasWidget_) {
                    auto s = canvasWidget_->snapSettings();
                    s.endpoint = osnapEndpoint_;
                    s.midpoint = osnapMidpoint_;
                    s.center = osnapCenter_;
                    s.geomCenter = osnapGeomCenter_;
                    s.quadrant = osnapQuadrant_;
                    s.intersection = osnapIntersection_;
                    s.perpendicular = osnapPerpendicular_;
                    s.tangent = osnapTangent_;
                    s.nearest = osnapNearest_;
                    canvasWidget_->setSnapSettings(s);
                }
                recordCommand(QStringLiteral("OSNAP_%1").arg(labelStr.toUpper()));
            }
        );
    }

    menu.addSeparator();
    addDarkStatusMenuRow(
        &menu,
        QStringLiteral("Ustawienia lokalizacji względem obiektów..."),
        false,
        std::nullopt,
        false,
        26,
        285,
        [this, &menu](QLabel*) {
            menu.close();
            recordCommand(QStringLiteral("USTRYS"));
        }
    );

    execPopupAboveButton(menu, anchor, false);
}

void MainWindow::showAnnoScaleMenu(QWidget* anchor) {
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());

    const QStringList scales{
        QStringLiteral("1:1"),
        QStringLiteral("1:2"),
        QStringLiteral("1:4"),
        QStringLiteral("1:5"),
        QStringLiteral("1:10"),
        QStringLiteral("1:20"),
        QStringLiteral("1:50"),
        QStringLiteral("1:100"),
        QStringLiteral("2:1"),
        QStringLiteral("5:1")
    };

    for (const QString& sc : scales) {
        addDarkStatusMenuRow(
            &menu,
            sc,
            currentAnnoScale_ == sc,
            std::nullopt,
            false,
            24,
            150,
            [this, &menu, sc](QLabel*) {
                currentAnnoScale_ = sc;
                if (statusAnnoScaleBtn_) {
                    statusAnnoScaleBtn_->setText(QStringLiteral("%1 ▾").arg(sc));
                }
                menu.close();
                recordCommand(QStringLiteral("CANNOSCALE_%1").arg(sc));
            }
        );
    }
    menu.addSeparator();
    addDarkStatusMenuRow(
        &menu,
        QStringLiteral("Niestandardowa..."),
        false,
        std::nullopt,
        false,
        24,
        150,
        [this, &menu](QLabel*) {
            menu.close();
            recordCommand(QStringLiteral("EDYTUJLISTĘSKAL"));
        }
    );

    execPopupAboveButton(menu, anchor, false);
}

void MainWindow::showStatusWorkspaceMenu(QWidget* anchor) {
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());

    const QStringList workspaces{
        QStringLiteral("Rysowanie i opis"),
        QStringLiteral("Elementy 3D"),
        QStringLiteral("Modelowanie 3D"),
        QStringLiteral("Klasyczny AutoCAD (acad.cuix)")
    };
    for (const QString& ws : workspaces) {
        addDarkStatusMenuRow(
            &menu,
            ws,
            ws.contains(QStringLiteral("acad.cuix")),
            std::nullopt,
            false,
            24,
            230,
            [this, &menu](QLabel*) {
                menu.close();
                recordCommand(QStringLiteral("OBSZARROBOCZY"));
            }
        );
    }
    menu.addSeparator();
    addDarkStatusMenuRow(
        &menu,
        QStringLiteral("Zapisz bieżący jako..."),
        false,
        std::nullopt,
        false,
        24,
        230,
        [this, &menu](QLabel*) {
            menu.close();
            recordCommand(QStringLiteral("ZAPISZOBSZAR"));
        }
    );
    addDarkStatusMenuRow(
        &menu,
        QStringLiteral("Ustawienia obszaru roboczego..."),
        false,
        std::nullopt,
        false,
        24,
        230,
        [this, &menu](QLabel*) {
            menu.close();
            recordCommand(QStringLiteral("USTOBSZARU"));
        }
    );
    addDarkStatusMenuRow(
        &menu,
        QStringLiteral("Dostosuj..."),
        false,
        std::nullopt,
        false,
        24,
        230,
        [this, &menu](QLabel*) {
            menu.close();
            recordCommand(QStringLiteral("CUI"));
        }
    );

    execPopupAboveButton(menu, anchor, true);
}

void MainWindow::showStatusCustomizeMenu(QWidget* anchor) {
    // Screenshot 1: Dostosowywanie paska stanu (☰ at far bottom-right, 29 items with separators)
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());

    auto addToggle = [&](const QString& label, bool* statePtr, QWidget* targetGroup = nullptr) {
        addDarkStatusMenuRow(
            &menu,
            label,
            *statePtr,
            std::nullopt,
            false,
            24,
            305,
            [statePtr, targetGroup](QLabel* checkLbl) {
                *statePtr = !(*statePtr);
                checkLbl->setText(*statePtr ? QStringLiteral("✓") : QString{});
                if (targetGroup) {
                    targetGroup->setVisible(*statePtr);
                }
            }
        );
    };

    addToggle(QStringLiteral("Współrzędne"), &sbShowCoords_, statusCoordsGroup_);
    menu.addSeparator();
    addToggle(QStringLiteral("Obszar modelu"), &sbShowModelSpace_, statusModelGroup_);
    menu.addSeparator();
    addToggle(QStringLiteral("Siatka"), &sbShowGrid_, statusGridGroup_);
    addToggle(QStringLiteral("Tryb skoku"), &sbShowSnap_, statusSnapGroup_);
    menu.addSeparator();
    addToggle(QStringLiteral("Tryb tworzenia wiązań"), &sbShowInferConstraints_);
    menu.addSeparator();
    addToggle(QStringLiteral("Wprowadzanie dynamiczne"), &sbShowDynamicInput_);
    menu.addSeparator();
    addToggle(QStringLiteral("Tryb orto"), &sbShowOrtho_, statusOrthoGroup_);
    addToggle(QStringLiteral("Śledzenie biegunowe"), &sbShowPolar_, statusPolarGroup_);
    addToggle(QStringLiteral("Kreślenie izometryczne"), &sbShowIsoDraft_, statusIsoGroup_);
    menu.addSeparator();
    addToggle(QStringLiteral("Śledzenie lokalizacji względem obiektu"), &sbShowOTrack_, statusOTrackGroup_);
    addToggle(QStringLiteral("Lokalizacja obiektu 2D"), &sbShowOSnap2D_, statusOSnapGroup_);
    menu.addSeparator();
    addToggle(QStringLiteral("Szerokość linii"), &sbShowLineweight_);
    menu.addSeparator();
    addToggle(QStringLiteral("Przezroczystość"), &sbShowTransparency_);
    menu.addSeparator();
    addToggle(QStringLiteral("Wybór cykliczny"), &sbShowSelectionCycling_);
    menu.addSeparator();
    addToggle(QStringLiteral("Lokalizacja obiektu 3D"), &sbShowOSnap3D_);
    menu.addSeparator();
    addToggle(QStringLiteral("Dynamiczny LUW"), &sbShowDynamicUcs_);
    addToggle(QStringLiteral("Filtrowanie wyboru"), &sbShowSelectionFiltering_);
    addToggle(QStringLiteral("Metauchwyt"), &sbShowGizmo_);
    menu.addSeparator();
    addToggle(QStringLiteral("Widoczność opisu"), &sbShowAnnoVis_, statusAnnoVisGroup_);
    addToggle(QStringLiteral("Skaluj automatycznie"), &sbShowAutoScale_, statusAutoScaleGroup_);
    addToggle(QStringLiteral("Skala opisu"), &sbShowAnnoScale_, statusAnnoScaleGroup_);
    menu.addSeparator();
    addToggle(QStringLiteral("Przełączanie pomiędzy obszarami roboczymi"), &sbShowWorkspaceSwitching_, statusWorkspaceGroup_);
    menu.addSeparator();
    addToggle(QStringLiteral("Monitor opisu"), &sbShowAnnoMonitor_, statusAnnoMonitorGroup_);
    menu.addSeparator();
    addToggle(QStringLiteral("Jednostki"), &sbShowUnits_);
    menu.addSeparator();
    addToggle(QStringLiteral("Szybkie właściwości"), &sbShowQuickProps_);
    menu.addSeparator();
    addToggle(QStringLiteral("Blokuj interfejs użytkownika"), &sbShowLockUi_);
    menu.addSeparator();
    addToggle(QStringLiteral("Izoluj obiekty"), &sbShowIsolateObjects_, statusIsolateGroup_);
    menu.addSeparator();
    addToggle(QStringLiteral("Wydajność grafiki"), &sbShowGraphicsPerf_);
    menu.addSeparator();
    addToggle(QStringLiteral("Wyczyść ekran"), &sbShowCleanScreen_, statusCleanScreenGroup_);

    execPopupAboveButton(menu, anchor, true);
}

void MainWindow::showApplicationMenu() {
    auto* popup = new QDialog{this, Qt::Popup | Qt::FramelessWindowHint};
    popup->setAttribute(Qt::WA_DeleteOnClose, true);
    popup->setFixedSize(620, 560);
    popup->setStyleSheet(QStringLiteral(
        "QDialog { background-color: #2f343d; border: 1px solid #555d6b; }"
        "QLabel { color: #e4e7ec; font-family: 'Segoe UI', sans-serif; }"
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
        "  background-color: #363c46;"
        "  color: #ffffff;"
        "  border: 1px solid #4ba3ff;"
        "  padding: 2px 8px;"
        "  font-size: 12px;"
        "}"
    ));
    topSearchRow->addWidget(searchEdit);
    mainLayout->addLayout(topSearchRow);

    auto* centerFrame = new QFrame{popup};
    centerFrame->setStyleSheet(QStringLiteral("QFrame { border: 1px solid #454c59; }"));
    auto* colsLayout = new QHBoxLayout{centerFrame};
    colsLayout->setContentsMargins(0, 0, 0, 0);
    colsLayout->setSpacing(0);

    auto* leftCol = new QWidget{centerFrame};
    leftCol->setFixedWidth(185);
    leftCol->setStyleSheet(QStringLiteral("background-color: #2b3038; border-right: 1px solid #454c59;"));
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
            "  background: transparent; color: #e4e7ec; border: none;"
            "  text-align: left; padding-left: 6px; font-size: 12px;"
            "}"
            "QToolButton:hover { background-color: #3d4654; color: #ffffff; }"
        ));
        connect(btn, &QToolButton::clicked, popup, [this, popup, cmd]() {
            popup->close();
            recordCommand(cmd);
        });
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
    sep1->setStyleSheet(QStringLiteral("color: #454c59;"));
    leftLayout->addWidget(sep1);

    addAppMenuRow(CadIconId::Publish, QStringLiteral("Opublikuj"), QStringLiteral("OPUBLIKUJ"), true);
    addAppMenuRow(CadIconId::PlotPrint, QStringLiteral("Drukuj"), QStringLiteral("DRUKUJ"), true);
    addAppMenuRow(CadIconId::DrawingProps, QStringLiteral("Narzędzia\n  rysunkowe"), QStringLiteral("NARZĘDZIARYS"), true);

    auto* sep2 = new QFrame{leftCol};
    sep2->setFrameShape(QFrame::HLine);
    sep2->setStyleSheet(QStringLiteral("color: #454c59;"));
    leftLayout->addWidget(sep2);

    addAppMenuRow(CadIconId::LayerDelete, QStringLiteral("Zamknij"), QStringLiteral("ZAMKNIJ"), true);
    leftLayout->addStretch();

    auto* rightCol = new QWidget{centerFrame};
    rightCol->setStyleSheet(QStringLiteral("background-color: #363c46; border: none;"));
    auto* rightLayout = new QVBoxLayout{rightCol};
    rightLayout->setContentsMargins(14, 12, 14, 12);
    rightLayout->setSpacing(8);

    auto* headerLabel = new QLabel{QStringLiteral("📄  Najnowsze dokumenty"), rightCol};
    headerLabel->setStyleSheet(QStringLiteral("font-size: 12px; font-weight: bold; color: #e4e7ec;"));
    rightLayout->addWidget(headerLabel);

    auto* subHeaderLabel = new QLabel{QStringLiteral("Według listy uporządkowanej ▾"), rightCol};
    subHeaderLabel->setStyleSheet(QStringLiteral("font-size: 11px; color: #b8c0cc; margin-bottom: 6px;"));
    rightLayout->addWidget(subHeaderLabel);

    const QStringList recentFiles{
        QStringLiteral("2D Practice Drawings.dwg"),
        QStringLiteral("AutoCAD_CWP.dwg"),
        QStringLiteral("Floor Plan Sample.dwg"),
        QStringLiteral("Data Extraction and Multileaders Sample.dwg"),
        QStringLiteral("Assembly Sample.dwg")
    };

    for (const QString& fileName : recentFiles) {
        auto* rowBtn = new QToolButton{rightCol};
        rowBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        rowBtn->setIcon(CadIcons::icon(CadIconId::DwgRef, 20));
        rowBtn->setIconSize(QSize{20, 20});
        rowBtn->setText(QStringLiteral("  %1").arg(fileName));
        rowBtn->setFixedHeight(28);
        rowBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        rowBtn->setStyleSheet(QStringLiteral(
            "QToolButton { background: transparent; color: #e4e7ec; border: none; text-align: left; font-size: 12px; }"
            "QToolButton:hover { background-color: #464e5c; color: #ffffff; }"
        ));
        connect(rowBtn, &QToolButton::clicked, popup, [this, popup, fileName]() {
            popup->close();
            if (commandDock_) {
                commandDock_->appendHistory(QStringLiteral("Polecenie: _OPEN %1").arg(fileName));
            }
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
        "  background-color: #3a404a; color: #e4e7ec; border: 1px solid #6c7482;"
        "  padding: 4px 12px; font-size: 12px;"
        "}"
        "QPushButton:hover { background-color: #48505e; border: 1px solid #8c96a8; }"
    );

    auto* optionsBtn = new QPushButton{QStringLiteral("Opcje"), popup};
    optionsBtn->setStyleSheet(bottomBtnStyle);
    connect(optionsBtn, &QPushButton::clicked, popup, [this, popup]() {
        popup->close();
        recordCommand(QStringLiteral("OPCJE"));
    });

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
        connect(btn, &QToolButton::clicked, this, [this, cmd]() {
            recordCommand(cmd);
        });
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
        connect(act, &QAction::triggered, this, [this, cmd]() {
            recordCommand(cmd);
        });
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
    addMenuItem(narzedziaRysMenu, QStringLiteral("&Usuń..."), QStringLiteral("USUŃ"));

    addMenuItem(menuPlik, QStringLiteral("&Wyślij..."), QStringLiteral("WYŚLIJ"));
    addMenuItem(menuPlik, QStringLiteral("Właściwoś&ci rysunku..."), QStringLiteral("WŁAŚCIWOŚCIRYS"), CadIconId::DrawingProps);
    menuPlik->addSeparator();
    addMenuItem(menuPlik, QStringLiteral("&1 2D Practice Drawings.dwg"), QStringLiteral("OTWÓRZ"));
    addMenuItem(menuPlik, QStringLiteral("&2 C:\\Users\\...\\AutoCAD_CWP.dwg"), QStringLiteral("OTWÓRZ"));
    addMenuItem(menuPlik, QStringLiteral("&3 Floor Plan Sample.dwg"), QStringLiteral("OTWÓRZ"));
    addMenuItem(menuPlik, QStringLiteral("&4 Data Extraction and Multileaders Sample.dwg"), QStringLiteral("OTWÓRZ"));
    addMenuItem(menuPlik, QStringLiteral("&5 Assembly Sample.dwg"), QStringLiteral("OTWÓRZ"));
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
    addMenuItem(menuEdycja, QStringLiteral("Wklej z o&ryginalnymi współrzędnymi"), QStringLiteral("WKLEJORYG"), std::nullopt, {}, false);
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
    addMenuItem(zoomSub, QStringLiteral("&Czas rzeczywisty"), QStringLiteral("ZOOM"), CadIconId::ZoomRealtime);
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
    addMenuItem(menuWstaw, QStringLiteral("Od&niesienie do pliku DWG..."), QStringLiteral("XDOŁĄCZ"), CadIconId::DwgRef);
    addMenuItem(menuWstaw, QStringLiteral("Podkładanie DW&F..."), QStringLiteral("DOŁĄCZDWF"), CadIconId::DwfUnderlay);
    addMenuItem(menuWstaw, QStringLiteral("Podkładanie D&GN..."), QStringLiteral("DOŁĄCZDGN"), CadIconId::DgnUnderlay);
    addMenuItem(menuWstaw, QStringLiteral("&Odniesienie do obrazu rastrowego..."), QStringLiteral("DOŁĄCZOBRAZ"), CadIconId::RasterImage);
    addMenuItem(menuWstaw, QStringLiteral("&Pole..."), QStringLiteral("POLE"), CadIconId::FieldText);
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
    addMenuItem(obrobkaWarstwySub, QStringLiteral("Izo&luj warstwę w bieżącej rzutni"), QStringLiteral("ZABLOKUJWRZUTNI"), CadIconId::LayerVpFreeze);
    addMenuItem(obrobkaWarstwySub, QStringLiteral("&Anuluj izolowanie warstwy"), QStringLiteral("ODIZOLUJWARSTWĘ"), CadIconId::LayerUnisolate);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, QStringLiteral("&Wyłączenie warstwy"), QStringLiteral("WYŁĄCZWARSTWĘ"), CadIconId::LayerOff);
    addMenuItem(obrobkaWarstwySub, QStringLiteral("Włą&cz wszystkie warstwy"), QStringLiteral("WŁĄCZWSZYSTKIE"), CadIconId::LayerOnAll);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, QStringLiteral("Za&blokowanie warstwy"), QStringLiteral("ZAMROŹWARSTWĘ"), CadIconId::LayerFreeze);
    addMenuItem(obrobkaWarstwySub, QStringLiteral("&Odblokuj wszystkie warstwy"), QStringLiteral("ROZMROŹWSZYSTKIE"), CadIconId::LayerThawAll);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, QStringLiteral("Za&mknięcie warstwy"), QStringLiteral("ZAMKNIJWARSTWĘ"), CadIconId::LayerLock);
    addMenuItem(obrobkaWarstwySub, QStringLiteral("Otwarci&e warstwy"), QStringLiteral("OTWÓRZWARSTWĘ"), CadIconId::LayerUnlock);
    obrobkaWarstwySub->addSeparator();
    addMenuItem(obrobkaWarstwySub, QStringLiteral("Scale&nie warstw"), QStringLiteral("SCALWARSTWY"), CadIconId::LayerMerge);
    addMenuItem(obrobkaWarstwySub, QStringLiteral("&Usunięcie warstwy"), QStringLiteral("USUŃWARSTWĘ"), CadIconId::LayerDelete);

    addMenuItem(menuFormat, QStringLiteral("&Kolor..."), QStringLiteral("KOLOR"), CadIconId::ColorWheel);
    addMenuItem(menuFormat, QStringLiteral("Ro&dzaj linii..."), QStringLiteral("RODZAJLINII"));
    addMenuItem(menuFormat, QStringLiteral("Szero&kość linii..."), QStringLiteral("SZERLINII"));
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
    addMenuItem(menuFormat, QStringLiteral("&Jednostki..."), QStringLiteral("JEDNOSTKI"), CadIconId::UnitsIcon);
    addMenuItem(menuFormat, QStringLiteral("&Grubość"), QStringLiteral("GRUBOŚĆ"), CadIconId::ThicknessIcon);
    addMenuItem(menuFormat, QStringLiteral("&Granice rysunku"), QStringLiteral("GRANICE"));
    menuFormat->addSeparator();
    addMenuItem(menuFormat, QStringLiteral("&Zmień nazwę..."), QStringLiteral("ZMIEŃNAZWĘ"), CadIconId::RenameIcon);

    // 6. Narzędzia
    auto* menuNarzedzia = mb->addMenu(QStringLiteral("&Narzędzia"));

    auto* obszaryRobSub = menuNarzedzia->addMenu(QStringLiteral("&Obszary robocze"));
    addMenuItem(obszaryRobSub, QStringLiteral("AutoCAD - wersja standardowa"), QStringLiteral("OBSZARROBOCZY"));
    addMenuItem(obszaryRobSub, QStringLiteral("Klasyczny AutoCAD (acad.cuix)"), QStringLiteral("OBSZARROBOCZY"));
    addMenuItem(obszaryRobSub, QStringLiteral("Rysowanie i opis"), QStringLiteral("OBSZARROBOCZY"));
    obszaryRobSub->addSeparator();
    addMenuItem(obszaryRobSub, QStringLiteral("&Ustawienia obszaru roboczego..."), QStringLiteral("USTOBSZARU"), CadIconId::WorkspaceGear);

    auto* paletySub = menuNarzedzia->addMenu(QStringLiteral("&Palety"));
    addMenuItem(paletySub, QStringLiteral("&Właściwości"), QStringLiteral("WŁAŚCIWOŚCI"), CadIconId::PropertiesPalette, QKeySequence{QStringLiteral("Ctrl+1")});
    addMenuItem(paletySub, QStringLiteral("W&arstwy"), QStringLiteral("WARSTWA"), CadIconId::LayerManager);
    addMenuItem(paletySub, QStringLiteral("Palety &narzędzi"), QStringLiteral("PALETYNARZ"), CadIconId::ToolPalettes, QKeySequence{QStringLiteral("Ctrl+3")});
    addMenuItem(paletySub, QStringLiteral("&DesignCenter"), QStringLiteral("ADCENTER"), CadIconId::DesignCenter, QKeySequence{QStringLiteral("Ctrl+2")});

    auto* paskiNarzSub = menuNarzedzia->addMenu(QStringLiteral("&Paski narzędzi"));
    auto* autocadToolbarsMenu = paskiNarzSub->addMenu(QStringLiteral("&AutoCAD"));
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
    addMenuItem(porzadekSub, QStringLiteral("Przesuń na &wierzch"), QStringLiteral("PORZĄDEKRYS"));
    addMenuItem(porzadekSub, QStringLiteral("Przesuń pod &spód"), QStringLiteral("PORZĄDEKRYS"));
    addMenuItem(porzadekSub, QStringLiteral("Przesuń &nad obiekt"), QStringLiteral("PORZĄDEKRYS"));
    addMenuItem(porzadekSub, QStringLiteral("Przesuń &pod obiekt"), QStringLiteral("PORZĄDEKRYS"));

    auto* zapytaniaSub = menuNarzedzia->addMenu(QStringLiteral("&Zapytania"));
    addMenuItem(zapytaniaSub, QStringLiteral("&Odległość"), QStringLiteral("ODLEGŁOŚĆ"));
    addMenuItem(zapytaniaSub, QStringLiteral("P&romień"), QStringLiteral("ZAPYTANIEPROMIEŃ"));
    addMenuItem(zapytaniaSub, QStringLiteral("&Kąt"), QStringLiteral("ZAPYTANIEKĄT"));
    addMenuItem(zapytaniaSub, QStringLiteral("&Pole"), QStringLiteral("POLEPOW"));
    addMenuItem(zapytaniaSub, QStringLiteral("&Współrzędne punktu"), QStringLiteral("ID"));
    addMenuItem(zapytaniaSub, QStringLiteral("&Lista"), QStringLiteral("LISTA"));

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
    addMenuItem(menuNarzedzia, QStringLiteral("Poka&z..."), QStringLiteral("SKRYPT"), CadIconId::ScriptRun);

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
    addMenuItem(elipsaSub, QStringLiteral("&Środek"), QStringLiteral("ELIPSA"), CadIconId::DrawEllipse);
    addMenuItem(elipsaSub, QStringLiteral("&Oś, koniec"), QStringLiteral("ELIPSA"));
    addMenuItem(elipsaSub, QStringLiteral("Ł&uk"), QStringLiteral("ŁUKELIPT"), CadIconId::DrawEllipseArc);

    auto* blokSub = menuRysuj->addMenu(QStringLiteral("&Blok"));
    addMenuItem(blokSub, QStringLiteral("&Utwórz..."), QStringLiteral("BLOK"), CadIconId::DrawMakeBlock);
    addMenuItem(blokSub, QStringLiteral("&Baza"), QStringLiteral("BAZA"));
    addMenuItem(blokSub, QStringLiteral("&Definiuj atrybuty..."), QStringLiteral("DEFATR"));

    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, QStringLiteral("&Tabela..."), QStringLiteral("TABELA"), CadIconId::DrawTable);

    auto* punktSub = menuRysuj->addMenu(QStringLiteral("Pu&nkt"));
    addMenuItem(punktSub, QStringLiteral("&Pojedynczy punkt"), QStringLiteral("PUNKT"), CadIconId::DrawPoint);
    addMenuItem(punktSub, QStringLiteral("&Wiele punktów"), QStringLiteral("PUNKT"), CadIconId::DrawPoint);
    addMenuItem(punktSub, QStringLiteral("Po&dziel"), QStringLiteral("PODZIEL"));
    addMenuItem(punktSub, QStringLiteral("&Zmierz"), QStringLiteral("ZMIERZ"));

    addMenuItem(menuRysuj, QStringLiteral("&Kreskuj..."), QStringLiteral("KRESKUJ"), CadIconId::DrawHatch);
    menuRysuj->addSeparator();
    addMenuItem(menuRysuj, QStringLiteral("Wypeł&nienie..."), QStringLiteral("GRADIENT"), CadIconId::DrawGradient);
    addMenuItem(menuRysuj, QStringLiteral("O&bwiednia..."), QStringLiteral("OBWIEDNIA"), CadIconId::DrawBoundary);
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
    addMenuItem(menuWymiar, QStringLiteral("&Liniowy"), QStringLiteral("WYMLIN"), CadIconId::DimLinear);
    addMenuItem(menuWymiar, QStringLiteral("&Normalny"), QStringLiteral("WYMNORM"), CadIconId::DimAligned);
    addMenuItem(menuWymiar, QStringLiteral("&Długość łuku"), QStringLiteral("WYMŁUK"), CadIconId::DimArcLength);
    addMenuItem(menuWymiar, QStringLiteral("&Współrzędne"), QStringLiteral("WYMWSP"), CadIconId::DimOrdinate);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, QStringLiteral("P&romień"), QStringLiteral("WYMPR"), CadIconId::DimRadius);
    addMenuItem(menuWymiar, QStringLiteral("&Ucięty"), QStringLiteral("WYMZŁAM"), CadIconId::DimJogged);
    addMenuItem(menuWymiar, QStringLiteral("Średni&ca"), QStringLiteral("WYMŚR"), CadIconId::DimDiameter);
    addMenuItem(menuWymiar, QStringLiteral("&Kątowy"), QStringLiteral("WYMKĄT"), CadIconId::DimAngular);
    menuWymiar->addSeparator();
    addMenuItem(menuWymiar, QStringLiteral("&Baza"), QStringLiteral("WYMBAZ"), CadIconId::DimBaseline);
    addMenuItem(menuWymiar, QStringLiteral("K&ontynuuj"), QStringLiteral("WYMKONT"), CadIconId::DimContinue);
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

    auto* edycjaBrylSub = menuZmiana->addMenu(QStringLiteral("Edycja &brył"));
    addMenuItem(edycjaBrylSub, QStringLiteral("&Suma"), QStringLiteral("SUMA"));
    addMenuItem(edycjaBrylSub, QStringLiteral("&Różnica"), QStringLiteral("RÓŻNICA"));
    addMenuItem(edycjaBrylSub, QStringLiteral("&Iloczyn"), QStringLiteral("ILOCZYN"));

    menuZmiana->addSeparator();
    addMenuItem(menuZmiana, QStringLiteral("&Zmień obszar"), QStringLiteral("ZMIEŃOBSZAR"), CadIconId::ChangeSpace);
    addMenuItem(menuZmiana, QStringLiteral("&Rozbij"), QStringLiteral("ROZBIJ"), CadIconId::ModExplode);

    // 10. Okno
    auto* menuOkno = mb->addMenu(QStringLiteral("&Okno"));
    addMenuItem(menuOkno, QStringLiteral("Za&mknij"), QStringLiteral("ZAMKNIJ"));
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

    auto* winGroup = new QActionGroup{menuOkno};
    auto* winDoc1 = menuOkno->addAction(QStringLiteral("&1 2D Practice Drawings.dwg"));
    winDoc1->setCheckable(true);
    winDoc1->setChecked(true);
    winGroup->addAction(winDoc1);
    connect(winDoc1, &QAction::triggered, this, [this]() { switchToDrawingTab(0); });

    auto* winDoc2 = menuOkno->addAction(QStringLiteral("&2 Początek"));
    winDoc2->setCheckable(true);
    winGroup->addAction(winDoc2);
    connect(winDoc2, &QAction::triggered, this, &MainWindow::switchToStartTab);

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
        "QToolButton { color: #cfd4dc; border: none; font-size: 11px; }"
        "QToolButton:hover { color: #ffffff; }"
    ));
    rightLayout->addWidget(searchCollapseBtn_);

    searchEdit_ = new QLineEdit{rightCorner};
    searchEdit_->setPlaceholderText(QStringLiteral("Wpisz słowo kluczowe lub frazę"));
    searchEdit_->setFixedWidth(185);
    searchEdit_->setFixedHeight(20);
    searchEdit_->setStyleSheet(QStringLiteral(
        "QLineEdit {"
        "  background-color: #464c58;"
        "  color: #e4e7ec;"
        "  border: 1px solid #58606e;"
        "  padding: 1px 6px;"
        "  font-style: italic;"
        "  font-size: 11px;"
        "}"
    ));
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
    connect(searchMagBtn, &QToolButton::clicked, this, [this]() {
        if (searchEdit_ && !searchEdit_->isVisible()) {
            searchEdit_->setVisible(true);
            searchCollapseBtn_->setText(QStringLiteral("▸"));
        }
        recordCommand(QStringLiteral("HELP"));
    });
    rightLayout->addWidget(searchMagBtn);

    auto* signInBtn = new QToolButton{rightCorner};
    signInBtn->setText(QStringLiteral("👤 Zarejestruj się ▾"));
    signInBtn->setFixedHeight(20);
    signInBtn->setToolTip(QStringLiteral("Zaloguj się do konta Autodesk"));
    signInBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; color: #dcdfe5; border: none; padding: 0 6px; font-size: 11px; }"
        "QToolButton:hover { color: #ffffff; background-color: #363c46; }"
    ));
    connect(signInBtn, &QToolButton::clicked, this, [this]() {
        recordCommand(QStringLiteral("ZALOGUJ"));
    });
    rightLayout->addWidget(signInBtn);

    auto* sepLine1 = new QFrame{rightCorner};
    sepLine1->setFrameShape(QFrame::VLine);
    sepLine1->setFixedHeight(14);
    sepLine1->setStyleSheet(QStringLiteral("color: #464c58; margin: 0 2px;"));
    rightLayout->addWidget(sepLine1);

    auto* appStoreBtn = new QToolButton{rightCorner};
    appStoreBtn->setText(QStringLiteral("🛒"));
    appStoreBtn->setFixedHeight(20);
    appStoreBtn->setToolTip(QStringLiteral("Sklep Autodesk App Store"));
    appStoreBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; color: #cfd4dc; border: none; padding: 0 4px; font-size: 11px; }"
        "QToolButton:hover { color: #ffffff; background-color: #363c46; }"
    ));
    connect(appStoreBtn, &QToolButton::clicked, this, [this]() {
        recordCommand(QStringLiteral("APPSTORE"));
    });
    rightLayout->addWidget(appStoreBtn);

    auto* sepLine = new QFrame{rightCorner};
    sepLine->setFrameShape(QFrame::VLine);
    sepLine->setFixedHeight(16);
    sepLine->setStyleSheet(QStringLiteral("color: #464c58; margin: 0 4px;"));
    rightLayout->addWidget(sepLine);

    helpDropdownButton_ = new QToolButton{rightCorner};
    helpDropdownButton_->setIcon(CadIcons::icon(CadIconId::HelpQuestion, 16));
    helpDropdownButton_->setIconSize(QSize{16, 16});
    helpDropdownButton_->setText(QStringLiteral("▾"));
    helpDropdownButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    helpDropdownButton_->setToolTip(formatRichToolTip(
        QStringLiteral("Pomoc"),
        QStringLiteral("Wyświetla menu pomocy oraz opcji diagnostycznych AutoCAD 2027"),
        QStringLiteral("Kliknij, aby otworzyć podręcznik, pobrać pomoc offline, pakiety językowe lub analizator wydajności."),
        QStringLiteral("HELP")
    ));
    connect(helpDropdownButton_, &QToolButton::clicked, this, &MainWindow::showHelpDropdownMenu);
    rightLayout->addWidget(helpDropdownButton_);

    mb->setCornerWidget(rightCorner, Qt::TopRightCorner);
}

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
        QStringLiteral("Nowy"),
        QStringLiteral("Tworzy nowy plik rysunku"),
        QStringLiteral("Tworzy pusty dokument 2D z domyślnymi ustawieniami jednostek oraz warstwą 0."),
        QStringLiteral("NOWY")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::OpenFile),
        QStringLiteral("Otwórz"),
        QStringLiteral("Otwiera istniejący plik rysunku"),
        QStringLiteral("Wczytuje plik rysunku z dysku w formacie natywnym JSON lub formacie wymiany DXF."),
        QStringLiteral("OTWÓRZ")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::SaveFile),
        QStringLiteral("Zapisz"),
        QStringLiteral("Zapisuje bieżący rysunek"),
        QStringLiteral("Zapisuje stan bieżącego dokumentu wraz z warstwami i encjami geometrycznymi."),
        QStringLiteral("ZAPISZ")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::PlotPrint),
        QStringLiteral("Drukuj"),
        QStringLiteral("Drukuje rysunek na ploterze, drukarce lub do pliku"),
        QStringLiteral("Pozwala skonfigurować arkusz, skalę wydruku oraz wyeksportować rysunek techniczny."),
        QStringLiteral("DRUKUJ")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::PrintPreview),
        QStringLiteral("Podgląd wydruku"),
        QStringLiteral("Wyświetla rysunek w postaci, w jakiej zostanie wydrukowany"),
        QStringLiteral("Umożliwia wizualne sprawdzenie grubości linii, skali i rozmieszczenia na arkuszu przed wydrukiem."),
        QStringLiteral("PODGLĄD")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::Publish),
        QStringLiteral("Opublikuj"),
        QStringLiteral("Publikuje rysunki do zestawu arkuszy lub pliku wielostronicowego"),
        QStringLiteral("Pozwala przygotować zestawienie dokumentacji technicznej do udostępnienia."),
        QStringLiteral("OPUBLIKUJ")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::Cut),
        QStringLiteral("Wytnij"),
        QStringLiteral("Usuwa wybrane obiekty z rysunku i przenosi je do schowka"),
        QStringLiteral("Wycięte elementy mogą zostać wklejone w innym miejscu rysunku lub w innym dokumencie."),
        QStringLiteral("WYTNIJ")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::CopyClip),
        QStringLiteral("Kopiuj"),
        QStringLiteral("Kopiuje wybrane obiekty do schowka"),
        QStringLiteral("Pozostawia oryginalne obiekty bez zmian i umieszcza ich kopię w schowku systemowym."),
        QStringLiteral("KOPIUJSCHOWEK")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::PasteClip),
        QStringLiteral("Wklej"),
        QStringLiteral("Wstawia obiekty ze schowka do bieżącego rysunku"),
        QStringLiteral("Pozwala wskazać punkt wstawienia dla skopiowanych wcześniej elementów geometrycznych."),
        QStringLiteral("WKLEJ")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::MatchProperties),
        QStringLiteral("Uzgodnij właściwości"),
        QStringLiteral("Stosuje właściwości wybranego obiektu do innych obiektów"),
        QStringLiteral("Kopiuje warstwę, kolor, rodzaj linii oraz grubość linii z obiektu źródłowego na obiekty docelowe."),
        QStringLiteral("UZGODNIJ")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::Undo),
        QStringLiteral("Cofnij"),
        QStringLiteral("Cofa ostatnią operację w dokumencie"),
        QStringLiteral("Wycofuje ostatnie polecenie ze stosu historii zmian (UndoStack)."),
        QStringLiteral("COFNIJ")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::Redo),
        QStringLiteral("Ponów"),
        QStringLiteral("Przywraca działanie ostatnio cofniętego polecenia"),
        QStringLiteral("Ponownie wykonuje operację cofniętą poleceniem COFNIJ."),
        QStringLiteral("PONÓW")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::Pan),
        QStringLiteral("Panoramowanie w czasie rzeczywistym"),
        QStringLiteral("Przesuwa widok w bieżącej rzutni bez zmiany powiększenia"),
        QStringLiteral("Przeciągnij kursor przy wciśniętym przycisku myszy (lub użyj środkowego przycisku myszy), aby przesunąć obszar roboczy."),
        QStringLiteral("PAN")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::ZoomRealtime),
        QStringLiteral("Zoom czasu rzeczywistego"),
        QStringLiteral("Zwiększa lub zmniejsza widoczny rozmiar obiektów w bieżącej rzutni"),
        QStringLiteral("Przesunięcie kursora w górę powiększa rysunek, a przesunięcie w dół pomniejsza widok."),
        QStringLiteral("ZOOM")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::ZoomWindow),
        QStringLiteral("Zoom okno"),
        QStringLiteral("Powiększa obszar określony przez prostokątne okno"),
        QStringLiteral("Wskaż dwa przeciwległe narożniki prostokąta, aby dopasować wskazany fragment rysunku do rozmiaru widoku."),
        QStringLiteral("ZOOMOKNO")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::ZoomPrevious),
        QStringLiteral("Zoom poprzedni"),
        QStringLiteral("Przywraca poprzedni widok rysunku"),
        QStringLiteral("Szybko cofa zmianę powiększenia lub przesunięcia widoku do poprzedniego stanu kamery."),
        QStringLiteral("ZOOMPOPRZ")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::PropertiesPalette),
        QStringLiteral("Właściwości"),
        QStringLiteral("Steruje właściwościami istniejących obiektów"),
        QStringLiteral("Otwiera lub zamyka paletę Właściwości prezentującą parametry geometryczne i wizualne zaznaczonych encji."),
        QStringLiteral("WŁAŚCIWOŚCI")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::DesignCenter),
        QStringLiteral("DesignCenter"),
        QStringLiteral("Zarządza zawartością taką jak bloki, warstwy i style zewnętrzne"),
        QStringLiteral("Pozwala przeglądać i kopiować definicje warstw oraz bloków pomiędzy otwartymi rysunkami."),
        QStringLiteral("ADCENTER")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::ToolPalettes),
        QStringLiteral("Okno palet narzędzi"),
        QStringLiteral("Otwiera lub zamyka okno Palety narzędzi"),
        QStringLiteral("Zapewnia szybki dostęp do często używanych narzędzi rysunkowych, wzorów kreskowania oraz bloków."),
        QStringLiteral("PALETYNARZ")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::HelpQuestion),
        QStringLiteral("Pomoc"),
        QStringLiteral("Wyświetla pomoc programu OpenCAD2D"),
        QStringLiteral("Otwiera podręcznik użytkownika z opisem narzędzi geometrycznych i linii poleceń."),
        QStringLiteral("HELP")
    );

    // 2. Pasek "Style"
    stylesToolbar_ = addToolBar(QStringLiteral("Style"));
    stylesToolbar_->setObjectName(QStringLiteral("StylesToolbar"));
    stylesToolbar_->setMovable(true);
    stylesToolbar_->setFloatable(true);
    stylesToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    stylesToolbar_->setIconSize(QSize{18, 18});
    configureToolbarContextMenu(stylesToolbar_);

    registerToolAction(
        stylesToolbar_, static_cast<int>(CadIconId::TextStyle),
        QStringLiteral("Styl tekstu"),
        QStringLiteral("Tworzy, modyfikuje lub określa style tekstu"),
        QStringLiteral("Definiuje czcionkę, wysokość, kąt pochylenia oraz orientację dla obiektów tekstowych w rysunku."),
        QStringLiteral("STYL")
    );
    textStyleCombo_ = new QComboBox{stylesToolbar_};
    textStyleCombo_->setFixedWidth(105);
    textStyleCombo_->addItems({QStringLiteral("Standard"), QStringLiteral("Opisowy")});
    textStyleCombo_->setToolTip(formatRichToolTip(
        QStringLiteral("Sterowanie stylem tekstu"),
        QStringLiteral("Ustawia bieżący styl dla nowo tworzonego tekstu"),
        QStringLiteral("Wybierz styl z listy, aby zmienić domyślny wygląd opisów tekstowych.")
    ));
    stylesToolbar_->addWidget(textStyleCombo_);

    stylesToolbar_->addSeparator();
    registerToolAction(
        stylesToolbar_, static_cast<int>(CadIconId::DimStyle),
        QStringLiteral("Styl wymiarowania"),
        QStringLiteral("Tworzy i modyfikuje style wymiarowania"),
        QStringLiteral("Zarządza wyglądem linii wymiarowych, grotów strzałek, tolerancji oraz jednostek wymiarowych (np. ISO-25)."),
        QStringLiteral("STYLWYM")
    );
    dimStyleCombo_ = new QComboBox{stylesToolbar_};
    dimStyleCombo_->setFixedWidth(105);
    dimStyleCombo_->addItems({QStringLiteral("ISO-25"), QStringLiteral("Standard"), QStringLiteral("Opisowy")});
    dimStyleCombo_->setToolTip(formatRichToolTip(
        QStringLiteral("Sterowanie stylem wymiarowania"),
        QStringLiteral("Określa bieżący styl dla nowych wymiarów technicznych"),
        QStringLiteral("Domyślny styl ISO-25 odpowiada normom rysunku technicznego metrycznego.")
    ));
    stylesToolbar_->addWidget(dimStyleCombo_);

    stylesToolbar_->addSeparator();
    registerToolAction(
        stylesToolbar_, static_cast<int>(CadIconId::TableStyle),
        QStringLiteral("Styl tabeli"),
        QStringLiteral("Tworzy, modyfikuje lub określa style tabel"),
        QStringLiteral("Pozwala zdefiniować obramowania komórek, wyrównanie oraz czcionki nagłówków i wierszy danych."),
        QStringLiteral("STYLTABELI")
    );
    tableStyleCombo_ = new QComboBox{stylesToolbar_};
    tableStyleCombo_->setFixedWidth(105);
    tableStyleCombo_->addItems({QStringLiteral("Standard")});
    stylesToolbar_->addWidget(tableStyleCombo_);

    stylesToolbar_->addSeparator();
    registerToolAction(
        stylesToolbar_, static_cast<int>(CadIconId::MLeaderStyle),
        QStringLiteral("Styl wielolinii odniesienia"),
        QStringLiteral("Tworzy i modyfikuje style dla wielolinii odniesienia"),
        QStringLiteral("Określa formatowanie linii odniesienia, grotów strzałek oraz bloków lub tekstów odnośników."),
        QStringLiteral("STYLWLODN")
    );
    mleaderStyleCombo_ = new QComboBox{stylesToolbar_};
    mleaderStyleCombo_->setFixedWidth(105);
    mleaderStyleCombo_->addItems({QStringLiteral("Standard")});
    stylesToolbar_->addWidget(mleaderStyleCombo_);
}

void MainWindow::setupTopToolbarsRow2() {
    // 3. Pasek "Obszary robocze"
    workspacesToolbar_ = addToolBar(QStringLiteral("Obszary robocze"));
    workspacesToolbar_->setObjectName(QStringLiteral("WorkspacesToolbar"));
    workspacesToolbar_->setMovable(true);
    workspacesToolbar_->setFloatable(true);
    workspacesToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    workspacesToolbar_->setIconSize(QSize{18, 18});
    configureToolbarContextMenu(workspacesToolbar_);

    workspaceCombo_ = new QComboBox{workspacesToolbar_};
    workspaceCombo_->setFixedWidth(155);
    workspaceCombo_->addItems({
        QStringLiteral("AutoCAD - we...standardowa"),
        QStringLiteral("Klasyczny AutoCAD (acad.cuix)"),
        QStringLiteral("Rysowanie i opis")
    });
    workspaceCombo_->setToolTip(formatRichToolTip(
        QStringLiteral("Przełączanie obszarów roboczych"),
        QStringLiteral("Zmienia układ pasków narzędzi, menu i palet dokowalnych"),
        QStringLiteral("Wybierz obszar roboczy dostosowany do rysunku klasycznego 2D (acad.cuix).")
    ));
    workspacesToolbar_->addWidget(workspaceCombo_);
    registerToolAction(
        workspacesToolbar_, static_cast<int>(CadIconId::WorkspaceGear),
        QStringLiteral("Ustawienia obszaru roboczego"),
        QStringLiteral("Konfiguruje zapisywanie i wyświetlanie obszarów roboczych"),
        QStringLiteral("Umożliwia zapisanie bieżącego rozmieszczenia zadokowanych pasków narzędzi jako własnego profilu."),
        QStringLiteral("OBSZARROBOCZY")
    );

    // 4. Pasek "Porządek rysowania"
    drawOrderToolbar_ = addToolBar(QStringLiteral("Porządek rysowania"));
    drawOrderToolbar_->setObjectName(QStringLiteral("DrawOrderToolbar"));
    drawOrderToolbar_->setMovable(true);
    drawOrderToolbar_->setFloatable(true);
    drawOrderToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    drawOrderToolbar_->setIconSize(QSize{18, 18});
    configureToolbarContextMenu(drawOrderToolbar_);

    registerToolAction(
        drawOrderToolbar_, static_cast<int>(CadIconId::LayerMakeCurrent),
        QStringLiteral("Przesuń na wierzch"),
        QStringLiteral("Zmienia porządek rysowania obiektów, przesuwając wybrane elementy na pierwszy plan"),
        QStringLiteral("Wybrane obiekty będą wyświetlane i drukowane przed pozostałymi nakładającymi się obiektami."),
        QStringLiteral("PORZĄDEKRYS")
    );

    // 5. Pasek "Warstwy"
    layersToolbar_ = addToolBar(QStringLiteral("Warstwy"));
    layersToolbar_->setObjectName(QStringLiteral("LayersToolbar"));
    layersToolbar_->setMovable(true);
    layersToolbar_->setFloatable(true);
    layersToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    layersToolbar_->setIconSize(QSize{18, 18});
    configureToolbarContextMenu(layersToolbar_);

    registerToolAction(
        layersToolbar_, static_cast<int>(CadIconId::LayerManager),
        QStringLiteral("Właściwości warstwy"),
        QStringLiteral("Zarządza warstwami i właściwościami warstw"),
        QStringLiteral("Otwiera Menedżera właściwości warstw umożliwiającego dodawanie warstw, zmianę koloru, widoczności oraz blokady."),
        QStringLiteral("WARSTWA")
    );

    layerCombo_ = new QComboBox{layersToolbar_};
    layerCombo_->setFixedWidth(220);
    layerCombo_->setIconSize(QSize{56, 16});
    layerCombo_->addItem(CadIcons::layerRowIcon(true, false, false, Qt::white), QStringLiteral("0"));
    layerCombo_->addItem(CadIcons::layerRowIcon(true, false, false, QColor{0x00, 0xd8, 0xff}), QStringLiteral("Wymiary"));
    layerCombo_->addItem(CadIcons::layerRowIcon(true, false, false, QColor{0xff, 0x45, 0x45}), QStringLiteral("Osie"));
    layerCombo_->addItem(CadIcons::layerRowIcon(true, false, true, QColor{0x90, 0x98, 0xa6}), QStringLiteral("Pomocnicze"));
    layerCombo_->setToolTip(formatRichToolTip(
        QStringLiteral("Sterowanie warstwami"),
        QStringLiteral("Ustawia bieżącą warstwę rysunku i prezentuje jej stan"),
        QStringLiteral("Wszystkie nowo rysowane obiekty są umieszczane na bieżącej warstwie. Ikony pokazują stan: Włączona (żarówka), Zamrożona (słońce), Zablokowana (kłódka) oraz Kolor.")
    ));
    connect(
        layerCombo_,
        &QComboBox::currentIndexChanged,
        this,
        [this](int idx) {
            if (idx >= 0) {
                const core::model::LayerId layerId{static_cast<std::uint64_t>(idx + 1)};
                document_.setActiveLayerId(layerId);
                if (canvasWidget_) {
                    canvasWidget_->applyLayerToSelection(layerId);
                }
            }
        }
    );
    layersToolbar_->addWidget(layerCombo_);

    registerToolAction(
        layersToolbar_, static_cast<int>(CadIconId::LayerMakeCurrent),
        QStringLiteral("Ustaw warstwę obiektu jako bieżącą"),
        QStringLiteral("Zmienia bieżącą warstwę na warstwę wybranego obiektu"),
        QStringLiteral("Wskaż dowolny obiekt na rysunku, aby jego warstwa stała się aktywną warstwą dla kolejnych rysowanych elementów."),
        QStringLiteral("WARSTWABIEŻ")
    );
    registerToolAction(
        layersToolbar_, static_cast<int>(CadIconId::LayerPrevious),
        QStringLiteral("Poprzednia warstwa"),
        QStringLiteral("Cofa ostatnią zmianę lub zestaw zmian wprowadzonych w ustawieniach warstw"),
        QStringLiteral("Przywraca poprzedni stan widoczności, kolorów i blokad warstw bez cofania zmian w geometrii rysunku."),
        QStringLiteral("WARSTWAPOPRZ")
    );

    // 6. Pasek "Właściwości"
    propertiesToolbar_ = addToolBar(QStringLiteral("Właściwości"));
    propertiesToolbar_->setObjectName(QStringLiteral("PropertiesToolbar"));
    propertiesToolbar_->setMovable(true);
    propertiesToolbar_->setFloatable(true);
    propertiesToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    propertiesToolbar_->setIconSize(QSize{16, 16});
    configureToolbarContextMenu(propertiesToolbar_);

    colorCombo_ = new QComboBox{propertiesToolbar_};
    colorCombo_->setFixedWidth(130);
    colorCombo_->setIconSize(QSize{14, 14});
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::white), QStringLiteral("JakWarstwa"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::lightGray), QStringLiteral("JakBlok"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::red), QStringLiteral("1 Czerwony"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::yellow), QStringLiteral("2 Żółty"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::green), QStringLiteral("3 Zielony"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::cyan), QStringLiteral("4 Cyjan"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::blue), QStringLiteral("5 Niebieski"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::magenta), QStringLiteral("6 Magenta"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::white), QStringLiteral("7 Biały"));
    colorCombo_->setToolTip(formatRichToolTip(
        QStringLiteral("Sterowanie kolorem"),
        QStringLiteral("Ustawia kolor dla nowych lub wybranych obiektów"),
        QStringLiteral("Opcja JakWarstwa powoduje, że obiekty dziedziczą kolor przypisany do warstwy, na której się znajdują.")
    ));
    connect(
        colorCombo_,
        &QComboBox::currentIndexChanged,
        this,
        [this](int idx) {
            using opencad2d::core::model::ColorRgb;
            ColorRgb chosen = ColorRgb::fromByLayer();
            switch (idx) {
                case 0:
                case 1:
                    chosen = ColorRgb::fromByLayer();
                    break;
                case 2:
                    chosen = ColorRgb{255, 70, 70, false};
                    break;
                case 3:
                    chosen = ColorRgb{255, 220, 50, false};
                    break;
                case 4:
                    chosen = ColorRgb{70, 225, 95, false};
                    break;
                case 5:
                    chosen = ColorRgb{0, 220, 255, false};
                    break;
                case 6:
                    chosen = ColorRgb{75, 145, 255, false};
                    break;
                case 7:
                    chosen = ColorRgb{235, 85, 235, false};
                    break;
                case 8:
                default:
                    chosen = ColorRgb{235, 240, 246, false};
                    break;
            }
            document_.setActiveColor(chosen);
            if (canvasWidget_) {
                canvasWidget_->applyColorToSelection(chosen);
            }
        }
    );
    propertiesToolbar_->addWidget(colorCombo_);

    propertiesToolbar_->addSeparator();
    linetypeCombo_ = new QComboBox{propertiesToolbar_};
    linetypeCombo_->setFixedWidth(145);
    linetypeCombo_->addItems({
        QStringLiteral("──────  JakWarstwa"),
        QStringLiteral("──────  JakBlok"),
        QStringLiteral("──────  Continuous"),
        QStringLiteral("- - - -  DASHED"),
        QStringLiteral("─ · ─ ·  CENTER")
    });
    linetypeCombo_->setToolTip(formatRichToolTip(
        QStringLiteral("Sterowanie rodzajem linii"),
        QStringLiteral("Określa wzór linii (ciągła, kreskowa, osiowa) dla obiektów"),
        QStringLiteral("Domyślne ustawienie JakWarstwa pobiera rodzaj linii z definicji bieżącej warstwy.")
    ));
    propertiesToolbar_->addWidget(linetypeCombo_);

    propertiesToolbar_->addSeparator();
    lineweightCombo_ = new QComboBox{propertiesToolbar_};
    lineweightCombo_->setFixedWidth(135);
    lineweightCombo_->addItems({
        QStringLiteral("───  JakWarstwa"),
        QStringLiteral("───  JakBlok"),
        QStringLiteral("───  Domyślna"),
        QStringLiteral("───  0.18 mm"),
        QStringLiteral("━━━  0.35 mm"),
        QStringLiteral("███  0.50 mm")
    });
    lineweightCombo_->setToolTip(formatRichToolTip(
        QStringLiteral("Sterowanie szerokością linii"),
        QStringLiteral("Ustawia grubość linii na wydruku oraz na ekranie"),
        QStringLiteral("Wybierz grubość zgodną z normą ISO (np. 0.18 mm dla linii cienkich, 0.50 mm dla linii konturowych grubych).")
    ));
    propertiesToolbar_->addWidget(lineweightCombo_);

    propertiesToolbar_->addSeparator();
    plotStyleCombo_ = new QComboBox{propertiesToolbar_};
    plotStyleCombo_->setFixedWidth(105);
    plotStyleCombo_->addItem(QStringLiteral("JakKolor"));
    plotStyleCombo_->setEnabled(false);
    propertiesToolbar_->addWidget(plotStyleCombo_);
}

void MainWindow::setupLeftDrawToolbar() {
    drawToolbar_ = new QToolBar{QStringLiteral("Rysuj"), this};
    drawToolbar_->setObjectName(QStringLiteral("DrawToolbar"));
    drawToolbar_->setMovable(true);
    drawToolbar_->setFloatable(true);
    drawToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    drawToolbar_->setIconSize(QSize{20, 20});
    configureToolbarContextMenu(drawToolbar_);
    addToolBar(Qt::LeftToolBarArea, drawToolbar_);

    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawLine),
        QStringLiteral("Linia"),
        QStringLiteral("Tworzy proste segmenty linii"),
        QStringLiteral("Za pomocą polecenia LINIA można utworzyć serię połączonych ze sobą segmentów linii. Każdy segment jest obiektem linii, który można osobno edytować."),
        QStringLiteral("LINIA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawXLine),
        QStringLiteral("Linia konstrukcyjna"),
        QStringLiteral("Tworzy linię prostą o nieskończonej długości"),
        QStringLiteral("Linie rozciągające się w nieskończoność, takie jak proste, mogą być używane jako linie konstrukcyjne i linie odniesienia oraz jako obwiednie tnące."),
        QStringLiteral("PROSTA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawPolyline),
        QStringLiteral("Polilinia"),
        QStringLiteral("Tworzy polilinię 2D złożoną z połączonych segmentów liniowych i łukowych"),
        QStringLiteral("Polilinia 2D jest pojedynczym obiektem płaskim zawierającym sekwencję wierzchołków ze współczynnikiem wybrzuszenia (bulge), traktowanym jako jedna całość podczas edycji."),
        QStringLiteral("PLINIA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawPolygon),
        QStringLiteral("Wielobok"),
        QStringLiteral("Tworzy zamkniętą polilinię równoboczną"),
        QStringLiteral("Pozwala narysować wielokąt foremny (od 3 do 1024 boków) wpisany w okrąg, opisany na okręgu lub na podstawie długości krawędzi."),
        QStringLiteral("WIELOBOK")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawRectangle),
        QStringLiteral("Prostokąt"),
        QStringLiteral("Tworzy prostokątną polilinię"),
        QStringLiteral("Tworzy zamkniętą polilinię o 4 wierzchołkach na podstawie dwóch przeciwległych narożników przekątnej lub podanych wymiarów szerokości i wysokości."),
        QStringLiteral("PROSTOKĄT")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawArc),
        QStringLiteral("Łuk"),
        QStringLiteral("Tworzy łuk kołowy"),
        QStringLiteral("Rysuje łuk przeciwnie do ruchu wskazówek zegara na podstawie trzech punktów lub kombinacji środka, promienia, kąta początkowego i końcowego."),
        QStringLiteral("ŁUK")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawCircle),
        QStringLiteral("Okrąg"),
        QStringLiteral("Tworzy okrąg"),
        QStringLiteral("Tworzy okrąg na podstawie punktu środkowego i promienia, średnicy bądź punktów leżących na obwodzie (2P, 3P)."),
        QStringLiteral("OKRĄG")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawRevCloud),
        QStringLiteral("Chmurka wersji"),
        QStringLiteral("Tworzy chmurkę rewizji złożoną z połączonych łuków"),
        QStringLiteral("Służy do oznaczania na rysunku technicznym obszarów, które zostały zmienione lub wymagają weryfikacji projektowej."),
        QStringLiteral("CHMURKA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawSpline),
        QStringLiteral("Splajn"),
        QStringLiteral("Tworzy gładką krzywą przechodzącą przez określone punkty lub w ich pobliżu"),
        QStringLiteral("Tworzy niejednorodną wymierną krzywą B-sklejaną (NURBS) przydatną do rysowania swobodnych profili i izolinii."),
        QStringLiteral("SPLAJN")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawEllipse),
        QStringLiteral("Elipsa"),
        QStringLiteral("Tworzy elipsę za pomocą określonego środka oraz końców półosi"),
        QStringLiteral("Pierwsze dwa punkty definiują położenie i długość pierwszej osi, a trzeci punkt określa odległość od środka do końca drugiej osi."),
        QStringLiteral("ELIPSA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawEllipseArc),
        QStringLiteral("Łuk eliptyczny"),
        QStringLiteral("Tworzy łuk będący wycinkiem elipsy"),
        QStringLiteral("Po zdefiniowaniu osi głównych elipsy pozwala wskazać kąt początkowy i końcowy wycinka eliptycznego."),
        QStringLiteral("ŁUKELIPT")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawInsertBlock),
        QStringLiteral("Wstaw blok"),
        QStringLiteral("Wstawia blok lub inny rysunek do bieżącego rysunku"),
        QStringLiteral("Pozwala wybrać zdefiniowany blok symbolu, określić punkt wstawienia, skalę X/Y oraz kąt obrotu."),
        QStringLiteral("WSTAW")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawMakeBlock),
        QStringLiteral("Utwórz blok"),
        QStringLiteral("Tworzy definicję bloku z wybranych obiektów"),
        QStringLiteral("Grupuje wskazane obiekty geometryczne pod wspólną nazwą i punktem bazowym do wielokrotnego użycia w rysunku."),
        QStringLiteral("BLOK")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawPoint),
        QStringLiteral("Punkt"),
        QStringLiteral("Tworzy obiekt punktowy"),
        QStringLiteral("Obiekty punktowe mogą służyć jako węzły konstrukcyjne i punkty odniesienia, do których można przyciągać kursor w trybie OSNAP."),
        QStringLiteral("PUNKT")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawHatch),
        QStringLiteral("Kreskowanie"),
        QStringLiteral("Wypełnia zamknięty obszar lub wybrane obiekty wzorem kreskowania"),
        QStringLiteral("Stosowane na przekrojach technicznych do oznaczenia rodzaju materiału za pomocą znormalizowanego wzoru linii."),
        QStringLiteral("KRESKUJ")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawGradient),
        QStringLiteral("Gradient"),
        QStringLiteral("Wypełnia zamknięty obszar płynnym przejściem tonalnym"),
        QStringLiteral("Tworzy jedno- lub dwukolorowe wypełnienie gradientowe wewnątrz wskazanej obwiedni."),
        QStringLiteral("GRADIENT")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawRegion),
        QStringLiteral("Region"),
        QStringLiteral("Przekształca obiekty otaczające obszar w obiekt regionu 2D"),
        QStringLiteral("Regiony są płaskimi obszarami zamkniętymi utworzonymi z pętli linii, polilinii, okręgów i łuków."),
        QStringLiteral("REGION")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawTable),
        QStringLiteral("Tabela"),
        QStringLiteral("Tworzy pusty obiekt tabeli na rysunku"),
        QStringLiteral("Służy do tworzenia tabliczek rysunkowych, wykazów części oraz zestawień materiałowych w układzie wierszy i kolumn."),
        QStringLiteral("TABELA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawMText),
        QStringLiteral("Tekst wielowierszowy"),
        QStringLiteral("Tworzy obiekt tekstu wielowierszowego (akapity tekstu)"),
        QStringLiteral("Pozwala określić prostokątną ramkę tekstową i wprowadzić sformatowane opisy techniczne oraz uwagi na rysunku."),
        QStringLiteral("WTEKST")
    );
}

void MainWindow::setupRightModifyToolbar() {
    modifyToolbar_ = new QToolBar{QStringLiteral("Zmień"), this};
    modifyToolbar_->setObjectName(QStringLiteral("ModifyToolbar"));
    modifyToolbar_->setMovable(true);
    modifyToolbar_->setFloatable(true);
    modifyToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    modifyToolbar_->setIconSize(QSize{20, 20});
    configureToolbarContextMenu(modifyToolbar_);
    addToolBar(Qt::RightToolBarArea, modifyToolbar_);

    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModErase),
        QStringLiteral("Wymaż"),
        QStringLiteral("Usuwa obiekty z rysunku"),
        QStringLiteral("Usuwa zaznaczone encje z dokumentu. Operacja jest w pełni odwracalna za pomocą polecenia COFNIJ (Undo)."),
        QStringLiteral("WYMAŻ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModCopy),
        QStringLiteral("Kopiuj"),
        QStringLiteral("Kopiuje obiekty na określoną odległość w określonym kierunku"),
        QStringLiteral("Wskaż punkt bazowy oraz drugi punkt przemieszczenia, aby utworzyć jedną lub wiele kopii wybranych obiektów."),
        QStringLiteral("KOPIUJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModMirror),
        QStringLiteral("Lustro"),
        QStringLiteral("Tworzy lustrzaną kopię wybranych obiektów"),
        QStringLiteral("Wskaż dwa punkty definiujące oś symetrii. Możesz zachować lub usunąć oryginalne obiekty źródłowe."),
        QStringLiteral("LUSTRO")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModOffset),
        QStringLiteral("Odsuń"),
        QStringLiteral("Tworzy okręgi koncentryczne, linie równoległe i krzywe równoległe"),
        QStringLiteral("Odsunięcie obiektu tworzy nowy obiekt w zadanej odległości od oryginału lub przechodzący przez wskazany punkt."),
        QStringLiteral("ODSUŃ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModArray),
        QStringLiteral("Szyk"),
        QStringLiteral("Rozmieszcza wiele kopii obiektów we wzorze prostokątnym lub kołowym"),
        QStringLiteral("Pozwala szybko powielić elementy w równomiernej siatce kolumn i wierszy bądź wokół punktu środkowego."),
        QStringLiteral("SZYK")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModMove),
        QStringLiteral("Przesuń"),
        QStringLiteral("Przesuwa obiekty na określoną odległość w określonym kierunku"),
        QStringLiteral("Użyj współrzędnych, skoku siatki oraz trybu OSNAP, aby precyzyjnie przemieścić obiekty bez zmiany ich orientacji i wielkości."),
        QStringLiteral("PRZESUŃ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModRotate),
        QStringLiteral("Obróć"),
        QStringLiteral("Obraca obiekty wokół punktu bazowego"),
        QStringLiteral("Wybrane obiekty są obracane o bezwzględny lub względny kąt wokół wskazanego punktu obrotu."),
        QStringLiteral("OBRÓĆ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModScale),
        QStringLiteral("Skala"),
        QStringLiteral("Powiększa lub pomniejsza wybrane obiekty z zachowaniem ich proporcji"),
        QStringLiteral("Współczynnik skali większy od 1 powiększa obiekty, a wartość z przedziału od 0 do 1 powoduje ich pomniejszenie względem punktu bazowego."),
        QStringLiteral("SKALA")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModStretch),
        QStringLiteral("Rozciągnij"),
        QStringLiteral("Rozciąga obiekty przecięte oknem wyboru lub wielobokiem"),
        QStringLiteral("Wierzchołki znajdujące się wewnątrz okna przecinającego są przesuwane, natomiast punkty końcowe poza oknem pozostają nieruchome."),
        QStringLiteral("ROZCIĄGNIJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModTrim),
        QStringLiteral("Utnij"),
        QStringLiteral("Ucina obiekty do krawędzi tnących wyznaczonych przez inne obiekty"),
        QStringLiteral("Pozwala precyzyjnie przyciąć wystające fragmenty linii, łuków, okręgów oraz polilinii w punktach ich przecięcia."),
        QStringLiteral("UTNIJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModExtend),
        QStringLiteral("Wydłuż"),
        QStringLiteral("Wydłuża obiekty tak, aby stykały się z krawędziami innych obiektów"),
        QStringLiteral("Przedłuża wybrane linie lub łuki aż do przecięcia z wyznaczoną obwiednią graniczną."),
        QStringLiteral("WYDŁUŻ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModBreakAtPoint),
        QStringLiteral("Przerwij w punkcie"),
        QStringLiteral("Dzieli wybrany obiekt na dwa obiekty we wskazanym punkcie"),
        QStringLiteral("Rozdziela pojedynczą linię, łuk lub polilinię na dwie niezależne części bez pozostawiania szczeliny między nimi."),
        QStringLiteral("PRZERWIJPUNKT")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModBreak),
        QStringLiteral("Przerwij"),
        QStringLiteral("Przerywa wybrany obiekt między dwoma punktami"),
        QStringLiteral("Usuwa fragment obiektu pomiędzy dwoma wskazanymi punktami przerwania, dzieląc go na dwa osobne elementy."),
        QStringLiteral("PRZERWIJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModJoin),
        QStringLiteral("Połącz"),
        QStringLiteral("Łączy punkty końcowe obiektów liniowych i zakrzywionych w jeden obiekt"),
        QStringLiteral("Scala współliniowe odcinki, łuki o tym samym środku lub otwarte polilinie w pojedynczą encję."),
        QStringLiteral("POŁĄCZ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModChamfer),
        QStringLiteral("Fazuj"),
        QStringLiteral("Ścina narożniki dwóch nie-równoległych obiektów za pomocą odcinka skośnego"),
        QStringLiteral("Tworzy fazę o określonych odległościach ścięcia od narożnika lub na podstawie długości i kąta."),
        QStringLiteral("FAZUJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModFillet),
        QStringLiteral("Zaokrąglij"),
        QStringLiteral("Zaokrągla i łączy krawędzie dwóch obiektów łukiem o zadanym promieniu"),
        QStringLiteral("Automatycznie przycina lub wydłuża przecinające się linie bądź segmenty polilinii, wstawiając styczny łuk o promieniu R."),
        QStringLiteral("ZAOKRĄGLIJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModBlend),
        QStringLiteral("Zespol krzywe"),
        QStringLiteral("Tworzy splajn w przerwie między dwiema wybranymi liniami lub krzywymi"),
        QStringLiteral("Łączy końce dwóch otwartych krzywych gładkim przejściem stycznym lub o ciągłości krzywizny."),
        QStringLiteral("ZESPOL")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModExplode),
        QStringLiteral("Rozbij"),
        QStringLiteral("Dzieli obiekt złożony na jego obiekty składowe"),
        QStringLiteral("Rozbija obiekt złożony (np. polilinię, prostokąt lub blok) na pojedyncze odcinki linii i łuki do niezależnej edycji."),
        QStringLiteral("ROZBIJ")
    );
}

namespace {

QPixmap renderStartCardPreview(int cardIndex, int width, int height) {
    QPixmap pix{width, height};
    pix.fill(QColor{0x29, 0x2d, 0x33});

    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);

    // Top dark header strip of preview
    p.fillRect(0, 0, width, 26, QColor{0x1e, 0x22, 0x28});

    const QRectF previewRect{0.0, 26.0, static_cast<double>(width), 92.0};
    if (cardIndex == 0) {
        // Card 0: 2D Practice Drawings (dark background + white mechanical gears/circles on left)
        p.fillRect(previewRect, QColor{0x1c, 0x20, 0x26});
        p.setPen(QPen{QColor{0xe6, 0xeb, 0xf2}, 1.0});
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF{12.0, 62.0}, 8.0, 8.0);
        p.drawEllipse(QPointF{12.0, 62.0}, 4.0, 4.0);
        p.drawEllipse(QPointF{24.0, 56.0}, 5.5, 5.5);
        p.drawEllipse(QPointF{22.0, 70.0}, 6.0, 6.0);
        p.drawEllipse(QPointF{8.0, 77.0}, 5.0, 5.0);
        p.drawRect(QRectF{2.0, 48.0, 14.0, 8.0});
        p.drawPoint(QPointF{48.0, 69.0});
    } else if (cardIndex == 1) {
        // Card 1: AutoCAD_CWP (clean dark viewport)
        p.fillRect(previewRect, QColor{0x1c, 0x20, 0x26});
    } else if (cardIndex == 2) {
        // Card 2: Floor Plan Sample (white background + colorful architectural rooms on top-right)
        p.fillRect(previewRect, Qt::white);
        p.setPen(QPen{QColor{0x00, 0xb8, 0xd4}, 1.1});
        p.drawRect(QRectF{64.0, 28.0, 38.0, 26.0});
        p.drawLine(QPointF{74.0, 28.0}, QPointF{74.0, 74.0});
        p.setPen(QPen{QColor{0xd5, 0x00, 0xf9}, 1.1});
        p.drawPolygon(QPolygonF{
            QPointF{50.0, 28.0}, QPointF{104.0, 28.0}, QPointF{104.0, 78.0}, QPointF{82.0, 78.0}, QPointF{50.0, 48.0}
        });
        p.setPen(QPen{QColor{0x00, 0xc8, 0x53}, 1.0});
        for (double y = 32.0; y <= 70.0; y += 6.0) {
            p.drawLine(QPointF{78.0, y}, QPointF{100.0, y});
        }
        p.setPen(QPen{QColor{0xff, 0xab, 0x00}, 1.1});
        p.drawRect(QRectF{58.0, 32.0, 16.0, 14.0});
    } else if (cardIndex == 3) {
        // Card 3: Data Extraction... (white sheet with gray frame + blue elevation blocks & tables)
        p.fillRect(previewRect, QColor{0x76, 0x7c, 0x85});
        p.fillRect(QRectF{8.0, 30.0, width - 16.0, 84.0}, Qt::white);
        p.setPen(QPen{QColor{0x22, 0x22, 0x22}, 1.0});
        p.drawRect(QRectF{12.0, 33.0, width - 24.0, 76.0});

        p.setPen(QPen{QColor{0x1e, 0x40, 0xff}, 1.0});
        // Multi-bay elevation schematic
        for (double x : {22.0, 52.0, 82.0}) {
            p.drawRect(QRectF{x, 42.0, 24.0, 22.0});
            p.drawRect(QRectF{x, 70.0, 24.0, 22.0});
            p.drawLine(QPointF{x + 6.0, 42.0}, QPointF{x + 6.0, 64.0});
            p.drawLine(QPointF{x + 18.0, 42.0}, QPointF{x + 18.0, 64.0});
        }
        p.setPen(QPen{QColor{0x00, 0xaa, 0x00}, 1.2});
        p.drawLine(QPointF{16.0, 66.0}, QPointF{112.0, 66.0});
        p.drawLine(QPointF{16.0, 94.0}, QPointF{112.0, 94.0});

        // Right-side data tables
        p.setPen(QPen{QColor{0x33, 0x33, 0x33}, 0.9});
        p.drawRect(QRectF{118.0, 38.0, 28.0, 32.0});
        p.drawRect(QRectF{118.0, 74.0, 28.0, 30.0});
    } else {
        // Card 4: Assembly Sample (white sheet with red border + green/red mechanical linkage + top-right table)
        p.fillRect(previewRect, QColor{0xd5, 0xd8, 0xde});
        p.fillRect(QRectF{4.0, 28.0, width - 8.0, 88.0}, Qt::white);
        p.setPen(QPen{QColor{0xcc, 0x22, 0x22}, 1.0});
        p.drawRect(QRectF{6.0, 30.0, width - 12.0, 84.0});

        // Top-right dark table block
        p.fillRect(QRectF{122.0, 32.0, 36.0, 24.0}, QColor{0x18, 0x18, 0x18});
        p.setPen(QPen{Qt::white, 0.8});
        for (double y = 36.0; y <= 52.0; y += 4.0) {
            p.drawLine(QPointF{124.0, y}, QPointF{155.0, y});
        }

        // Green & red mechanical assembly curves
        p.setPen(QPen{QColor{0x00, 0xb2, 0x00}, 1.3});
        p.drawEllipse(QPointF{38.0, 74.0}, 16.0, 14.0);
        p.drawEllipse(QPointF{78.0, 72.0}, 14.0, 12.0);
        p.drawLine(QPointF{18.0, 54.0}, QPointF{102.0, 76.0});
        p.drawLine(QPointF{24.0, 88.0}, QPointF{112.0, 64.0});

        p.setPen(QPen{QColor{0xd6, 0x22, 0x22}, 1.1});
        p.drawLine(QPointF{14.0, 48.0}, QPointF{85.0, 95.0});
        p.drawLine(QPointF{38.0, 40.0}, QPointF{95.0, 58.0});
        p.setPen(QPen{QColor{0x22, 0x22, 0x22}, 1.1});
        p.drawArc(QRectF{60.0, 46.0, 78.0, 56.0}, -30 * 16, 130 * 16);
    }

    // DWG file icon badge overlapping bottom-left of preview (x=12, y=106, 20x20)
    p.setPen(QPen{QColor{0x8a, 0x94, 0xa6}, 1.0});
    p.setBrush(QColor{0x2b, 0x6c, 0xb0});
    p.drawRect(QRectF{12.0, 107.0, 17.0, 19.0});
    p.setPen(Qt::NoPen);
    p.setBrush(QColor{0xe5, 0xa9, 0x3b});
    p.drawPolygon(QPolygonF{QPointF{12.0, 117.0}, QPointF{29.0, 122.0}, QPointF{29.0, 126.0}, QPointF{12.0, 126.0}});
    p.setPen(QPen{Qt::white, 1.1});
    p.drawLine(QPointF{15.0, 113.0}, QPointF{23.0, 113.0});
    p.drawLine(QPointF{18.0, 110.0}, QPointF{18.0, 117.0});

    // Diagonal pushpin icon at bottom-right (x=140, y=115)
    p.setPen(QPen{QColor{0x96, 0x9f, 0xad}, 1.3});
    p.drawLine(QPointF{142.0, 123.0}, QPointF{146.0, 119.0});
    p.setBrush(QColor{0x96, 0x9f, 0xad});
    p.drawPolygon(QPolygonF{
        QPointF{145.0, 116.0}, QPointF{151.0, 113.0}, QPointF{153.0, 115.0}, QPointF{148.0, 121.0}
    });

    return pix;
}

QIcon makeMonitorStorageIcon() {
    QPixmap pix{16, 16};
    pix.fill(Qt::transparent);
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen{QColor{0x9a, 0xa2, 0xb0}, 1.3});
    p.setBrush(QColor{0x9a, 0xa2, 0xb0});
    p.drawRoundedRect(QRectF{2.0, 2.5, 12.0, 8.0}, 1.0, 1.0);
    p.drawLine(QPointF{8.0, 11.0}, QPointF{8.0, 13.5});
    p.drawLine(QPointF{4.5, 13.5}, QPointF{11.5, 13.5});
    return QIcon{pix};
}

QIcon makeMegaphoneIcon() {
    QPixmap pix{18, 18};
    pix.fill(Qt::transparent);
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawPolygon(QPolygonF{
        QPointF{4.0, 8.0}, QPointF{12.5, 4.0}, QPointF{12.5, 14.0}, QPointF{4.0, 10.0}
    });
    p.drawRect(QRectF{5.0, 10.0, 2.2, 4.0});
    p.setPen(QPen{Qt::white, 1.3});
    p.drawLine(QPointF{14.0, 6.5}, QPointF{16.0, 5.5});
    p.drawLine(QPointF{14.2, 9.0}, QPointF{16.5, 9.0});
    p.drawLine(QPointF{14.0, 11.5}, QPointF{16.0, 12.5});
    return QIcon{pix};
}

QIcon makeListViewIcon() {
    QPixmap pix{16, 16};
    pix.fill(Qt::transparent);
    QPainter p{&pix};
    p.setPen(QPen{QColor{0xcf, 0xd5, 0xdf}, 1.4});
    for (int y : {4, 8, 12}) {
        p.drawPoint(3, y);
        p.drawLine(6, y, 13, y);
    }
    return QIcon{pix};
}

QIcon makeGridViewIcon() {
    QPixmap pix{16, 16};
    pix.fill(Qt::transparent);
    QPainter p{&pix};
    p.setPen(Qt::NoPen);
    p.setBrush(QColor{0xee, 0xf2, 0xf7});
    p.drawRect(3, 3, 4, 4);
    p.drawRect(9, 3, 4, 4);
    p.drawRect(3, 9, 4, 4);
    p.drawRect(9, 9, 4, 4);
    return QIcon{pix};
}

QIcon makeFunnelFilterIcon() {
    QPixmap pix{16, 16};
    pix.fill(Qt::transparent);
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor{0xae, 0xb6, 0xc4});
    p.drawPolygon(QPolygonF{
        QPointF{2.5, 3.5}, QPointF{13.5, 3.5}, QPointF{9.2, 8.5},
        QPointF{9.2, 13.0}, QPointF{6.8, 12.0}, QPointF{6.8, 8.5}
    });
    return QIcon{pix};
}

QIcon makeClearFunnelIcon() {
    QPixmap pix{18, 18};
    pix.fill(Qt::transparent);
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor{0x56, 0x94, 0xc8});
    p.drawPolygon(QPolygonF{
        QPointF{1.5, 3.0}, QPointF{13.5, 3.0}, QPointF{9.0, 8.5},
        QPointF{9.0, 14.0}, QPointF{6.2, 12.5}, QPointF{6.2, 8.5}
    });
    p.setPen(QPen{QColor{0x56, 0x94, 0xc8}, 1.5});
    p.drawLine(QPointF{11.5, 11.5}, QPointF{15.5, 15.5});
    p.drawLine(QPointF{15.5, 11.5}, QPointF{11.5, 15.5});
    return QIcon{pix};
}

QPixmap makeDwgSmallPixmap() {
    QPixmap pix{18, 18};
    pix.fill(Qt::transparent);
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen{QColor{0x8a, 0x94, 0xa6}, 1.0});
    p.setBrush(QColor{0x2b, 0x6c, 0xb0});
    p.drawRect(QRectF{2.0, 1.0, 14.0, 16.0});
    p.setPen(Qt::NoPen);
    p.setBrush(QColor{0xe5, 0xa9, 0x3b});
    p.drawPolygon(QPolygonF{
        QPointF{2.0, 9.5}, QPointF{16.0, 13.5}, QPointF{16.0, 17.0}, QPointF{2.0, 17.0}
    });
    p.setPen(QPen{Qt::white, 1.1});
    p.drawLine(QPointF{4.5, 6.0}, QPointF{11.5, 6.0});
    p.drawLine(QPointF{7.2, 3.5}, QPointF{7.2, 9.5});
    return pix;
}

QPixmap makeRadioIndicatorPixmap(bool selected) {
    QPixmap pix{18, 18};
    pix.fill(Qt::transparent);
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    if (selected) {
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF{9.0, 9.0}, 7.5, 7.5);
        p.setBrush(QColor{0x3e, 0x44, 0x4f});
        p.drawEllipse(QPointF{9.0, 9.0}, 3.2, 3.2);
    } else {
        p.setPen(QPen{QColor{0x8c, 0x95, 0xa4}, 1.2});
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF{9.0, 9.0}, 7.2, 7.2);
    }
    return pix;
}

QPixmap makeCheckboxIndicatorPixmap(bool checked) {
    QPixmap pix{18, 18};
    pix.fill(Qt::transparent);
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen{checked ? QColor{0x58, 0x93, 0xc9} : QColor{0x8c, 0x95, 0xa4}, 1.2});
    p.setBrush(checked ? QColor{0x3b, 0x51, 0x66} : Qt::NoBrush);
    p.drawRect(QRectF{2.0, 2.0, 14.0, 14.0});
    if (checked) {
        p.setPen(QPen{Qt::white, 1.8});
        p.drawLine(QPointF{4.8, 9.2}, QPointF{7.8, 12.2});
        p.drawLine(QPointF{7.8, 12.2}, QPointF{13.2, 5.5});
    }
    return pix;
}

QPixmap renderLayoutHoverThumbnail(bool isModel) {
    if (isModel) {
        QPixmap pix{182, 138};
        pix.fill(Qt::transparent);
        QPainter p{&pix};
        p.fillRect(QRect{0, 36, 182, 66}, QColor{0x1e, 0x23, 0x2a});
        return pix;
    }
    QPixmap pix{182, 138};
    pix.fill(Qt::white);
    QPainter p{&pix};
    p.setPen(QPen{QColor{0x8c, 0x92, 0x9c}, 1.0});
    p.drawRect(0, 0, 181, 137);

    // Outer dashed printable margin
    QPen dashPen{QColor{0x33, 0x33, 0x33}, 1.0, Qt::DashLine};
    p.setPen(dashPen);
    p.drawRect(12, 5, 157, 127);

    // Inner solid viewport frame
    p.setPen(QPen{QColor{0x22, 0x22, 0x22}, 1.0});
    p.drawRect(28, 17, 125, 102);
    return pix;
}

class HoverDetectToolButton final : public QToolButton {
public:
    explicit HoverDetectToolButton(QWidget* parent = nullptr)
        : QToolButton{parent} {}

    std::function<void()> onHoverEnter{};
    std::function<void()> onHoverLeave{};

protected:
    void enterEvent(QEnterEvent* event) override {
        if (onHoverEnter) {
            onHoverEnter();
        }
        QToolButton::enterEvent(event);
    }

    void leaveEvent(QEvent* event) override {
        if (onHoverLeave) {
            onHoverLeave();
        }
        QToolButton::leaveEvent(event);
    }
};

} // namespace

void MainWindow::showRecentFileContextMenu(
    QWidget* cardOrRow,
    int fileIndex,
    const QPoint& globalPos
) {
    // Screenshot 3: Right-click context menu on a recent drawing card/row in "Początek"
    const QString prevStyle = cardOrRow ? cardOrRow->styleSheet() : QString{};
    if (cardOrRow && cardOrRow->width() < 220) {
        cardOrRow->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: #292d33; border: 2px solid #4ba3e3; }"
        ));
    }

    QMenu menu{this};
    menu.setStyleSheet(QStringLiteral(R"(
        QMenu {
            background-color: #3e444f;
            color: #eef2f7;
            border: 1px solid #2b3038;
            padding: 6px 0px;
            font-family: 'Segoe UI', sans-serif;
            font-size: 12px;
        }
        QMenu::item {
            padding: 8px 28px 8px 18px;
            color: #eef2f7;
            background-color: transparent;
        }
        QMenu::item:selected {
            background-color: #4b5361;
            color: #ffffff;
        }
        QMenu::separator {
            height: 1px;
            background: #525967;
            margin: 6px 0px;
        }
    )"));

    auto* openAct = menu.addAction(QStringLiteral("Otwórz"));
    auto* openRoAct = menu.addAction(QStringLiteral("Otwórz tylko do odczytu"));
    menu.addSeparator();
    auto* insightsAct = menu.addAction(QStringLiteral("Wyświetl spostrzeżenia dotyczące aktywności"));
    menu.addSeparator();
    auto* removeAct = menu.addAction(QStringLiteral("Usuń z listy"));
    menu.addSeparator();
    auto* copyPathAct = menu.addAction(QStringLiteral("Kopiuj pełną ścieżkę"));
    auto* openLocAct = menu.addAction(QStringLiteral("Otwórz lokalizację pliku"));

    connect(openAct, &QAction::triggered, this, [this, fileIndex]() {
        switchToDrawingTab(fileIndex < docTabNames_.size() ? fileIndex : 0);
        recordCommand(QStringLiteral("OTWÓRZ"));
    });
    connect(openRoAct, &QAction::triggered, this, [this, fileIndex]() {
        switchToDrawingTab(fileIndex < docTabNames_.size() ? fileIndex : 0);
        recordCommand(QStringLiteral("OTWÓRZ_TYLKO_DO_ODCZYTU"));
    });
    connect(insightsAct, &QAction::triggered, this, [this]() {
        recordCommand(QStringLiteral("SPOSTRZEŻENIA_AKTYWNOŚCI"));
    });
    connect(removeAct, &QAction::triggered, this, [this]() {
        recordCommand(QStringLiteral("USUŃ_Z_LISTY"));
    });
    connect(copyPathAct, &QAction::triggered, this, [this]() {
        recordCommand(QStringLiteral("KOPIUJ_ŚCIEŻKĘ"));
    });
    connect(openLocAct, &QAction::triggered, this, [this]() {
        recordCommand(QStringLiteral("OTWÓRZ_LOKALIZACJĘ"));
    });

    menu.exec(globalPos);

    if (cardOrRow && !prevStyle.isEmpty()) {
        cardOrRow->setStyleSheet(prevStyle);
    }
}

void MainWindow::showStartFilterPopup(QWidget* funnelAnchor) {
    // Screenshot 4: Filter popup under funnel button [⏷] in "Początek"
    if (funnelAnchor) {
        funnelAnchor->setStyleSheet(QStringLiteral(
            "QToolButton { background-color: #3b5166; border: 1px solid #4ba3e3; border-radius: 2px; }"
        ));
    }

    auto* popup = new QDialog{this, Qt::Popup | Qt::FramelessWindowHint};
    popup->setAttribute(Qt::WA_DeleteOnClose, true);
    popup->setFixedWidth(262);
    popup->setStyleSheet(QStringLiteral(
        "QDialog { background-color: #3e444f; border: 1px solid #2b3038; }"
        "QLabel { font-family: 'Segoe UI', sans-serif; background: transparent; border: none; }"
    ));

    auto* vLayout = new QVBoxLayout{popup};
    vLayout->setContentsMargins(0, 0, 0, 0);
    vLayout->setSpacing(0);

    auto* headerLbl = new QLabel{QStringLiteral("FILTRUJ"), popup};
    headerLbl->setStyleSheet(QStringLiteral(
        "color: #9da6b5; font-size: 12px; font-weight: bold; padding: 14px 18px 12px 18px;"
    ));
    vLayout->addWidget(headerLbl);

    auto makeSep = [&]() {
        auto* sep = new QFrame{popup};
        sep->setFrameShape(QFrame::HLine);
        sep->setStyleSheet(QStringLiteral("background-color: #4f5664; border: none; max-height: 1px;"));
        vLayout->addWidget(sep);
    };
    makeSep();

    auto* modHeader = new QLabel{QStringLiteral("DATA MODYFIKACJI"), popup};
    modHeader->setStyleSheet(QStringLiteral(
        "color: #9da6b5; font-size: 10px; font-weight: bold; padding: 12px 18px 8px 18px;"
    ));
    vLayout->addWidget(modHeader);

    const QStringList dateOptions{
        QStringLiteral("Wszystkie"),
        QStringLiteral("Dzisiaj"),
        QStringLiteral("Ostatnie 7 dni"),
        QStringLiteral("Ostatnie 30 dni"),
        QStringLiteral("Ostatnie 90 dni")
    };

    auto radioLabels = std::make_shared<std::vector<QLabel*>>();
    auto updateRadios = [this, radioLabels]() {
        for (std::size_t idx = 0; idx < radioLabels->size(); ++idx) {
            (*radioLabels)[idx]->setPixmap(
                makeRadioIndicatorPixmap(static_cast<int>(idx) == startFilterDateIndex_)
            );
        }
    };

    for (int i = 0; i < dateOptions.size(); ++i) {
        auto* rowBtn = new QPushButton{popup};
        rowBtn->setFixedHeight(34);
        rowBtn->setCursor(Qt::PointingHandCursor);
        rowBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background: transparent; border: none; }"
            "QPushButton:hover { background-color: #484f5c; }"
        ));
        auto* rl = new QHBoxLayout{rowBtn};
        rl->setContentsMargins(18, 0, 18, 0);
        auto* txt = new QLabel{dateOptions[i], rowBtn};
        txt->setStyleSheet(QStringLiteral("color: #eef2f7; font-size: 12px;"));
        txt->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        auto* ind = new QLabel{rowBtn};
        ind->setFixedSize(18, 18);
        ind->setPixmap(makeRadioIndicatorPixmap(startFilterDateIndex_ == i));
        ind->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        radioLabels->push_back(ind);

        rl->addWidget(txt);
        rl->addStretch();
        rl->addWidget(ind);

        connect(rowBtn, &QPushButton::clicked, popup, [this, i, updateRadios]() {
            startFilterDateIndex_ = i;
            updateRadios();
        });
        vLayout->addWidget(rowBtn);
    }

    vLayout->addSpacing(8);
    makeSep();

    auto* typeHeader = new QLabel{QStringLiteral("TYP PLIKU"), popup};
    typeHeader->setStyleSheet(QStringLiteral(
        "color: #9da6b5; font-size: 10px; font-weight: bold; padding: 12px 18px 8px 18px;"
    ));
    vLayout->addWidget(typeHeader);

    auto* dwgRowBtn = new QPushButton{popup};
    dwgRowBtn->setFixedHeight(36);
    dwgRowBtn->setCursor(Qt::PointingHandCursor);
    dwgRowBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background: transparent; border: none; }"
        "QPushButton:hover { background-color: #484f5c; }"
    ));
    auto* dwgLayout = new QHBoxLayout{dwgRowBtn};
    dwgLayout->setContentsMargins(18, 0, 18, 0);
    dwgLayout->setSpacing(10);

    auto* dwgIconLbl = new QLabel{dwgRowBtn};
    dwgIconLbl->setPixmap(makeDwgSmallPixmap());
    dwgIconLbl->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    auto* dwgTxtLbl = new QLabel{QStringLiteral("Autodesk DWG"), dwgRowBtn};
    dwgTxtLbl->setStyleSheet(QStringLiteral("color: #eef2f7; font-size: 12px;"));
    dwgTxtLbl->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    auto* dwgCheckLbl = new QLabel{dwgRowBtn};
    dwgCheckLbl->setFixedSize(18, 18);
    dwgCheckLbl->setPixmap(makeCheckboxIndicatorPixmap(startFilterDwgChecked_));
    dwgCheckLbl->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    dwgLayout->addWidget(dwgIconLbl);
    dwgLayout->addWidget(dwgTxtLbl);
    dwgLayout->addStretch();
    dwgLayout->addWidget(dwgCheckLbl);

    connect(dwgRowBtn, &QPushButton::clicked, popup, [this, dwgCheckLbl]() {
        startFilterDwgChecked_ = !startFilterDwgChecked_;
        dwgCheckLbl->setPixmap(makeCheckboxIndicatorPixmap(startFilterDwgChecked_));
    });
    vLayout->addWidget(dwgRowBtn);
    vLayout->addSpacing(8);
    makeSep();

    auto* clearBtn = new QPushButton{QStringLiteral("  Wyczyść filtry"), popup};
    clearBtn->setIcon(makeClearFunnelIcon());
    clearBtn->setIconSize(QSize{18, 18});
    clearBtn->setFixedHeight(44);
    clearBtn->setCursor(Qt::PointingHandCursor);
    clearBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background: transparent; color: #5694c8; border: none; font-size: 12px; }"
        "QPushButton:hover { background-color: #464d59; color: #78b4e8; }"
    ));
    connect(clearBtn, &QPushButton::clicked, popup, [this, updateRadios, dwgCheckLbl]() {
        startFilterDateIndex_ = 0;
        startFilterDwgChecked_ = false;
        updateRadios();
        dwgCheckLbl->setPixmap(makeCheckboxIndicatorPixmap(false));
    });
    vLayout->addWidget(clearBtn);

    connect(popup, &QObject::destroyed, this, [funnelAnchor]() {
        if (funnelAnchor) {
            funnelAnchor->setStyleSheet(QStringLiteral(
                "QToolButton { background: transparent; border: none; }"
                "QToolButton:hover { background-color: #3d434d; }"
            ));
        }
    });

    if (funnelAnchor) {
        const QPoint bottomRight = funnelAnchor->mapToGlobal(
            QPoint{funnelAnchor->width(), funnelAnchor->height() + 4}
        );
        popup->move(bottomRight.x() - popup->width(), bottomRight.y());
    }
    popup->show();
}

void MainWindow::showDocTabHoverPreview(QWidget* tabAnchor, int docIndex) {
    // Screenshot 1: Hover preview popup showing Model, Układ1, Układ2 thumbnails under document tab
    if (!tabAnchor) {
        return;
    }
    if (docTabHoverPopup_) {
        docTabHoverPopup_->close();
        docTabHoverPopup_ = nullptr;
    }

    QString cleanTitle = (docIndex >= 0 && docIndex < docTabNames_.size())
        ? docTabNames_[docIndex]
        : QStringLiteral("Rysunek2");
    cleanTitle.remove(QLatin1Char('*'));
    if (!cleanTitle.endsWith(QStringLiteral(".dwg"), Qt::CaseInsensitive)) {
        cleanTitle += QStringLiteral(".dwg");
    }

    auto* popup = new QDialog{this, Qt::ToolTip | Qt::FramelessWindowHint};
    popup->setAttribute(Qt::WA_DeleteOnClose, true);
    popup->setFixedSize(630, 300);
    popup->setStyleSheet(QStringLiteral(
        "QDialog { background-color: #2c3139; border: 1px solid #1c2026; }"
        "QLabel { color: #e6eaf0; font-family: 'Segoe UI', sans-serif; background: transparent; border: none; }"
    ));
    docTabHoverPopup_ = popup;
    connect(popup, &QObject::destroyed, this, [this, popup]() {
        if (docTabHoverPopup_ == popup) {
            docTabHoverPopup_ = nullptr;
        }
    });

    auto* mainLayout = new QVBoxLayout{popup};
    mainLayout->setContentsMargins(20, 14, 20, 18);
    mainLayout->setSpacing(16);

    auto* titleLbl = new QLabel{cleanTitle, popup};
    titleLbl->setAlignment(Qt::AlignCenter);
    titleLbl->setStyleSheet(QStringLiteral("font-size: 13px; color: #e8ecf2;"));
    mainLayout->addWidget(titleLbl);

    auto* thumbsRow = new QHBoxLayout{};
    thumbsRow->setSpacing(20);

    struct PreviewItem {
        const char* name;
        bool isModel;
    };
    constexpr PreviewItem kItems[] = {
        {"Model", true},
        {"Układ1", false},
        {"Układ2", false},
    };

    for (int layoutIdx = 0; layoutIdx < 3; ++layoutIdx) {
        const auto& item = kItems[layoutIdx];
        auto* itemBtn = new QPushButton{popup};
        itemBtn->setFixedSize(188, 225);
        itemBtn->setCursor(Qt::PointingHandCursor);
        itemBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background: transparent; border: 1px solid transparent; }"
            "QPushButton:hover { background-color: #363c46; border: 1px solid #5294e2; }"
        ));
        auto* il = new QVBoxLayout{itemBtn};
        il->setContentsMargins(2, 16, 2, 6);
        il->setSpacing(14);

        auto* imgLbl = new QLabel{itemBtn};
        imgLbl->setFixedSize(182, 138);
        imgLbl->setPixmap(renderLayoutHoverThumbnail(item.isModel));
        imgLbl->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        il->addWidget(imgLbl, 0, Qt::AlignHCenter);

        il->addStretch();
        auto* capLbl = new QLabel{QString::fromUtf8(item.name), itemBtn};
        capLbl->setAlignment(Qt::AlignCenter);
        capLbl->setStyleSheet(QStringLiteral("font-size: 13px; color: #e6eaf0;"));
        capLbl->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        il->addWidget(capLbl);

        connect(itemBtn, &QPushButton::clicked, popup, [this, popup, docIndex, layoutIdx]() {
            popup->close();
            switchToDrawingTab(docIndex);
            switchToLayoutTab(layoutIdx);
        });
        thumbsRow->addWidget(itemBtn);
    }

    mainLayout->addLayout(thumbsRow);

    QWidget* barWidget = tabAnchor->parentWidget() ? tabAnchor->parentWidget() : tabAnchor;
    const QPoint barBottomLeft = barWidget->mapToGlobal(QPoint{0, barWidget->height()});
    popup->move(barBottomLeft.x(), barBottomLeft.y());
    popup->show();

    auto* watchTimer = new QTimer{popup};
    watchTimer->setInterval(80);
    connect(watchTimer, &QTimer::timeout, popup, [popup, tabAnchor]() {
        const QPoint gPos = QCursor::pos();
        const QRect tabRect = QRect{
            tabAnchor->mapToGlobal(QPoint{-6, -4}),
            tabAnchor->size() + QSize{12, 14}
        };
        const QRect popRect = popup->frameGeometry().adjusted(-4, -8, 4, 4);
        if (!tabRect.contains(gPos) && !popRect.contains(gPos)) {
            popup->close();
        }
    });
    watchTimer->start();
}

QWidget* MainWindow::createStartPageWidget(QWidget* parent) {
    auto* page = new QWidget{parent};
    page->setStyleSheet(QStringLiteral("background-color: #343941;"));

    auto* mainHLayout = new QHBoxLayout{page};
    mainHLayout->setContentsMargins(0, 0, 0, 0);
    mainHLayout->setSpacing(0);

    // =========================================================================
    // Left Sidebar (AutoCAD 2027, Otwórz..., Nowy, Ostatnie, Projekty, Nauka, Links)
    // =========================================================================
    auto* sidebar = new QWidget{page};
    sidebar->setFixedWidth(226);
    sidebar->setStyleSheet(QStringLiteral(
        "background-color: #292d33; border-right: 1px solid #1f2329;"
    ));
    auto* sbLayout = new QVBoxLayout{sidebar};
    sbLayout->setContentsMargins(0, 32, 0, 18);
    sbLayout->setSpacing(0);

    auto* titleLbl = new QLabel{QStringLiteral("MicroCAD"), sidebar};
    titleLbl->setStyleSheet(QStringLiteral(
        "color: #f2f4f8; font-size: 20px; font-weight: 600; padding: 0 24px; border: none;"
    ));
    sbLayout->addWidget(titleLbl);
    sbLayout->addSpacing(20);

    auto makeSplitActionButton = [&](
        const QString& text,
        std::function<void()> onMainClick,
        std::function<void(QWidget*)> onArrowClick
    ) {
        auto* rowWrap = new QWidget{sidebar};
        rowWrap->setStyleSheet(QStringLiteral("border: none; background: transparent;"));
        auto* rl = new QHBoxLayout{rowWrap};
        rl->setContentsMargins(24, 0, 24, 0);
        rl->setSpacing(0);

        auto* mainBtn = new QPushButton{text, rowWrap};
        mainBtn->setFixedHeight(30);
        mainBtn->setCursor(Qt::PointingHandCursor);
        mainBtn->setStyleSheet(QStringLiteral(
            "QPushButton {"
            "  background-color: #23272d;"
            "  color: #e4e8f0;"
            "  border: 1px solid #5a6270;"
            "  text-align: left;"
            "  padding-left: 12px;"
            "  font-size: 12px;"
            "}"
            "QPushButton:hover { background-color: #323842; color: #ffffff; }"
        ));
        connect(mainBtn, &QPushButton::clicked, this, [cb = std::move(onMainClick)]() {
            if (cb) {
                cb();
            }
        });

        auto* arrowBtn = new QPushButton{QStringLiteral("⌄"), rowWrap};
        arrowBtn->setFixedSize(28, 30);
        arrowBtn->setCursor(Qt::PointingHandCursor);
        arrowBtn->setStyleSheet(QStringLiteral(
            "QPushButton {"
            "  background-color: #23272d;"
            "  color: #cfd5df;"
            "  border-top: 1px solid #5a6270;"
            "  border-right: 1px solid #5a6270;"
            "  border-bottom: 1px solid #5a6270;"
            "  border-left: none;"
            "  font-size: 12px;"
            "  padding-bottom: 3px;"
            "}"
            "QPushButton:hover { background-color: #323842; color: #ffffff; }"
        ));
        connect(arrowBtn, &QPushButton::clicked, this, [rowWrap, cb = std::move(onArrowClick)]() {
            if (cb) {
                cb(rowWrap);
            }
        });

        rl->addWidget(mainBtn, 1);
        rl->addWidget(arrowBtn);
        sbLayout->addWidget(rowWrap);
    };

    makeSplitActionButton(
        QStringLiteral("Otwórz..."),
        [this]() {
            switchToDrawingTab(activeDocTabIndex_);
            recordCommand(QStringLiteral("OTWÓRZ"));
        },
        [this](QWidget* anchor) {
            QMenu m{this};
            m.setStyleSheet(darkPopupMenuStyleSheet());
            auto* a1 = m.addAction(QStringLiteral("Otwórz pliki..."));
            auto* a2 = m.addAction(QStringLiteral("Otwórz zestaw arkuszy..."));
            m.addSeparator();
            auto* a3 = m.addAction(QStringLiteral("Przeglądaj przykładowe rysunki"));
            connect(a1, &QAction::triggered, this, [this]() { switchToDrawingTab(0); recordCommand(QStringLiteral("OTWÓRZ")); });
            connect(a2, &QAction::triggered, this, [this]() { switchToDrawingTab(0); recordCommand(QStringLiteral("ZESTAWARKUSZY")); });
            connect(a3, &QAction::triggered, this, [this]() { switchToDrawingTab(0); });
            m.exec(anchor->mapToGlobal(QPoint{24, anchor->height()}));
        }
    );
    sbLayout->addSpacing(10);

    makeSplitActionButton(
        QStringLiteral("Nowy"),
        [this]() {
            switchToDrawingTab(activeDocTabIndex_);
            recordCommand(QStringLiteral("NOWY"));
        },
        [this](QWidget* anchor) {
            QMenu m{this};
            m.setStyleSheet(darkPopupMenuStyleSheet());
            for (const QString& tpl : {
                QStringLiteral("acadiso.dwt"),
                QStringLiteral("acad.dwt"),
                QStringLiteral("acadiso3D.dwt"),
                QStringLiteral("Przeglądaj szablony...")
            }) {
                auto* act = m.addAction(tpl);
                connect(act, &QAction::triggered, this, [this]() {
                    switchToDrawingTab(activeDocTabIndex_);
                    recordCommand(QStringLiteral("NOWY"));
                });
            }
            m.exec(anchor->mapToGlobal(QPoint{24, anchor->height()}));
        }
    );
    sbLayout->addSpacing(30);

    auto makeNavRow = [&](const QString& label, bool active) {
        auto* btn = new QPushButton{label, sidebar};
        btn->setFixedHeight(38);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setStyleSheet(active
            ? QStringLiteral(
                "QPushButton {"
                "  background-color: #363c44;"
                "  color: #ffffff;"
                "  font-weight: bold;"
                "  font-size: 12px;"
                "  border: none;"
                "  text-align: left;"
                "  padding-left: 24px;"
                "}")
            : QStringLiteral(
                "QPushButton {"
                "  background-color: transparent;"
                "  color: #d0d6e0;"
                "  font-size: 12px;"
                "  border: none;"
                "  text-align: left;"
                "  padding-left: 24px;"
                "}"
                "QPushButton:hover { background-color: #31363f; color: #ffffff; }")
        );
        sbLayout->addWidget(btn);
    };

    makeNavRow(QStringLiteral("Ostatnie"), true);
    makeNavRow(QStringLiteral("Projekty MicroCAD"), false);
    makeNavRow(QStringLiteral("Nauka i spostrzeżenia"), false);

    sbLayout->addStretch(1);

    auto* divLine = new QFrame{sidebar};
    divLine->setFrameShape(QFrame::HLine);
    divLine->setStyleSheet(QStringLiteral("background-color: #3e444e; border: none; max-height: 1px; margin: 0 24px;"));
    sbLayout->addWidget(divLine);
    sbLayout->addSpacing(14);

    const QStringList bottomLinks{
        QStringLiteral("Co nowego?"),
        QStringLiteral("Pomoc online"),
        QStringLiteral("Forum społeczności"),
        QStringLiteral("Obsługa klienta"),
        QStringLiteral("Aplikacja mobilna\nMicroCAD"),
        QStringLiteral("Aplikacja internetowa\nMicroCAD")
    };
    for (const QString& linkText : bottomLinks) {
        auto* linkBtn = new QPushButton{linkText, sidebar};
        linkBtn->setCursor(Qt::PointingHandCursor);
        linkBtn->setStyleSheet(QStringLiteral(
            "QPushButton {"
            "  background: transparent;"
            "  color: #429ce3;"
            "  border: none;"
            "  text-align: left;"
            "  padding: 5px 24px;"
            "  font-size: 12px;"
            "}"
            "QPushButton:hover { color: #7bc0f7; }"
        ));
        connect(linkBtn, &QPushButton::clicked, this, [this]() {
            recordCommand(QStringLiteral("HELP"));
        });
        sbLayout->addWidget(linkBtn);
    }

    mainHLayout->addWidget(sidebar);

    // =========================================================================
    // Right Content Area (Ostatnie, Sort/Search Toolbar, Stacked Grid & List Views)
    // =========================================================================
    auto* contentArea = new QWidget{page};
    contentArea->setStyleSheet(QStringLiteral("background-color: #343941; border: none;"));
    auto* contentLayout = new QVBoxLayout{contentArea};
    contentLayout->setContentsMargins(36, 28, 12, 24);
    contentLayout->setSpacing(0);

    // Header Row: "Ostatnie" + orange announcement megaphone button on far right
    auto* headerRow = new QHBoxLayout{};
    headerRow->setContentsMargins(0, 0, 0, 0);
    auto* ostatnieHeader = new QLabel{QStringLiteral("Ostatnie"), contentArea};
    ostatnieHeader->setStyleSheet(QStringLiteral("color: #e4e8f0; font-size: 16px;"));
    headerRow->addWidget(ostatnieHeader);
    headerRow->addStretch();

    auto* megaphoneBtn = new QToolButton{contentArea};
    megaphoneBtn->setIcon(makeMegaphoneIcon());
    megaphoneBtn->setIconSize(QSize{18, 18});
    megaphoneBtn->setFixedSize(28, 28);
    megaphoneBtn->setToolTip(QStringLiteral("Ogłoszenia i powiadomienia produktu"));
    megaphoneBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background-color: #e86427; border: none; border-radius: 2px; }"
        "QToolButton:hover { background-color: #f4763b; }"
    ));
    headerRow->addWidget(megaphoneBtn);
    contentLayout->addLayout(headerRow);
    contentLayout->addSpacing(20);

    // Filter & Search Row
    auto* filterRow = new QHBoxLayout{};
    filterRow->setContentsMargins(0, 0, 16, 0);
    filterRow->setSpacing(6);

    const QString activeViewBtnStyle = QStringLiteral(
        "QToolButton { background-color: #3b5166; border: 1px solid #5893c9; border-radius: 2px; }"
    );
    const QString inactiveViewBtnStyle = QStringLiteral(
        "QToolButton { background: transparent; border: 1px solid transparent; }"
        "QToolButton:hover { background-color: #3d434d; }"
    );

    auto* listViewBtn = new QToolButton{contentArea};
    listViewBtn->setIcon(makeListViewIcon());
    listViewBtn->setIconSize(QSize{16, 16});
    listViewBtn->setFixedSize(28, 28);
    listViewBtn->setToolTip(QStringLiteral("Widok listy"));
    listViewBtn->setStyleSheet(inactiveViewBtnStyle);
    filterRow->addWidget(listViewBtn);

    auto* gridViewBtn = new QToolButton{contentArea};
    gridViewBtn->setIcon(makeGridViewIcon());
    gridViewBtn->setIconSize(QSize{16, 16});
    gridViewBtn->setFixedSize(28, 28);
    gridViewBtn->setToolTip(QStringLiteral("Widok siatki miniatur"));
    gridViewBtn->setStyleSheet(activeViewBtnStyle);
    filterRow->addWidget(gridViewBtn);

    filterRow->addSpacing(6);
    auto* sortLbl = new QLabel{QStringLiteral("Sortuj według"), contentArea};
    sortLbl->setStyleSheet(QStringLiteral("color: #cfd5df; font-size: 12px;"));
    filterRow->addWidget(sortLbl);

    auto* sortCombo = new QComboBox{contentArea};
    sortCombo->setFixedSize(148, 28);
    sortCombo->addItems({
        QStringLiteral("Ostatnio otwarte"),
        QStringLiteral("Nazwa"),
        QStringLiteral("Przypięte")
    });
    sortCombo->setStyleSheet(QStringLiteral(
        "QComboBox {"
        "  background-color: #292d33;"
        "  color: #e4e8f0;"
        "  border: 1px solid #454c58;"
        "  padding: 2px 8px;"
        "  font-size: 12px;"
        "}"
    ));
    filterRow->addWidget(sortCombo);

    auto* sortDirBtn = new QToolButton{contentArea};
    sortDirBtn->setText(QStringLiteral("↓"));
    sortDirBtn->setFixedSize(24, 28);
    sortDirBtn->setToolTip(QStringLiteral("Kierunek sortowania"));
    sortDirBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; color: #cfd5df; border: none; font-size: 13px; }"
        "QToolButton:hover { color: #ffffff; }"
    ));
    connect(sortDirBtn, &QToolButton::clicked, this, [sortDirBtn]() {
        sortDirBtn->setText(sortDirBtn->text() == QStringLiteral("↓") ? QStringLiteral("↑") : QStringLiteral("↓"));
    });
    filterRow->addWidget(sortDirBtn);

    filterRow->addStretch(1);

    auto* searchWrap = new QWidget{contentArea};
    auto* swLayout = new QHBoxLayout{searchWrap};
    swLayout->setContentsMargins(0, 0, 0, 0);
    swLayout->setSpacing(0);

    auto* recentSearchEdit = new QLineEdit{searchWrap};
    recentSearchEdit->setPlaceholderText(QStringLiteral("Wyszukaj ostatnio używane pliki"));
    recentSearchEdit->setFixedSize(245, 28);
    recentSearchEdit->setStyleSheet(QStringLiteral(
        "QLineEdit {"
        "  background-color: #292d33;"
        "  color: #e4e8f0;"
        "  border: 1px solid #48505c;"
        "  padding: 2px 8px;"
        "  font-size: 12px;"
        "}"
    ));
    swLayout->addWidget(recentSearchEdit);

    auto* recentSearchBtn = new QToolButton{searchWrap};
    recentSearchBtn->setIcon(CadIcons::icon(CadIconId::SearchMagnifier, 16));
    recentSearchBtn->setIconSize(QSize{15, 15});
    recentSearchBtn->setFixedSize(28, 28);
    recentSearchBtn->setStyleSheet(QStringLiteral(
        "QToolButton {"
        "  background-color: #3f4550;"
        "  border-top: 1px solid #48505c;"
        "  border-right: 1px solid #48505c;"
        "  border-bottom: 1px solid #48505c;"
        "  border-left: none;"
        "}"
        "QToolButton:hover { background-color: #4d5563; }"
    ));
    swLayout->addWidget(recentSearchBtn);
    filterRow->addWidget(searchWrap);

    auto* funnelBtn = new QToolButton{contentArea};
    funnelBtn->setIcon(makeFunnelFilterIcon());
    funnelBtn->setIconSize(QSize{16, 16});
    funnelBtn->setFixedSize(28, 28);
    funnelBtn->setToolTip(QStringLiteral("Filtruj ostatnio używane pliki"));
    funnelBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; border: none; }"
        "QToolButton:hover { background-color: #3d434d; }"
    ));
    connect(funnelBtn, &QToolButton::clicked, this, [this, funnelBtn]() {
        showStartFilterPopup(funnelBtn);
    });
    filterRow->addWidget(funnelBtn);

    auto* tableGearBtn = new QToolButton{contentArea};
    tableGearBtn->setIcon(CadIcons::icon(CadIconId::StatusWorkspaceGear, 14));
    tableGearBtn->setIconSize(QSize{14, 14});
    tableGearBtn->setFixedSize(28, 28);
    tableGearBtn->setToolTip(QStringLiteral("Ustawienia kolumn listy"));
    tableGearBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; border: none; }"
        "QToolButton:hover { background-color: #3d434d; }"
    ));
    tableGearBtn->setVisible(false);
    filterRow->addWidget(tableGearBtn);

    contentLayout->addLayout(filterRow);
    contentLayout->addSpacing(18);

    // =========================================================================
    // Stacked View: Page 0 = Grid Cards, Page 1 = Table List View (Screenshot 2)
    // =========================================================================
    auto* recentViewStack = new QStackedWidget{contentArea};

    struct RecentCardInfo {
        const char* cardTitle;
        const char* listTitle;
        const char* shortDate;
        const char* fullDate;
        const char* fullFileName;
    };
    constexpr RecentCardInfo kCards[] = {
        {
            "2D Practice\nDrawings",
            "2D Practice Drawings",
            "piątek, 23 października ...",
            "piątek, 23 października 2026 15:17:11",
            "2D Practice Drawings.dwg"
        },
        {
            "AutoCAD_CW\nP",
            "AutoCAD_CWP",
            "środa, 14 października 2...",
            "środa, 14 października 2026 13:29:23",
            "AutoCAD_CWP.dwg"
        },
        {
            "Floor Plan\nSample",
            "Floor Plan Sample",
            "poniedziałek, 28 wrześn...",
            "poniedziałek, 28 września 2026 18:46:37",
            "Floor Plan Sample.dwg"
        },
        {
            "Data\nExtraction...",
            "Data Extraction and Multileaders Sa...",
            "poniedziałek, 28 wrześn...",
            "poniedziałek, 28 września 2026 18:46:37",
            "Data Extraction and Multileaders Sample.dwg"
        },
        {
            "Assembly\nSample",
            "Assembly Sample",
            "poniedziałek, 28 wrześn...",
            "poniedziałek, 28 września 2026 18:46:37",
            "Assembly Sample.dwg"
        },
    };

    const QIcon monitorIcon = makeMonitorStorageIcon();
    const QPixmap dwgSmallPix = makeDwgSmallPixmap();

    // --- Page 0: Grid View (5 Cards) ---
    auto* gridPage = new QWidget{recentViewStack};
    auto* gpLayout = new QVBoxLayout{gridPage};
    gpLayout->setContentsMargins(0, 0, 16, 0);
    gpLayout->setSpacing(0);

    auto* cardsRow = new QHBoxLayout{};
    cardsRow->setContentsMargins(0, 0, 0, 0);
    cardsRow->setSpacing(14);

    for (int i = 0; i < 5; ++i) {
        auto* cardBtn = new QPushButton{gridPage};
        cardBtn->setFixedSize(166, 266);
        cardBtn->setCursor(Qt::PointingHandCursor);
        cardBtn->setToolTip(QString::fromUtf8(kCards[i].fullFileName));
        cardBtn->setContextMenuPolicy(Qt::CustomContextMenu);
        cardBtn->setStyleSheet(QStringLiteral(
            "QPushButton {"
            "  background-color: #292d33;"
            "  border: 1px solid #23272c;"
            "}"
            "QPushButton:hover {"
            "  background-color: #2e333a;"
            "  border: 1px solid #5294e2;"
            "}"
        ));

        auto* cardLayout = new QVBoxLayout{cardBtn};
        cardLayout->setContentsMargins(0, 0, 0, 10);
        cardLayout->setSpacing(0);

        auto* thumbLbl = new QLabel{cardBtn};
        thumbLbl->setFixedSize(164, 140);
        thumbLbl->setPixmap(renderStartCardPreview(i, 164, 140));
        thumbLbl->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        cardLayout->addWidget(thumbLbl);

        auto* textWrap = new QWidget{cardBtn};
        textWrap->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
        textWrap->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        auto* twLayout = new QVBoxLayout{textWrap};
        twLayout->setContentsMargins(12, 8, 12, 0);
        twLayout->setSpacing(6);

        auto* cardTitle = new QLabel{QString::fromUtf8(kCards[i].cardTitle), textWrap};
        cardTitle->setStyleSheet(QStringLiteral(
            "color: #f0f3f8; font-size: 12px; font-weight: bold; background: transparent; border: none;"
        ));
        twLayout->addWidget(cardTitle);

        auto* cardDate = new QLabel{QString::fromUtf8(kCards[i].shortDate), textWrap};
        cardDate->setStyleSheet(QStringLiteral(
            "color: #b0b7c3; font-size: 11px; background: transparent; border: none;"
        ));
        twLayout->addWidget(cardDate);
        twLayout->addStretch(1);

        auto* storageLbl = new QLabel{textWrap};
        storageLbl->setPixmap(monitorIcon.pixmap(16, 16));
        storageLbl->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
        twLayout->addWidget(storageLbl);

        cardLayout->addWidget(textWrap, 1);

        connect(cardBtn, &QPushButton::clicked, this, [this]() {
            switchToDrawingTab(activeDocTabIndex_);
        });
        connect(
            cardBtn,
            &QWidget::customContextMenuRequested,
            this,
            [this, cardBtn, i](const QPoint& pos) {
                showRecentFileContextMenu(cardBtn, i, cardBtn->mapToGlobal(pos));
            }
        );

        cardsRow->addWidget(cardBtn);
    }
    cardsRow->addStretch(1);
    gpLayout->addLayout(cardsRow);
    gpLayout->addStretch(1);

    // --- Page 1: List View Table (1:1 as in Screenshot 2!) ---
    auto* listPage = new QWidget{recentViewStack};
    auto* lpLayout = new QVBoxLayout{listPage};
    lpLayout->setContentsMargins(0, 0, 16, 0);
    lpLayout->setSpacing(0);

    auto* tableFrame = new QFrame{listPage};
    tableFrame->setStyleSheet(QStringLiteral(
        "QFrame { background-color: #343941; border: 1px solid #2b3038; }"
    ));
    auto* tfLayout = new QVBoxLayout{tableFrame};
    tfLayout->setContentsMargins(0, 0, 0, 0);
    tfLayout->setSpacing(0);

    constexpr int kColNameW = 285;
    constexpr int kColPinW = 78;
    constexpr int kColTypeW = 86;
    constexpr int kColDateW = 265;
    constexpr int kColEndW = 54;

    auto makeHeaderCell = [&](const QString& text, int fixedW, bool rightAlignedArrow = false) {
        auto* cell = new QWidget{tableFrame};
        if (fixedW > 0) {
            cell->setFixedWidth(fixedW);
        }
        cell->setFixedHeight(36);
        cell->setStyleSheet(QStringLiteral(
            "background-color: #2c3139;"
            "border-right: 1px solid #3c424c;"
            "border-bottom: 1px solid #3c424c;"
            "border-top: none; border-left: none;"
        ));
        auto* cl = new QHBoxLayout{cell};
        cl->setContentsMargins(10, 0, 10, 0);
        auto* lbl = new QLabel{text, cell};
        lbl->setStyleSheet(QStringLiteral(
            "color: #e4e8f0; font-size: 11px; font-weight: bold; border: none; background: transparent;"
        ));
        cl->addWidget(lbl);
        if (rightAlignedArrow) {
            cl->addStretch();
            auto* arr = new QLabel{QStringLiteral("↓"), cell};
            arr->setStyleSheet(QStringLiteral(
                "color: #cfd5df; font-size: 12px; border: none; background: transparent;"
            ));
            cl->addWidget(arr);
        }
        return cell;
    };

    auto* headerRowWidget = new QWidget{tableFrame};
    headerRowWidget->setFixedHeight(36);
    auto* hrLayout = new QHBoxLayout{headerRowWidget};
    hrLayout->setContentsMargins(0, 0, 0, 0);
    hrLayout->setSpacing(0);
    hrLayout->addWidget(makeHeaderCell(QStringLiteral("Nazwa"), kColNameW));
    hrLayout->addWidget(makeHeaderCell(QStringLiteral("Przypięte"), kColPinW));
    hrLayout->addWidget(makeHeaderCell(QStringLiteral("Typ Pliku"), kColTypeW));
    hrLayout->addWidget(makeHeaderCell(QStringLiteral("Ostatnio Otwarte"), kColDateW, true));
    hrLayout->addWidget(makeHeaderCell(QString{}, 0), 1);
    hrLayout->addWidget(makeHeaderCell(QString{}, kColEndW));
    tfLayout->addWidget(headerRowWidget);

    for (int i = 0; i < 5; ++i) {
        auto* rowBtn = new QPushButton{tableFrame};
        rowBtn->setFixedHeight(38);
        rowBtn->setCursor(Qt::PointingHandCursor);
        rowBtn->setContextMenuPolicy(Qt::CustomContextMenu);
        rowBtn->setStyleSheet(QStringLiteral(
            "QPushButton {"
            "  background-color: #343941;"
            "  border: none;"
            "  border-bottom: 1px solid #3c424c;"
            "}"
            "QPushButton:hover { background-color: #3d434d; }"
        ));

        auto* rl = new QHBoxLayout{rowBtn};
        rl->setContentsMargins(0, 0, 0, 0);
        rl->setSpacing(0);

        auto makeBodyCell = [&](int fixedW) {
            auto* c = new QWidget{rowBtn};
            if (fixedW > 0) {
                c->setFixedWidth(fixedW);
            }
            c->setFixedHeight(38);
            c->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            c->setStyleSheet(QStringLiteral(
                "background: transparent;"
                "border-right: 1px solid #3c424c;"
                "border-top: none; border-left: none; border-bottom: none;"
            ));
            return c;
        };

        // Col 0: [DWG icon] Name
        auto* cName = makeBodyCell(kColNameW);
        auto* nl = new QHBoxLayout{cName};
        nl->setContentsMargins(10, 0, 8, 0);
        nl->setSpacing(8);
        auto* iconLbl = new QLabel{cName};
        iconLbl->setPixmap(dwgSmallPix);
        iconLbl->setStyleSheet(QStringLiteral("border: none;"));
        auto* nameLbl = new QLabel{QString::fromUtf8(kCards[i].listTitle), cName};
        nameLbl->setStyleSheet(QStringLiteral("color: #eef2f7; font-size: 12px; border: none;"));
        nl->addWidget(iconLbl);
        nl->addWidget(nameLbl, 1);
        rl->addWidget(cName);

        // Col 1: Przypięte
        rl->addWidget(makeBodyCell(kColPinW));

        // Col 2: Typ Pliku (monitor icon)
        auto* cType = makeBodyCell(kColTypeW);
        auto* tl = new QHBoxLayout{cType};
        tl->setContentsMargins(0, 0, 0, 0);
        auto* monLbl = new QLabel{cType};
        monLbl->setPixmap(monitorIcon.pixmap(16, 16));
        monLbl->setAlignment(Qt::AlignCenter);
        monLbl->setStyleSheet(QStringLiteral("border: none;"));
        tl->addWidget(monLbl);
        rl->addWidget(cType);

        // Col 3: Ostatnio Otwarte
        auto* cDate = makeBodyCell(kColDateW);
        auto* dl = new QHBoxLayout{cDate};
        dl->setContentsMargins(10, 0, 10, 0);
        auto* dateLbl = new QLabel{QString::fromUtf8(kCards[i].fullDate), cDate};
        dateLbl->setStyleSheet(QStringLiteral("color: #e4e8f0; font-size: 12px; border: none;"));
        dl->addWidget(dateLbl);
        rl->addWidget(cDate);

        // Col 4 & 5: Empty stretch + right column
        rl->addWidget(makeBodyCell(0), 1);
        rl->addWidget(makeBodyCell(kColEndW));

        connect(rowBtn, &QPushButton::clicked, this, [this]() {
            switchToDrawingTab(activeDocTabIndex_);
        });
        connect(
            rowBtn,
            &QWidget::customContextMenuRequested,
            this,
            [this, rowBtn, i](const QPoint& pos) {
                showRecentFileContextMenu(rowBtn, i, rowBtn->mapToGlobal(pos));
            }
        );

        tfLayout->addWidget(rowBtn);
    }

    // Empty filler area below rows with continuing vertical column dividers (as in Screenshot 2)
    auto* fillerRow = new QWidget{tableFrame};
    auto* flLayout = new QHBoxLayout{fillerRow};
    flLayout->setContentsMargins(0, 0, 0, 0);
    flLayout->setSpacing(0);
    auto makeFillerCol = [&](int fixedW) {
        auto* fc = new QWidget{fillerRow};
        if (fixedW > 0) {
            fc->setFixedWidth(fixedW);
        }
        fc->setStyleSheet(QStringLiteral(
            "background: transparent; border-right: 1px solid #2d323a; border-top: none; border-left: none; border-bottom: none;"
        ));
        return fc;
    };
    flLayout->addWidget(makeFillerCol(kColNameW));
    flLayout->addWidget(makeFillerCol(0), 1);
    flLayout->addWidget(makeFillerCol(kColEndW));
    tfLayout->addWidget(fillerRow, 1);

    lpLayout->addWidget(tableFrame, 1);

    recentViewStack->addWidget(gridPage);
    recentViewStack->addWidget(listPage);

    connect(
        listViewBtn,
        &QToolButton::clicked,
        this,
        [recentViewStack, listPage, listViewBtn, gridViewBtn, sortLbl, sortCombo, sortDirBtn, tableGearBtn, activeViewBtnStyle, inactiveViewBtnStyle]() {
            recentViewStack->setCurrentWidget(listPage);
            listViewBtn->setStyleSheet(activeViewBtnStyle);
            gridViewBtn->setStyleSheet(inactiveViewBtnStyle);
            sortLbl->setVisible(false);
            sortCombo->setVisible(false);
            sortDirBtn->setVisible(false);
            tableGearBtn->setVisible(true);
        }
    );

    connect(
        gridViewBtn,
        &QToolButton::clicked,
        this,
        [recentViewStack, gridPage, listViewBtn, gridViewBtn, sortLbl, sortCombo, sortDirBtn, tableGearBtn, activeViewBtnStyle, inactiveViewBtnStyle]() {
            recentViewStack->setCurrentWidget(gridPage);
            gridViewBtn->setStyleSheet(activeViewBtnStyle);
            listViewBtn->setStyleSheet(inactiveViewBtnStyle);
            sortLbl->setVisible(true);
            sortCombo->setVisible(true);
            sortDirBtn->setVisible(true);
            tableGearBtn->setVisible(false);
        }
    );

    contentLayout->addWidget(recentViewStack, 1);

    mainHLayout->addWidget(contentArea, 1);
    return page;
}

void MainWindow::switchToStartTab() {
    if (!centralStack_ || !startPageWidget_) {
        return;
    }
    centralStack_->setCurrentWidget(startPageWidget_);

    const QString activeTabStyle = QStringLiteral(
        "QToolButton {"
        "  background-color: #363b42;"
        "  color: #ffffff;"
        "  font-weight: bold;"
        "  border-top: 2px solid #388bf2;"
        "  border-left: 1px solid #494f59;"
        "  border-right: 1px solid #494f59;"
        "  padding: 0 12px;"
        "  font-size: 11px;"
        "}"
    );
    const QString inactiveTabStyle = QStringLiteral(
        "QToolButton { background-color: #262b33; color: #9da5b4; border: none; padding: 0 10px; font-size: 11px; }"
        "QToolButton:hover { color: #ffffff; background-color: #2f3540; }"
    );

    if (startTabBtn_) {
        startTabBtn_->setStyleSheet(activeTabStyle);
    }
    for (QToolButton* btn : docTabButtons_) {
        if (btn) {
            btn->setStyleSheet(inactiveTabStyle);
        }
    }

    // On Start ("Początek") tab, only Plik, Okno, Pomoc menus are visible (1:1 as in Screenshot!)
    for (QAction* act : drawingOnlyMenuActions_) {
        if (act) {
            act->setVisible(false);
        }
    }
    for (QToolBar* tb : {
        standardToolbar_, stylesToolbar_, workspacesToolbar_,
        drawOrderToolbar_, layersToolbar_, propertiesToolbar_,
        drawToolbar_, modifyToolbar_
    }) {
        if (tb) {
            tb->setVisible(false);
        }
    }
    if (commandDock_) {
        commandDock_->setVisible(false);
    }
    if (statusBar()) {
        statusBar()->setVisible(false);
    }
}

void MainWindow::switchToDrawingTab(int docIndex) {
    if (!centralStack_ || !drawingPageWidget_) {
        return;
    }
    if (docIndex >= 0 && docIndex < static_cast<int>(docTabButtons_.size())) {
        activeDocTabIndex_ = docIndex;
    }
    centralStack_->setCurrentWidget(drawingPageWidget_);

    const QString activeTabStyle = QStringLiteral(
        "QToolButton {"
        "  background-color: #363b42;"
        "  color: #ffffff;"
        "  font-weight: bold;"
        "  border-top: 2px solid #388bf2;"
        "  border-left: 1px solid #494f59;"
        "  border-right: 1px solid #494f59;"
        "  padding: 0 10px;"
        "  font-size: 11px;"
        "}"
    );
    const QString inactiveTabStyle = QStringLiteral(
        "QToolButton { background-color: #262b33; color: #9da5b4; border: none; padding: 0 10px; font-size: 11px; }"
        "QToolButton:hover { color: #ffffff; background-color: #2f3540; }"
    );

    if (startTabBtn_) {
        startTabBtn_->setStyleSheet(inactiveTabStyle);
    }
    for (std::size_t i = 0; i < docTabButtons_.size(); ++i) {
        if (docTabButtons_[i]) {
            docTabButtons_[i]->setStyleSheet(
                static_cast<int>(i) == activeDocTabIndex_ ? activeTabStyle : inactiveTabStyle
            );
        }
    }

    for (QAction* act : drawingOnlyMenuActions_) {
        if (act) {
            act->setVisible(true);
        }
    }
    for (QToolBar* tb : {
        standardToolbar_, stylesToolbar_, workspacesToolbar_,
        drawOrderToolbar_, layersToolbar_, propertiesToolbar_,
        drawToolbar_, modifyToolbar_
    }) {
        if (tb) {
            tb->setVisible(true);
        }
    }
    if (commandDock_) {
        commandDock_->setVisible(true);
    }
    if (statusBar()) {
        statusBar()->setVisible(true);
    }

    if (activeDocTabIndex_ >= 0 && activeDocTabIndex_ < docTabNames_.size()) {
        QString cleanName = docTabNames_[activeDocTabIndex_];
        cleanName.remove(QLatin1Char('*'));
        setWindowTitle(QStringLiteral("MicroCAD  %1.dwg").arg(cleanName));
    }
}

void MainWindow::switchToLayoutTab(int layoutIndex) {
    layoutIndex = std::clamp(layoutIndex, 0, 2);
    const bool changed = (activeLayoutTabIndex_ != layoutIndex);
    activeLayoutTabIndex_ = layoutIndex;

    const QString activeLayoutStyle = QStringLiteral(
        "QToolButton {"
        "  background-color: #3d4450;"
        "  color: #ffffff;"
        "  font-weight: bold;"
        "  border-top: 2px solid #4ba3e3;"
        "  border-left: 1px solid #525967;"
        "  border-right: 1px solid #525967;"
        "  border-bottom: none;"
        "  padding: 0 10px;"
        "  font-size: 11px;"
        "}"
    );
    const QString inactiveLayoutStyle = QStringLiteral(
        "QToolButton {"
        "  background-color: transparent;"
        "  color: #cfd4dc;"
        "  border: none;"
        "  padding: 0 8px;"
        "  font-size: 11px;"
        "}"
        "QToolButton:hover {"
        "  color: #ffffff;"
        "  background-color: #323842;"
        "}"
    );

    for (std::size_t i = 0; i < layoutTabButtons_.size(); ++i) {
        if (layoutTabButtons_[i]) {
            layoutTabButtons_[i]->setStyleSheet(
                static_cast<int>(i) == activeLayoutTabIndex_
                    ? activeLayoutStyle
                    : inactiveLayoutStyle
            );
        }
    }

    const bool isPaper = (activeLayoutTabIndex_ > 0);
    if (canvasWidget_) {
        canvasWidget_->setPaperSpace(isPaper);
    }

    if (statusModelOrPaperBtn_) {
        statusModelOrPaperBtn_->setText(
            isPaper ? QStringLiteral("PAPIER") : QStringLiteral("MODEL")
        );
    }
    if (statusModelGroup_) {
        statusModelGroup_->setVisible(isPaper ? true : sbShowModelSpace_);
    }
    if (statusGridGroup_) {
        statusGridGroup_->setVisible(isPaper ? false : sbShowGrid_);
    }
    if (statusSnapGroup_) {
        statusSnapGroup_->setVisible(isPaper ? false : sbShowSnap_);
    }
    if (statusIsoGroup_) {
        statusIsoGroup_->setVisible(isPaper ? false : sbShowIsoDraft_);
    }
    if (statusAnnoVisGroup_) {
        statusAnnoVisGroup_->setVisible(isPaper ? false : sbShowAnnoVis_);
    }
    if (statusAutoScaleGroup_) {
        statusAutoScaleGroup_->setVisible(isPaper ? false : sbShowAutoScale_);
    }
    if (statusAnnoScaleGroup_) {
        statusAnnoScaleGroup_->setVisible(isPaper ? false : sbShowAnnoScale_);
    }

    if (changed && commandDock_) {
        if (activeLayoutTabIndex_ == 0) {
            commandDock_->appendHistory(QStringLiteral("Polecenie:  <Przełączanie na: Model>"));
            commandDock_->appendHistory(QStringLiteral("Przywracanie zbuforowanych rzutni."));
        } else {
            const QString layoutName =
                (activeLayoutTabIndex_ == 1) ? QStringLiteral("Układ1") : QStringLiteral("Układ2");
            commandDock_->appendHistory(
                QStringLiteral("Polecenie:  <Przełączanie na: %1>").arg(layoutName)
            );
            commandDock_->appendHistory(
                QStringLiteral("Przywracanie zbuforowanych rzutni - Ponowne generowanie układu.")
            );
        }
    }
}

void MainWindow::setupCentralWorkspace() {
    auto* wrapper = new QWidget{this};
    auto* vLayout = new QVBoxLayout{wrapper};
    vLayout->setContentsMargins(0, 0, 0, 0);
    vLayout->setSpacing(0);

    auto* docTabsBar = new QWidget{wrapper};
    docTabsBar->setFixedHeight(26);
    docTabsBar->setStyleSheet(QStringLiteral(
        "background-color: #1f2329; border-bottom: 1px solid #353a42;"
    ));
    auto* tabsLayout = new QHBoxLayout{docTabsBar};
    tabsLayout->setContentsMargins(6, 0, 6, 0);
    tabsLayout->setSpacing(2);

    auto* menuBtn = new QToolButton{docTabsBar};
    menuBtn->setText(QStringLiteral("☰"));
    menuBtn->setStyleSheet(QStringLiteral("color: #b0b7c3; border: none; padding: 2px 6px;"));
    connect(menuBtn, &QToolButton::clicked, this, [this, menuBtn]() {
        QMenu m{this};
        m.setStyleSheet(darkPopupMenuStyleSheet());
        auto* aStart = m.addAction(QStringLiteral("Początek"));
        connect(aStart, &QAction::triggered, this, &MainWindow::switchToStartTab);
        m.addSeparator();
        for (int i = 0; i < docTabNames_.size(); ++i) {
            auto* aDoc = m.addAction(docTabNames_[i]);
            connect(aDoc, &QAction::triggered, this, [this, i]() {
                switchToDrawingTab(i);
            });
        }
        m.exec(menuBtn->mapToGlobal(QPoint{0, menuBtn->height()}));
    });
    tabsLayout->addWidget(menuBtn);

    startTabBtn_ = new QToolButton{docTabsBar};
    startTabBtn_->setText(QStringLiteral("  Początek  "));
    startTabBtn_->setFixedHeight(24);
    startTabBtn_->setCursor(Qt::PointingHandCursor);
    connect(startTabBtn_, &QToolButton::clicked, this, &MainWindow::switchToStartTab);
    tabsLayout->addWidget(startTabBtn_);

    docTabButtons_.clear();
    for (int i = 0; i < docTabNames_.size(); ++i) {
        auto* tabBtn = new HoverDetectToolButton{docTabsBar};
        tabBtn->setText(
            i == 0
                ? QStringLiteral("  %1   × ").arg(docTabNames_[i])
                : QStringLiteral("  %1  ").arg(docTabNames_[i])
        );
        tabBtn->setFixedHeight(24);
        tabBtn->setCursor(Qt::PointingHandCursor);

        auto* hoverTimer = new QTimer{tabBtn};
        hoverTimer->setSingleShot(true);
        hoverTimer->setInterval(420);
        connect(hoverTimer, &QTimer::timeout, this, [this, tabBtn, i]() {
            showDocTabHoverPreview(tabBtn, i);
        });
        tabBtn->onHoverEnter = [hoverTimer]() { hoverTimer->start(); };
        tabBtn->onHoverLeave = [hoverTimer]() { hoverTimer->stop(); };

        connect(tabBtn, &QToolButton::clicked, this, [this, hoverTimer, i]() {
            hoverTimer->stop();
            if (docTabHoverPopup_) {
                docTabHoverPopup_->close();
            }
            switchToDrawingTab(i);
        });
        docTabButtons_.push_back(tabBtn);
        tabsLayout->addWidget(tabBtn);
    }

    auto* newDocPlus = new QToolButton{docTabsBar};
    newDocPlus->setText(QStringLiteral("+"));
    newDocPlus->setCursor(Qt::PointingHandCursor);
    newDocPlus->setToolTip(formatRichToolTip(
        QStringLiteral("Nowy rysunek"),
        QStringLiteral("Otwiera nową kartę rysunku 2D"),
        QStringLiteral("Tworzy nową zakładkę dokumentu na podstawie domyślnego szablonu.")
    ));
    newDocPlus->setFixedSize(22, 22);
    newDocPlus->setStyleSheet(QStringLiteral("color: #cfd4dc; font-size: 14px; border: none;"));
    connect(newDocPlus, &QToolButton::clicked, this, [this]() {
        switchToDrawingTab(0);
        recordCommand(QStringLiteral("NOWY"));
    });
    tabsLayout->addWidget(newDocPlus);
    tabsLayout->addStretch();

    centralStack_ = new QStackedWidget{wrapper};
    startPageWidget_ = createStartPageWidget(centralStack_);

    drawingPageWidget_ = new QWidget{centralStack_};
    auto* grid = new QGridLayout{drawingPageWidget_};
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(0);

    canvasWidget_ = new CanvasWidget{drawingPageWidget_};
    canvasWidget_->setDocumentAndUndoStack(&document_, &undoStack_);
    connect(
        canvasWidget_,
        &CanvasWidget::cursorWorldPositionChanged,
        this,
        &MainWindow::onCursorWorldPositionChanged
    );
    connect(
        canvasWidget_,
        &CanvasWidget::canvasContextMenuRequested,
        this,
        &MainWindow::showCanvasContextMenu
    );
    connect(
        canvasWidget_,
        &CanvasWidget::dynamicCommandSubmitted,
        this,
        [this](const QString& cmd) {
            if (commandDock_) {
                commandDock_->appendHistory(QStringLiteral("Polecenie: %1").arg(cmd));
            }
            onCommandSubmitted(cmd);
        }
    );
    connect(
        canvasWidget_,
        &CanvasWidget::consoleMessageRequested,
        this,
        [this](const QString& msg) {
            if (commandDock_) {
                commandDock_->appendHistory(msg);
            }
        }
    );

    auto* vScroll = new QScrollBar{Qt::Vertical, drawingPageWidget_};
    vScroll->setRange(-2000, 2000);
    vScroll->setValue(0);
    auto lastV = std::make_shared<int>(0);
    connect(vScroll, &QScrollBar::valueChanged, this, [this, lastV](int val) {
        const int delta = val - *lastV;
        *lastV = val;
        if (canvasWidget_) {
            canvasWidget_->panByScreenDelta(0.0, static_cast<double>(-delta * 6));
        }
    });

    auto* hScroll = new QScrollBar{Qt::Horizontal, drawingPageWidget_};
    hScroll->setRange(-2000, 2000);
    hScroll->setValue(0);
    auto lastH = std::make_shared<int>(0);
    connect(hScroll, &QScrollBar::valueChanged, this, [this, lastH](int val) {
        const int delta = val - *lastH;
        *lastH = val;
        if (canvasWidget_) {
            canvasWidget_->panByScreenDelta(static_cast<double>(-delta * 6), 0.0);
        }
    });

    auto* cornerBox = new QWidget{drawingPageWidget_};
    cornerBox->setStyleSheet(QStringLiteral("background-color: #dcdfe4;"));

    grid->addWidget(canvasWidget_, 0, 0);
    grid->addWidget(vScroll, 0, 1);
    grid->addWidget(hScroll, 1, 0);
    grid->addWidget(cornerBox, 1, 1);
    grid->setRowStretch(0, 1);
    grid->setColumnStretch(0, 1);

    centralStack_->addWidget(startPageWidget_);
    centralStack_->addWidget(drawingPageWidget_);

    vLayout->addWidget(docTabsBar);
    vLayout->addWidget(centralStack_, 1);

    setCentralWidget(wrapper);
    switchToDrawingTab(0);
}

void MainWindow::setupCommandDock() {
    commandDock_ = new CommandLineDock{this};
    addDockWidget(Qt::BottomDockWidgetArea, commandDock_);
    connect(
        commandDock_,
        &CommandLineDock::commandSubmitted,
        this,
        &MainWindow::onCommandSubmitted
    );
}

void MainWindow::setupStatusBar() {
    auto* sb = statusBar();
    sb->setSizeGripEnabled(true);

    // Bottom-left: ☰ | Model / Układ1 / Układ2 / + (with dark popup menu as in Screenshot 1!)
    auto* layoutTabsWidget = new QWidget{sb};
    layoutTabsWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(
        layoutTabsWidget,
        &QWidget::customContextMenuRequested,
        this,
        [this, layoutTabsWidget](const QPoint& pos) {
            showLayoutTabsMenu(layoutTabsWidget->mapToGlobal(pos));
        }
    );

    auto* ltLayout = new QHBoxLayout{layoutTabsWidget};
    ltLayout->setContentsMargins(4, 0, 4, 0);
    ltLayout->setSpacing(2);

    auto* hamburgerBtn = new QToolButton{layoutTabsWidget};
    hamburgerBtn->setText(QStringLiteral("☰"));
    hamburgerBtn->setFixedHeight(22);
    hamburgerBtn->setToolTip(QStringLiteral("Opcje zakładek Model i Układ"));
    hamburgerBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; color: #38a5e0; border: none; padding: 0 6px; font-size: 13px; font-weight: bold; }"
        "QToolButton:hover { color: #6bc2ff; }"
    ));
    connect(hamburgerBtn, &QToolButton::clicked, this, [this, hamburgerBtn]() {
        showLayoutTabsMenu(hamburgerBtn->mapToGlobal(QPoint{0, -310}));
    });
    ltLayout->addWidget(hamburgerBtn);

    layoutTabButtons_.clear();
    auto makeLayoutTab = [&](const QString& text, int layoutIndex) {
        auto* btn = new QToolButton{layoutTabsWidget};
        btn->setText(text);
        btn->setFixedHeight(22);
        btn->setCursor(Qt::PointingHandCursor);
        if (layoutIndex >= 0) {
            layoutTabButtons_.push_back(btn);
        } else {
            btn->setStyleSheet(QStringLiteral(
                "QToolButton { background-color: transparent; color: #cfd4dc;"
                " border: none; padding: 0 8px; font-size: 11px; }"
                "QToolButton:hover { color: #ffffff; background-color: #323842; }"
            ));
        }
        connect(btn, &QToolButton::clicked, this, [this, layoutIndex]() {
            if (layoutIndex < 0) {
                switchToLayoutTab(1);
                recordCommand(QStringLiteral("NOWYUKŁAD"));
            } else {
                switchToLayoutTab(layoutIndex);
            }
        });
        ltLayout->addWidget(btn);
    };

    makeLayoutTab(QStringLiteral("Model"), 0);
    makeLayoutTab(QStringLiteral("Układ1"), 1);
    makeLayoutTab(QStringLiteral("Układ2"), 2);
    makeLayoutTab(QStringLiteral("+"), -1);

    sb->addWidget(layoutTabsWidget);

    auto* rightStatus = new QWidget{sb};
    auto* rsLayout = new QHBoxLayout{rightStatus};
    rsLayout->setContentsMargins(4, 1, 2, 1);
    rsLayout->setSpacing(1);

    const QString statusBtnStyle = QStringLiteral(
        "QToolButton {"
        "  background-color: #2b3038;"
        "  color: #dcdfe5;"
        "  border: 1px solid #3c434f;"
        "  padding: 0 5px;"
        "  font-size: 11px;"
        "}"
        "QToolButton:checked {"
        "  background-color: #427ab3;"
        "  color: #ffffff;"
        "  border: 1px solid #639cd9;"
        "}"
        "QToolButton:hover {"
        "  background-color: #38404c;"
        "  border: 1px solid #636e7e;"
        "}"
        "QToolButton:checked:hover {"
        "  background-color: #4c86c2;"
        "  border: 1px solid #7ab0eb;"
        "}"
    );

    const QString statusArrowStyle = QStringLiteral(
        "QToolButton {"
        "  background-color: #2b3038;"
        "  color: #cfd4dc;"
        "  border-top: 1px solid #3c434f;"
        "  border-right: 1px solid #3c434f;"
        "  border-bottom: 1px solid #3c434f;"
        "  border-left: none;"
        "  padding: 0 2px;"
        "  font-size: 9px;"
        "}"
        "QToolButton:hover {"
        "  background-color: #38404c;"
        "  color: #ffffff;"
        "}"
    );

    auto makeIconToggleGroup = [&](
        CadIconId iconId,
        const QString& title,
        const QString& summary,
        const QString& details,
        bool checked,
        std::function<void(QWidget*)> arrowCallback = nullptr,
        QToolButton** outToggleBtn = nullptr
    ) -> QWidget* {
        auto* grp = new QWidget{rightStatus};
        auto* gl = new QHBoxLayout{grp};
        gl->setContentsMargins(0, 0, 0, 0);
        gl->setSpacing(0);

        auto* btn = new QToolButton{grp};
        btn->setIcon(CadIcons::icon(iconId, 16));
        btn->setIconSize(QSize{16, 16});
        btn->setToolTip(formatRichToolTip(title, summary, details));
        btn->setCheckable(true);
        btn->setChecked(checked);
        btn->setFixedSize(24, 22);
        btn->setStyleSheet(statusBtnStyle);
        gl->addWidget(btn);

        if (outToggleBtn) {
            *outToggleBtn = btn;
        }

        if (arrowCallback) {
            auto* arrowBtn = new QToolButton{grp};
            arrowBtn->setText(QStringLiteral("▾"));
            arrowBtn->setToolTip(formatRichToolTip(title, summary, details));
            arrowBtn->setFixedSize(14, 22);
            arrowBtn->setStyleSheet(statusArrowStyle);
            connect(arrowBtn, &QToolButton::clicked, this, [grp, cb = std::move(arrowCallback)]() {
                cb(grp);
            });
            gl->addWidget(arrowBtn);
        }

        rsLayout->addWidget(grp);
        return grp;
    };

    // 1. Współrzędne (hidden by default as in Screenshot 1; toggled via ☰ -> Współrzędne)
    statusCoordsGroup_ = new QWidget{rightStatus};
    auto* coordsLayout = new QHBoxLayout{statusCoordsGroup_};
    coordsLayout->setContentsMargins(0, 0, 2, 0);
    coordsLayout->setSpacing(0);
    coordsLabel_ = new QLabel{QStringLiteral("0.0000, 0.0000, 0.0000"), statusCoordsGroup_};
    coordsLabel_->setMinimumWidth(140);
    coordsLabel_->setFixedHeight(22);
    coordsLabel_->setAlignment(Qt::AlignCenter);
    coordsLabel_->setStyleSheet(QStringLiteral(
        "background-color: #2b3038; color: #cfd4dc; border: 1px solid #3c434f;"
        " font-family: 'Consolas', monospace; font-size: 11px; padding: 0 6px;"
    ));
    coordsLayout->addWidget(coordsLabel_);
    statusCoordsGroup_->setVisible(sbShowCoords_);
    rsLayout->addWidget(statusCoordsGroup_);

    // 2. MODEL (Obszar modelu)
    statusModelGroup_ = new QWidget{rightStatus};
    auto* modelLayout = new QHBoxLayout{statusModelGroup_};
    modelLayout->setContentsMargins(0, 0, 0, 0);
    modelLayout->setSpacing(0);
    auto* modelBtn = new QToolButton{statusModelGroup_};
    statusModelOrPaperBtn_ = modelBtn;
    modelBtn->setText(QStringLiteral("MODEL"));
    modelBtn->setFixedHeight(22);
    modelBtn->setToolTip(formatRichToolTip(
        QStringLiteral("Obszar modelu lub układ"),
        QStringLiteral("Przełącza między obszarem modelu a obszarem papieru"),
        QStringLiteral("W obszarze modelu rysunek tworzony jest w skali 1:1 w jednostkach świata."),
        QStringLiteral("MODEL")
    ));
    modelBtn->setStyleSheet(QStringLiteral(
        "QToolButton {"
        "  background-color: #2b3038;"
        "  color: #dcdfe5;"
        "  border: 1px solid #3c434f;"
        "  padding: 0 7px;"
        "  font-size: 11px;"
        "}"
        "QToolButton:hover {"
        "  background-color: #38404c;"
        "  color: #ffffff;"
        "}"
    ));
    connect(modelBtn, &QToolButton::clicked, this, [this]() {
        switchToLayoutTab(activeLayoutTabIndex_ == 0 ? 1 : 0);
    });
    modelLayout->addWidget(modelBtn);
    rsLayout->addWidget(statusModelGroup_);

    // 3. Siatka (Grid - F7)
    QToolButton* gridBtn = nullptr;
    statusGridGroup_ = makeIconToggleGroup(
        CadIconId::StatusGrid,
        QStringLiteral("Wyświetlanie siatki (F7)"),
        QStringLiteral("Włącza lub wyłącza wyświetlanie siatki pomocniczej w obszarze rysunku"),
        QStringLiteral("Siatka ułatwia orientację przestrzenną oraz szacowanie odległości między obiektami."),
        true,
        nullptr,
        &gridBtn
    );
    if (gridBtn) {
        connect(gridBtn, &QToolButton::toggled, this, [this](bool checked) {
            if (canvasWidget_) {
                canvasWidget_->setGridVisible(checked);
            }
        });
    }

    // 4. Tryb skoku (Snap Mode - F9) + ▾ (Screenshot 2)
    QToolButton* snapBtn = nullptr;
    statusSnapGroup_ = makeIconToggleGroup(
        CadIconId::StatusSnapMode,
        QStringLiteral("Tryb skoku (F9)"),
        QStringLiteral("Ogranicza ruch kursora do określonych odstępów siatki lub kątów biegunowych"),
        QStringLiteral("Kliknij strzałkę obok ikony, aby wybrać Skok biegunowy, Skok siatki lub Ustawienia lokalizacji."),
        false,
        [this](QWidget* anchor) { showSnapModeMenu(anchor); },
        &snapBtn
    );
    if (snapBtn) {
        connect(snapBtn, &QToolButton::toggled, this, [this](bool checked) {
            if (canvasWidget_) {
                canvasWidget_->setGridSnapEnabled(checked);
            }
        });
    }

    // 5. Tryb orto (Ortho - F8)
    QToolButton* orthoBtn = nullptr;
    statusOrthoGroup_ = makeIconToggleGroup(
        CadIconId::StatusOrtho,
        QStringLiteral("Tryb Orto (F8)"),
        QStringLiteral("Ogranicza ruch kursora do kierunków poziomych i pionowych"),
        QStringLiteral("Wymusza rysowanie i przesuwanie obiektów wyłącznie równolegle do osi X oraz Y (0°, 90°, 180°, 270°)."),
        false,
        nullptr,
        &orthoBtn
    );
    if (orthoBtn) {
        connect(orthoBtn, &QToolButton::toggled, this, [this](bool checked) {
            if (canvasWidget_) {
                canvasWidget_->setOrthoEnabled(checked);
            }
        });
    }

    // 6. Śledzenie biegunowe (Polar Tracking - F10) + ▾ (Screenshot 3)
    QToolButton* polarBtn = nullptr;
    statusPolarGroup_ = makeIconToggleGroup(
        CadIconId::StatusPolar,
        QStringLiteral("Śledzenie biegunowe (F10)"),
        QStringLiteral("Prowadzi kursor wzdłuż określonych kątów przyrostowych"),
        QStringLiteral("Kliknij strzałkę, aby wybrać kąt przyrostowy (90°, 45°, 30°, 23°, 18°, 15°, 10°, 5°) lub Ustawienia śledzenia."),
        true,
        [this](QWidget* anchor) { showPolarTrackingMenu(anchor); },
        &polarBtn
    );
    if (polarBtn) {
        connect(polarBtn, &QToolButton::toggled, this, [this](bool checked) {
            if (canvasWidget_) {
                canvasWidget_->setPolarTrackingEnabled(checked);
            }
        });
    }

    // 7. Kreślenie izometryczne (Isometric Drafting) + ▾ (Screenshot 4)
    statusIsoGroup_ = makeIconToggleGroup(
        CadIconId::StatusIsoplaneLeft,
        QStringLiteral("Kreślenie izometryczne"),
        QStringLiteral("Włącza środowisko kreślenia izometrycznego 2D"),
        QStringLiteral("Kliknij strzałkę, aby przełączyć płaszczyznę: izopłaszczyzna, lewo / izopłaszczyzna, góra / izopłaszczyzna, prawo."),
        false,
        [this](QWidget* anchor) { showIsoDraftMenu(anchor); },
        &statusIsoDraftBtn_
    );

    // 8. Śledzenie lokalizacji względem obiektu (Object Snap Tracking - F11)
    statusOTrackGroup_ = makeIconToggleGroup(
        CadIconId::StatusOTrack,
        QStringLiteral("Śledzenie lokalizacji względem obiektu (F11)"),
        QStringLiteral("Śledzi kursor wzdłuż linii wyrównania wychodzących z punktów OSNAP"),
        QStringLiteral("Pozwala wskazywać punkty leżące na przedłużeniu lub przecięciu kierunków z istniejących wierzchołków."),
        true
    );

    // 9. Lokalizacja obiektu 2D (OSNAP - F3) + ▾ (Screenshot 5)
    QToolButton* osnapBtn = nullptr;
    statusOSnapGroup_ = makeIconToggleGroup(
        CadIconId::StatusOSnap,
        QStringLiteral("Lokalizacja obiektu 2D (F3)"),
        QStringLiteral("Przyciąga kursor do dokładnych punktów geometrycznych na obiektach 2D"),
        QStringLiteral("Kliknij strzałkę, aby wybrać aktywne tryby przyciągania (Punkt końcowy, Punkt symetrii, Środek, Punkt przecięcia, Przedłużenie i inne)."),
        true,
        [this](QWidget* anchor) { showOsnapMenu(anchor); },
        &osnapBtn
    );
    if (osnapBtn) {
        connect(osnapBtn, &QToolButton::toggled, this, [this](bool checked) {
            if (canvasWidget_) {
                canvasWidget_->setOsnapEnabled(checked);
            }
        });
    }

    // 10. Widoczność opisu (Annotation Visibility)
    statusAnnoVisGroup_ = makeIconToggleGroup(
        CadIconId::StatusAnnoVis,
        QStringLiteral("Widoczność opisu"),
        QStringLiteral("Pokazuje obiekty opisowe dla wszystkich skal lub tylko dla bieżącej skali"),
        QStringLiteral("Gdy aktywne, wyświetla wszystkie obiekty opisowe niezależnie od przypisanej im skali opisu."),
        true
    );

    // 11. Skaluj automatycznie (AutoScale)
    statusAutoScaleGroup_ = makeIconToggleGroup(
        CadIconId::StatusAutoScale,
        QStringLiteral("Skaluj automatycznie"),
        QStringLiteral("Automatycznie dodaje skale do obiektów opisowych po zmianie skali opisu"),
        QStringLiteral("Po włączeniu zmiana bieżącej skali opisu automatycznie przypisuje nową skalę wszystkim obiektom opisowym."),
        false
    );

    // 12. Skala opisu (Annotation Scale: [Icon] 1:1 ▾)
    statusAnnoScaleGroup_ = new QWidget{rightStatus};
    auto* asLayout = new QHBoxLayout{statusAnnoScaleGroup_};
    asLayout->setContentsMargins(0, 0, 0, 0);
    asLayout->setSpacing(0);
    statusAnnoScaleBtn_ = new QToolButton{statusAnnoScaleGroup_};
    statusAnnoScaleBtn_->setIcon(CadIcons::icon(CadIconId::StatusAnnoScale, 16));
    statusAnnoScaleBtn_->setIconSize(QSize{16, 16});
    statusAnnoScaleBtn_->setText(QStringLiteral(" 1:1 ▾"));
    statusAnnoScaleBtn_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    statusAnnoScaleBtn_->setFixedHeight(22);
    statusAnnoScaleBtn_->setStyleSheet(statusBtnStyle);
    statusAnnoScaleBtn_->setToolTip(formatRichToolTip(
        QStringLiteral("Skala opisu"),
        QStringLiteral("Określa skalę obiektów opisowych względem rzutni"),
        QStringLiteral("Kliknij, aby wybrać skalę rysunku z listy (np. 1:1, 1:2, 1:10, 1:50, 1:100).")
    ));
    connect(statusAnnoScaleBtn_, &QToolButton::clicked, this, [this]() {
        showAnnoScaleMenu(statusAnnoScaleGroup_);
    });
    asLayout->addWidget(statusAnnoScaleBtn_);
    rsLayout->addWidget(statusAnnoScaleGroup_);

    // 13. Przełączanie pomiędzy obszarami roboczymi ([Gear] ▾)
    statusWorkspaceGroup_ = new QWidget{rightStatus};
    auto* wsLayout = new QHBoxLayout{statusWorkspaceGroup_};
    wsLayout->setContentsMargins(0, 0, 0, 0);
    wsLayout->setSpacing(0);
    auto* wsBtn = new QToolButton{statusWorkspaceGroup_};
    wsBtn->setIcon(CadIcons::icon(CadIconId::StatusWorkspaceGear, 16));
    wsBtn->setIconSize(QSize{16, 16});
    wsBtn->setText(QStringLiteral(" ▾"));
    wsBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    wsBtn->setFixedHeight(22);
    wsBtn->setStyleSheet(statusBtnStyle);
    wsBtn->setToolTip(formatRichToolTip(
        QStringLiteral("Przełączanie pomiędzy obszarami roboczymi"),
        QStringLiteral("Zmienia aktywny obszar roboczy oraz dostęp do ustawień CUI"),
        QStringLiteral("Przełącza pomiędzy klasycznym obszarem roboczym (acad.cuix) a pozostałymi profilami.")
    ));
    connect(wsBtn, &QToolButton::clicked, this, [this]() {
        showStatusWorkspaceMenu(statusWorkspaceGroup_);
    });
    wsLayout->addWidget(wsBtn);
    rsLayout->addWidget(statusWorkspaceGroup_);

    // 14. Monitor opisu (+)
    statusAnnoMonitorGroup_ = makeIconToggleGroup(
        CadIconId::StatusAnnoMonitor,
        QStringLiteral("Monitor opisu"),
        QStringLiteral("Włącza lub wyłącza monitor zespolenia wymiarów i opisów"),
        QStringLiteral("Oznacza wymiary, które utraciły skojarzenie z geometrią obiektów."),
        false
    );

    // 15. Izoluj obiekty
    statusIsolateGroup_ = makeIconToggleGroup(
        CadIconId::StatusIsolateObjects,
        QStringLiteral("Izoluj obiekty"),
        QStringLiteral("Ukrywa lub izoluje wybrane obiekty w bieżącym widoku"),
        QStringLiteral("Pozwala tymczasowo ukryć wybrane elementy na zatłoczonym rysunku bez wyłączania całych warstw."),
        false
    );

    // 16. Wyczyść ekran (Ctrl+0)
    statusCleanScreenGroup_ = makeIconToggleGroup(
        CadIconId::StatusCleanScreen,
        QStringLiteral("Wyczyść ekran (Ctrl+0)"),
        QStringLiteral("Maksymalizuje obszar rysowania poprzez ukrycie pasków narzędzi i okien dokowanych"),
        QStringLiteral("Ponowne kliknięcie przywraca wszystkie zadokowane paski narzędzi."),
        false
    );

    // 17. Dostosowywanie (☰ at the far right - Screenshot 1!)
    auto* customizeBtn = new QToolButton{rightStatus};
    customizeBtn->setIcon(CadIcons::icon(CadIconId::StatusCustomize, 16));
    customizeBtn->setIconSize(QSize{16, 16});
    customizeBtn->setFixedSize(24, 22);
    customizeBtn->setStyleSheet(statusBtnStyle);
    customizeBtn->setToolTip(formatRichToolTip(
        QStringLiteral("Dostosowywanie"),
        QStringLiteral("Wybierz elementy wyświetlane na pasku stanu"),
        QStringLiteral("Pozwala włączać i wyłączać widoczność poszczególnych kontrolek paska stanu (Współrzędne, Siatka, Tryb skoku, OSNAP i inne).")
    ));
    connect(customizeBtn, &QToolButton::clicked, this, [this, customizeBtn]() {
        showStatusCustomizeMenu(customizeBtn);
    });
    rsLayout->addWidget(customizeBtn);

    sb->addPermanentWidget(rightStatus);
    switchToLayoutTab(0);
}

void MainWindow::registerToolAction(
    QToolBar* toolbar,
    int iconId,
    const QString& title,
    const QString& summary,
    const QString& details,
    const QString& commandName
) {
    auto* action = toolbar->addAction(
        CadIcons::icon(static_cast<CadIconId>(iconId), 20),
        title
    );
    action->setToolTip(formatRichToolTip(title, summary, details, commandName));
    connect(action, &QAction::triggered, this, [this, commandName]() {
        recordCommand(commandName);
    });
}

void MainWindow::onCursorWorldPositionChanged(double worldX, double worldY) {
    if (coordsLabel_) {
        coordsLabel_->setText(
            QStringLiteral("%1, %2, 0.0000")
                .arg(worldX, 0, 'f', 4)
                .arg(worldY, 0, 'f', 4)
        );
    }
}

void MainWindow::onCommandSubmitted(const QString& commandText) {
    QString upper = commandText.trimmed().toUpper();
    if (upper.isEmpty()) {
        if (canvasWidget_ && canvasWidget_->activeDrawTool() != ActiveDrawTool::None) {
            canvasWidget_->finishActiveTool();
            return;
        }
        if (lastCommand_.isEmpty()) {
            return;
        }
        upper = lastCommand_;
        if (commandDock_) {
            commandDock_->triggerCommand(upper);
        }
    } else {
        lastCommand_ = upper;
        recentCommands_.removeAll(upper);
        recentCommands_.prepend(upper);
    }

    if (upper == QStringLiteral("L") || upper == QStringLiteral("LINIA") || upper == QStringLiteral("LINE")) {
        if (canvasWidget_) {
            canvasWidget_->startDrawTool(ActiveDrawTool::Line);
        }
        commandDock_->appendHistory(QStringLiteral("LINIA Określ pierwszy punkt:"));
    } else if (upper == QStringLiteral("C") || upper == QStringLiteral("OKRĄG") || upper == QStringLiteral("CIRCLE")) {
        if (canvasWidget_) {
            canvasWidget_->startDrawTool(ActiveDrawTool::Circle);
        }
        commandDock_->appendHistory(QStringLiteral("OKRĄG Określ środek okręgu lub [3P/2P/Styczny]:"));
    } else if (upper == QStringLiteral("PL") || upper == QStringLiteral("PLINIA") || upper == QStringLiteral("PLINE") || upper == QStringLiteral("POLYLINE")) {
        if (canvasWidget_) {
            canvasWidget_->startDrawTool(ActiveDrawTool::Polyline);
        }
        commandDock_->appendHistory(QStringLiteral("PLINIA Określ punkt początkowy:"));
    } else if (upper == QStringLiteral("XL") || upper == QStringLiteral("PROSTA") || upper == QStringLiteral("XLINE")) {
        if (canvasWidget_) {
            canvasWidget_->startDrawTool(ActiveDrawTool::Line);
        }
        commandDock_->appendHistory(QStringLiteral("PROSTA Określ punkt lub [Pozioma/Pionowa/Kąt/Dwusieczna/Odsunięcie]:"));
    } else if (upper == QStringLiteral("RAY") || upper == QStringLiteral("PROMIEŃ")) {
        if (canvasWidget_) {
            canvasWidget_->startDrawTool(ActiveDrawTool::Line);
        }
        commandDock_->appendHistory(QStringLiteral("PROMIEŃ Określ punkt początkowy:"));
    } else if (upper == QStringLiteral("POL") || upper == QStringLiteral("WIELOBOK") || upper == QStringLiteral("POLYGON")) {
        if (canvasWidget_) {
            canvasWidget_->startDrawTool(ActiveDrawTool::Polygon);
        }
        commandDock_->appendHistory(QStringLiteral("WIELOBOK Określ środek wieloboku:"));
    } else if (upper == QStringLiteral("REC") || upper == QStringLiteral("PROSTOKĄT") || upper == QStringLiteral("RECTANG")) {
        if (canvasWidget_) {
            canvasWidget_->startDrawTool(ActiveDrawTool::Rectangle);
        }
        commandDock_->appendHistory(QStringLiteral("PROSTOKĄT Określ pierwszy narożnik:"));
    } else if (upper == QStringLiteral("A") || upper == QStringLiteral("ŁUK") || upper == QStringLiteral("ARC")) {
        if (canvasWidget_) {
            canvasWidget_->startDrawTool(ActiveDrawTool::Arc);
        }
        commandDock_->appendHistory(QStringLiteral("ŁUK Określ punkt początkowy łuku:"));
    } else if (upper == QStringLiteral("COFNIJ") || upper == QStringLiteral("U") || upper == QStringLiteral("UNDO")) {
        if (undoStack_.canUndo()) {
            const QString desc = QString::fromUtf8(undoStack_.undoDescription());
            undoStack_.undo(document_);
            if (canvasWidget_) {
                canvasWidget_->update();
            }
            commandDock_->appendHistory(
                QStringLiteral("Cofnięto: %1").arg(desc.isEmpty() ? QStringLiteral("operację") : desc)
            );
        } else {
            commandDock_->appendHistory(QStringLiteral("Brak operacji do cofnięcia."));
        }
    } else if (upper == QStringLiteral("PONÓW") || upper == QStringLiteral("REDO")) {
        if (undoStack_.canRedo()) {
            const QString desc = QString::fromUtf8(undoStack_.redoDescription());
            undoStack_.redo(document_);
            if (canvasWidget_) {
                canvasWidget_->update();
            }
            commandDock_->appendHistory(
                QStringLiteral("Ponowiono: %1").arg(desc.isEmpty() ? QStringLiteral("operację") : desc)
            );
        } else {
            commandDock_->appendHistory(QStringLiteral("Brak operacji do ponowienia."));
        }
    } else if (upper == QStringLiteral("SPL") || upper == QStringLiteral("SPLAJN") || upper == QStringLiteral("SPLINE")) {
        commandDock_->appendHistory(QStringLiteral("SPLAJN Określ pierwszy punkt lub [Metoda/Węzły/Obiekt]:"));
    } else if (upper == QStringLiteral("EL") || upper == QStringLiteral("ELIPSA") || upper == QStringLiteral("ELLIPSE")) {
        commandDock_->appendHistory(QStringLiteral("ELIPSA Określ koniec osi elipsy lub [Łuk/Środek]:"));
    } else if (upper == QStringLiteral("H") || upper == QStringLiteral("KRESKOWANIE") || upper == QStringLiteral("HATCH")) {
        commandDock_->appendHistory(QStringLiteral("KRESKOWANIE Wskaż punkt wewnętrzny lub [Wybierz obiekty/Ustawienia]:"));
    } else if (upper == QStringLiteral("M") || upper == QStringLiteral("PRZESUŃ") || upper == QStringLiteral("MOVE")) {
        if (canvasWidget_) {
            canvasWidget_->startDrawTool(ActiveDrawTool::Move);
        }
    } else if (upper == QStringLiteral("CO") || upper == QStringLiteral("KOPIUJ") || upper == QStringLiteral("COPY")) {
        if (canvasWidget_) {
            canvasWidget_->startDrawTool(ActiveDrawTool::Copy);
        }
    } else if (upper == QStringLiteral("RO") || upper == QStringLiteral("OBRÓĆ") || upper == QStringLiteral("ROTATE")) {
        if (canvasWidget_) {
            canvasWidget_->startDrawTool(ActiveDrawTool::Rotate);
        }
    } else if (upper == QStringLiteral("SC") || upper == QStringLiteral("SKALA") || upper == QStringLiteral("SCALE")) {
        if (canvasWidget_) {
            canvasWidget_->startDrawTool(ActiveDrawTool::Scale);
        }
    } else if (upper == QStringLiteral("O") || upper == QStringLiteral("ODSUNIĘCIE") || upper == QStringLiteral("OFFSET")) {
        if (canvasWidget_) {
            canvasWidget_->startDrawTool(ActiveDrawTool::Offset);
        }
    } else if (upper == QStringLiteral("MI") || upper == QStringLiteral("LUSTRO") || upper == QStringLiteral("MIRROR")) {
        if (canvasWidget_) {
            canvasWidget_->startDrawTool(ActiveDrawTool::Mirror);
        }
    } else if (upper == QStringLiteral("TR") || upper == QStringLiteral("PRZETNIJ") || upper == QStringLiteral("TRIM")) {
        commandDock_->appendHistory(QStringLiteral("PRZETNIJ Wybierz obiekt do przycięcia lub kliknij z klawiszem Shift, aby wydłużyć:"));
    } else if (upper == QStringLiteral("EX") || upper == QStringLiteral("WYDŁUŻ") || upper == QStringLiteral("EXTEND")) {
        commandDock_->appendHistory(QStringLiteral("WYDŁUŻ Wybierz obiekt do wydłużenia lub kliknij z klawiszem Shift, aby przyciąć:"));
    } else if (upper == QStringLiteral("F") || upper == QStringLiteral("ZAOKRĄGL") || upper == QStringLiteral("FILLET")) {
        commandDock_->appendHistory(QStringLiteral("ZAOKRĄGL Wybierz pierwszy obiekt lub [Cofnij/Polilinia/Promień/Przetnij/Wiele]:"));
    } else if (upper == QStringLiteral("CHA") || upper == QStringLiteral("FAZUJ") || upper == QStringLiteral("CHAMFER")) {
        commandDock_->appendHistory(QStringLiteral("FAZUJ Wybierz pierwszą linię lub [Cofnij/Polilinia/Odległość/Kąt/Przetnij/Metoda/Wiele]:"));
    } else if (upper == QStringLiteral("E") || upper == QStringLiteral("WYMAŻ") || upper == QStringLiteral("USUŃ") || upper == QStringLiteral("ERASE")) {
        if (canvasWidget_) {
            canvasWidget_->eraseSelection();
        }
    } else if (upper == QStringLiteral("X") || upper == QStringLiteral("ROZBIJ") || upper == QStringLiteral("EXPLODE")) {
        if (canvasWidget_) {
            canvasWidget_->explodeSelection();
        }
    } else if (upper == QStringLiteral("WYBIERZWSZYSTKO") || upper == QStringLiteral("SELECTALL")) {
        if (canvasWidget_) {
            canvasWidget_->selectAll();
        }
    } else if (upper == QStringLiteral("DIM") || upper == QStringLiteral("WYMIAR") || upper == QStringLiteral("DLI") || upper == QStringLiteral("WYMZESP")) {
        commandDock_->appendHistory(QStringLiteral("WYMIAR Wybierz obiekty lub określ początek pierwszej linii pomocniczej:"));
    } else if (upper == QStringLiteral("GRID") || upper == QStringLiteral("SIATKA")) {
        if (canvasWidget_) {
            const bool next = !canvasWidget_->isGridVisible();
            canvasWidget_->setGridVisible(next);
            commandDock_->appendHistory(
                next ? QStringLiteral("Siatka: WŁĄCZONA") : QStringLiteral("Siatka: WYŁĄCZONA")
            );
        }
    } else if (upper == QStringLiteral("Z") || upper == QStringLiteral("ZE") || upper == QStringLiteral("ZOOM")) {
        if (canvasWidget_) {
            canvasWidget_->zoomExtents();
            commandDock_->appendHistory(QStringLiteral("Zoom Zakres wykonany."));
        }
    } else if (upper == QStringLiteral("P") || upper == QStringLiteral("PAN")) {
        commandDock_->appendHistory(QStringLiteral("PAN Naciśnij i przeciągnij środkowym przyciskiem myszy (scrollem), aby przesunąć widok."));
    } else {
        commandDock_->appendHistory(
            QStringLiteral("Polecenie \"%1\" zostało wywołane.").arg(upper)
        );
    }
}

} // namespace opencad2d::ui
