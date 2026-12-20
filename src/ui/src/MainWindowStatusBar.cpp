// MainWindow: status bar and its popup menus.

#include <opencad2d/ui/MainWindow.hpp>

#include <opencad2d/ui/CadIcons.hpp>
#include <opencad2d/ui/CanvasWidget.hpp>
#include <opencad2d/ui/CommandLineDock.hpp>
#include <opencad2d/ui/Theme.hpp>
#include <opencad2d/tools/CommandCatalog.hpp>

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

#include "MainWindowShared.hpp"

namespace opencad2d::ui {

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
    if (!canvasWidget_) {
        return;
    }
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());

    // The canvas' SnapSettings are the only copy of the OSNAP modes.
    using Flag = bool core::snap::SnapSettings::*;
    struct OsnapEntry {
        CadIconId icon;
        const char* label;
        Flag flag;
    };
    const OsnapEntry entries[] = {
        {CadIconId::OsnapEndpoint, "Punkt końcowy", &core::snap::SnapSettings::endpoint},
        {CadIconId::OsnapMidpoint, "Punkt symetrii", &core::snap::SnapSettings::midpoint},
        {CadIconId::OsnapCenter, "Środek", &core::snap::SnapSettings::center},
        {CadIconId::OsnapGeometricCenter, "Środek geometryczny", &core::snap::SnapSettings::geomCenter},
        {CadIconId::OsnapNode, "Punkt", &core::snap::SnapSettings::node},
        {CadIconId::OsnapQuadrant, "Kwadrant", &core::snap::SnapSettings::quadrant},
        {CadIconId::OsnapIntersection, "Punkt przecięcia", &core::snap::SnapSettings::intersection},
        {CadIconId::OsnapExtension, "Przedłużenie", &core::snap::SnapSettings::extension},
        {CadIconId::OsnapInsertion, "Punkt wstawienia", &core::snap::SnapSettings::insertion},
        {CadIconId::OsnapPerpendicular, "Prostopadle", &core::snap::SnapSettings::perpendicular},
        {CadIconId::OsnapTangent, "Styczna", &core::snap::SnapSettings::tangent},
        {CadIconId::OsnapNearest, "Najbliższy punkt", &core::snap::SnapSettings::nearest},
        {CadIconId::OsnapApparentIntersection, "Pozorne przecięcie", &core::snap::SnapSettings::apparentIntersection},
        {CadIconId::OsnapParallel, "Równolegle", &core::snap::SnapSettings::parallel},
    };

    for (const auto& entry : entries) {
        const Flag flag = entry.flag;
        const QString labelStr = QString::fromUtf8(entry.label);
        addDarkStatusMenuRow(
            &menu,
            labelStr,
            canvasWidget_->snapSettings().*flag,
            entry.icon,
            true,
            26,
            285,
            [this, flag, labelStr](QLabel* checkLbl) {
                auto settings = canvasWidget_->snapSettings();
                settings.*flag = !(settings.*flag);
                canvasWidget_->setSnapSettings(settings);
                checkLbl->setText(settings.*flag ? QStringLiteral("✓") : QString{});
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


} // namespace opencad2d::ui
