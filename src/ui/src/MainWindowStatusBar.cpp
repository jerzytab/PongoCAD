// MainWindow: status bar and its popup menus.

#include <microcad/ui/MainWindow.hpp>

#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/CommandLineDock.hpp>
#include <microcad/ui/ObjectSnapDialog.hpp>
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
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include "AskScale.hpp"
#include "MainWindowShared.hpp"
#include "Translated.hpp"
#include "OsnapModes.hpp"

namespace microcad::ui {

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
        "  background-color: #3574f0;"
        "}"
    ));

    auto* layout = new QHBoxLayout{rowBtn};
    layout->setContentsMargins(6, 0, 12, 0);
    layout->setSpacing(3);

    auto* checkLbl = new QLabel{initialChecked ? QStringLiteral("✓") : QString{}, rowBtn};
    checkLbl->setFixedWidth(12);
    checkLbl->setAlignment(Qt::AlignCenter);
    checkLbl->setStyleSheet(QStringLiteral(
        "color: #dfe1e5; font-size: 12px; font-weight: bold; background: transparent; border: none;"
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
    closeWithButton(menu, *anchor);
    const QPoint topLeftGlobal = anchor->mapToGlobal(QPoint{0, 0});
    int x = topLeftGlobal.x();
    if (alignRightEdge) {
        x = topLeftGlobal.x() + anchor->width() - hint.width();
    }
    const int y = topLeftGlobal.y() - hint.height();
    menu.exec(QPoint{x, y});
}

} // namespace

void MainWindow::showPolarTrackingMenu(QWidget* anchor) {
    // Screenshot 3: Polar Tracking dropdown (90, 180, 270, 360... through 5, 10, 15, 20... + Tracking Settings...)
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());

    for (const int step : kPolarSteps) {
        const QString lead = QString::number(step);
        const QString rest = QStringLiteral(", %1, %2, %3...").arg(2 * step).arg(3 * step).arg(4 * step);
        const QString html = QStringLiteral(
            "<span style='color:#ffffff; font-weight:600;'>%1</span>"
            "<span style='color:#b4b8bf;'>%2</span>"
        ).arg(lead, rest);

        addDarkStatusMenuRow(
            &menu,
            html,
            std::lround(canvasWidget_->polarStepDegrees()) == step,
            std::nullopt,
            false,
            26,
            195,
            [this, &menu, step, lead](QLabel*) {
                canvasWidget_->setPolarStepDegrees(step);
                menu.close();
                appendHistory(tl("Polar tracking: every %1°").arg(lead));
            }
        );
    }


    execPopupAboveButton(menu, anchor, false);
}

void MainWindow::showIsoDraftMenu(QWidget* anchor) {
    // Screenshot 4: Isometric Drafting dropdown (isoplane, left / top / right)
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());

    struct IsoItem {
        CadIconId icon;
        const char* label;
        const char* cmd;
    };
    constexpr IsoItem kIsoItems[] = {
        {CadIconId::StatusIsoplaneLeft, "isoplane, left", "ISOPLANELEFT"},
        {CadIconId::StatusIsoplaneTop, "isoplane, top", "ISOPLANETOP"},
        {CadIconId::StatusIsoplaneRight, "isoplane, right", "ISOPLANERIGHT"},
    };

    for (int i = 0; i < 3; ++i) {
        addDarkStatusMenuRow(
            &menu,
            tl(kIsoItems[i].label),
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
    if (!canvasWidget_) {
        return;
    }
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());

    // The canvas' SnapSettings are the only copy of the OSNAP modes.
    for (const auto& entry : kOsnapModes) {
        const auto flag = entry.flag;
        const QString labelStr = tl(entry.label);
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
            }
        );
    }
    menu.addSeparator();
    bool settings = false;
    addDarkStatusMenuRow(&menu, tl("Object Snap Settings..."), false, std::nullopt, true, 26, 285, [&menu, &settings](QLabel*) {
        settings = true;
        menu.close();
    });
    execPopupAboveButton(menu, anchor, false);
    if (settings) {
        openObjectSnap();
    }
}

void MainWindow::showSnapOnceMenu(const QPoint& globalPos) {
    auto* menu = new QMenu{this};
    menu->setObjectName(QStringLiteral("snapOnce"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    const auto add = [&](tools::SnapFlag flag) {
        const auto word = QString::fromStdString(tools::wordOfSnap(flag));
        auto* action = menu->addAction(osnapLabel(flag) + QLatin1Char('\t') + word, this, [this, flag] { canvasWidget_->snapOnce(flag); });
        action->setEnabled(canvasWidget_->canSnapOnce(flag));
        return action;
    };
    for (const auto& mode : kOsnapModes) {
        auto* action = add(mode.flag);
        action->setIcon(CadIcons::icon(mode.icon, 16));
        action->setIconVisibleInMenu(true);
    }
    add(nullptr);
    menu->addSeparator();
    menu->addAction(tl("Object Snap Settings..."), this, &MainWindow::openObjectSnap);
    menu->popup(globalPos);
}

void MainWindow::openObjectSnap() {
    ObjectSnapDialog dialog{canvasWidget_->snapSettings(), this};
    if (dialog.exec() == QDialog::Accepted) {
        canvasWidget_->setSnapSettings(dialog.settings());
    }
}

void MainWindow::showAnnoScaleMenu(QWidget* anchor) {
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());
    const double current = document_.annotation().scale;
    std::vector<double> scales{std::from_range, core::model::standardScales()};
    if (std::ranges::none_of(scales, [&](double s) { return core::geometry::isSameScale(s, current); })) {
        scales.push_back(current);
        std::ranges::sort(scales, std::greater{});
    }
    std::optional<double> chosen;
    bool other = false;
    for (const double scale : scales) {
        addDarkStatusMenuRow(
            &menu, QString::fromStdString(core::model::scaleText(scale)), core::geometry::isSameScale(scale, current), std::nullopt, false,
            24, 150, [&menu, &chosen, scale](QLabel*) {
                chosen = scale;
                menu.close();
            }
        );
    }
    menu.addSeparator();
    addDarkStatusMenuRow(&menu, tl("Custom..."), false, std::nullopt, false, 24, 150, [&menu, &other](QLabel*) {
        other = true;
        menu.close();
    });
    execPopupAboveButton(menu, anchor, false);
    if (other) {
        chosen = askScale(this);
    }
    if (chosen) {
        setAnnotationScale(*chosen);
    }
}

void MainWindow::showStatusWorkspaceMenu(QWidget* anchor) {
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());

    const QStringList workspaces{
        tl("Drafting & Annotation"),
        tl("3D Basics"),
        tl("3D Modeling"),
        QStringLiteral("MicroCAD 2D")
    };
    for (const QString& ws : workspaces) {
        addDarkStatusMenuRow(
            &menu,
            ws,
            ws == QStringLiteral("MicroCAD 2D"),
            std::nullopt,
            false,
            24,
            230,
            [this, &menu](QLabel*) {
                menu.close();
                recordCommand(QStringLiteral("WORKSPACE"));
            }
        );
    }
    menu.addSeparator();
    addDarkStatusMenuRow(
        &menu,
        tl("Save Current As..."),
        false,
        std::nullopt,
        false,
        24,
        230,
        [this, &menu](QLabel*) {
            menu.close();
            recordCommand(QStringLiteral("WSSAVE"));
        }
    );
    addDarkStatusMenuRow(
        &menu,
        tl("Workspace Settings..."),
        false,
        std::nullopt,
        false,
        24,
        230,
        [this, &menu](QLabel*) {
            menu.close();
            recordCommand(QStringLiteral("WSSETTINGS"));
        }
    );
    addDarkStatusMenuRow(
        &menu,
        tl("Customize..."),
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
            [this, statePtr, targetGroup](QLabel* checkLbl) {
                *statePtr = !(*statePtr);
                checkLbl->setText(*statePtr ? QStringLiteral("✓") : QString{});
                if (targetGroup) {
                    targetGroup->setVisible(*statePtr);
                }
                refreshAnnotation(); // its controls are not for sheets
            }
        );
    };

    addToggle(tl("Coordinates"), &sbShowCoords_, statusCoordsGroup_);
    menu.addSeparator();
    addToggle(tl("Model Space"), &sbShowModelSpace_, statusModelGroup_);
    menu.addSeparator();
    addToggle(tl("Grid"), &sbShowGrid_, statusGridGroup_);
    addToggle(tl("Snap Mode"), &sbShowSnap_, statusSnapGroup_);
    menu.addSeparator();
    addToggle(tl("Ortho Mode"), &sbShowOrtho_, statusOrthoGroup_);
    addToggle(tl("Polar Tracking"), &sbShowPolar_, statusPolarGroup_);
    addToggle(tl("Object Snap Tracking"), &sbShowOTrack_, statusOTrackGroup_);
    addToggle(tl("2D Object Snap"), &sbShowOSnap2D_, statusOSnapGroup_);
    addToggle(tl("Lineweight"), &sbShowLineweight_, statusLineweightGroup_);
    menu.addSeparator();
    addToggle(tl("Annotation Visibility"), &sbShowAnnoVis_, statusAnnoVisGroup_);
    addToggle(tl("Add Scales Automatically"), &sbShowAutoScale_, statusAutoScaleGroup_);
    addToggle(tl("Annotation Scale"), &sbShowAnnoScale_, statusAnnoScaleGroup_);

    execPopupAboveButton(menu, anchor, true);
}


void MainWindow::setupStatusBar() {
    auto* sb = statusBar();
    sb->setSizeGripEnabled(true);

    // Bottom-left: ☰ | Model / Layout1 / Layout2 / + (with dark popup menu as in Screenshot 1!)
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
    hamburgerBtn->setToolTip(tl("Model and Layout tab options"));
    hamburgerBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; color: #3574f0; border: none; padding: 0 6px; font-size: 13px; font-weight: bold; }"
        "QToolButton:hover { color: #548af7; }"
    ));
    connect(hamburgerBtn, &QToolButton::clicked, this, [this, hamburgerBtn]() {
        showLayoutTabsMenu(hamburgerBtn->mapToGlobal(QPoint{0, -310}), hamburgerBtn);
    });
    ltLayout->addWidget(hamburgerBtn);

    auto* tabs = new QWidget{layoutTabsWidget};
    layoutTabsRow_ = new QHBoxLayout{tabs};
    layoutTabsRow_->setContentsMargins(0, 0, 0, 0);
    layoutTabsRow_->setSpacing(2);
    ltLayout->addWidget(tabs);

    auto* addTab = new QToolButton{layoutTabsWidget};
    addTab->setObjectName(QStringLiteral("addLayoutTab"));
    addTab->setText(QStringLiteral("+"));
    addTab->setFixedHeight(22);
    addTab->setCursor(Qt::PointingHandCursor);
    addTab->setToolTip(tl("New Layout"));
    addTab->setStyleSheet(QStringLiteral(
        "QToolButton { background-color: transparent; color: #ced0d6; border: none; padding: 0 8px; font-size: 11px; }"
        "QToolButton:hover { color: #ffffff; background-color: #393b40; }"
    ));
    connect(addTab, &QToolButton::clicked, this, [this] { recordCommand(QStringLiteral("LAYOUT")); });
    ltLayout->addWidget(addTab);

    sb->addWidget(layoutTabsWidget);

    auto* rightStatus = new QWidget{sb};
    auto* rsLayout = new QHBoxLayout{rightStatus};
    rsLayout->setContentsMargins(4, 1, 2, 1);
    rsLayout->setSpacing(1);

    // JetBrains status bar widgets: flat, rounded hover, muted "selected" fill when on.
    const QString statusBtnStyle = QStringLiteral(
        "QToolButton {"
        "  background-color: transparent;"
        "  color: #ced0d6;"
        "  border: none;"
        "  border-radius: 4px;"
        "  padding: 0 5px;"
        "  font-size: 11px;"
        "}"
        "QToolButton:checked {"
        "  background-color: #2e436e;"
        "  color: #dfe1e5;"
        "}"
        "QToolButton:hover {"
        "  background-color: #393b40;"
        "}"
        "QToolButton:checked:hover {"
        "  background-color: #35538f;"
        "}"
    );

    const QString statusArrowStyle = QStringLiteral(
        "QToolButton {"
        "  background-color: transparent;"
        "  color: #ced0d6;"
        "  border: none;"
        "  border-radius: 4px;"
        "  padding: 0 2px;"
        "  font-size: 9px;"
        "}"
        "QToolButton:hover {"
        "  background-color: #393b40;"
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

    // 1. Coordinates (hidden by default as in Screenshot 1; toggled via ☰ -> Coordinates)
    statusCoordsGroup_ = new QWidget{rightStatus};
    auto* coordsLayout = new QHBoxLayout{statusCoordsGroup_};
    coordsLayout->setContentsMargins(0, 0, 2, 0);
    coordsLayout->setSpacing(0);
    coordsLabel_ = new QLabel{QStringLiteral("0.0000, 0.0000, 0.0000"), statusCoordsGroup_};
    coordsLabel_->setMinimumWidth(140);
    coordsLabel_->setFixedHeight(22);
    coordsLabel_->setAlignment(Qt::AlignCenter);
    coordsLabel_->setStyleSheet(QStringLiteral(
        "background-color: #2b2d30; color: #ced0d6; border: 1px solid #43454a;"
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
        tl("Model or layout space"),
        tl("Switches between model space and paper space"),
        tl("In model space the drawing is made at 1:1 in world units."),
        QStringLiteral("MODEL")
    ));
    modelBtn->setStyleSheet(QStringLiteral(
        "QToolButton {"
        "  background-color: #2b2d30;"
        "  color: #dfe1e5;"
        "  border: 1px solid #43454a;"
        "  padding: 0 7px;"
        "  font-size: 11px;"
        "}"
        "QToolButton:hover {"
        "  background-color: #43454a;"
        "  color: #ffffff;"
        "}"
    ));
    connect(modelBtn, &QToolButton::clicked, this, [this]() {
        if (activeLayoutTabIndex_ == 0 && document_.layouts().empty()) {
            recordCommand(QStringLiteral("LAYOUT"));
        } else {
            switchToLayoutTab(activeLayoutTabIndex_ == 0 ? 1 : 0);
        }
    });
    modelLayout->addWidget(modelBtn);
    rsLayout->addWidget(statusModelGroup_);

    // 3. Siatka (Grid)
    QToolButton* gridBtn = nullptr;
    statusGridGroup_ = makeIconToggleGroup(
        CadIconId::StatusGrid,
        tl("Grid Display"),
        tl("Turns the grid in the drawing area on or off"),
        tl("The grid helps you find your way around and judge distances between objects."),
        true,
        nullptr,
        &gridBtn
    );
    if (gridBtn) {
        addStatusToggle(gridBtn, QStringLiteral("mode.grid"), tl("Grid Display"), [](const auto& p) { return p.grid; });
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
        tl("Snap Mode"),
        tl("Limits cursor movement to set intervals of the grid or polar angles"),
        tl("The cursor jumps from one grid node to another."),
        false,
        nullptr,
        &snapBtn
    );
    if (snapBtn) {
        addStatusToggle(snapBtn, QStringLiteral("mode.snap"), tl("Snap Mode"), [](const auto& p) { return p.snap.gridSnapEnabled; });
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
        tl("Ortho Mode"),
        tl("Limits cursor movement to the horizontal and vertical directions"),
        tl("Objects are drawn and moved only parallel to the X and Y axes (0°, 90°, 180°, 270°)."),
        false,
        nullptr,
        &orthoBtn
    );
    if (orthoBtn) {
        addStatusToggle(orthoBtn, QStringLiteral("mode.ortho"), tl("Ortho Mode"), [](const auto& p) { return p.ortho; });
        connect(orthoBtn, &QToolButton::toggled, this, [this](bool checked) {
            if (canvasWidget_) {
                canvasWidget_->setOrthoEnabled(checked);
            }
        });
    }

    // 6. Polar Tracking (F10) + ▾ (Screenshot 3)
    QToolButton* polarBtn = nullptr;
    statusPolarGroup_ = makeIconToggleGroup(
        CadIconId::StatusPolar,
        tl("Polar Tracking"),
        tl("Guides the cursor along set angle increments"),
        tl("Click the arrow to choose the increment (90°, 45°, 30°, 23°, 18°, 15°, 10°, 5°) or the tracking settings."),
        true,
        [this](QWidget* anchor) { showPolarTrackingMenu(anchor); },
        &polarBtn
    );
    if (polarBtn) {
        addStatusToggle(polarBtn, QStringLiteral("mode.polar"), tl("Polar Tracking"), [](const auto& p) { return p.polar; });
        connect(polarBtn, &QToolButton::toggled, this, [this](bool checked) {
            if (canvasWidget_) {
                canvasWidget_->setPolarTrackingEnabled(checked);
            }
        });
    }

    // 7. Isometric Drafting + ▾ (Screenshot 4)
    statusIsoGroup_ = makeIconToggleGroup(
        CadIconId::StatusIsoplaneLeft,
        tl("Isometric Drafting"),
        tl("Turns on 2D isometric drafting"),
        tl("Click the arrow to switch the plane: isoplane left / isoplane top / isoplane right."),
        false,
        [this](QWidget* anchor) { showIsoDraftMenu(anchor); },
        &statusIsoDraftBtn_
    );

    // 8. Object Snap Tracking (F11)
    QToolButton* otrackBtn = nullptr;
    statusOTrackGroup_ = makeIconToggleGroup(
        CadIconId::StatusOTrack,
        tl("Object Snap Tracking"),
        tl("Tracks the cursor along alignment lines from OSNAP points"),
        tl(
            "Hold the cursor on an OSNAP point for half a second to acquire it (green cross); then horizontal, "
            "vertical or polar-angle lines from that point guide the cursor. Holding it there again releases the "
            "point."),
        true,
        nullptr,
        &otrackBtn
    );
    if (otrackBtn) {
        addStatusToggle(otrackBtn, QStringLiteral("mode.tracking"), tl("Object Snap Tracking"), [](const auto& p) { return p.tracking; });
        connect(otrackBtn, &QToolButton::toggled, this, [this](bool checked) {
            if (canvasWidget_) {
                canvasWidget_->setObjectTrackingEnabled(checked);
            }
        });
    }

    // 9. Lokalizacja obiektu 2D (OSNAP - F3) + ▾ (Screenshot 5)
    QToolButton* osnapBtn = nullptr;
    statusOSnapGroup_ = makeIconToggleGroup(
        CadIconId::StatusOSnap,
        tl("2D Object Snap"),
        tl("Snaps the cursor to exact geometric points on 2D objects"),
        tl("Click the arrow to choose the active snap modes (Endpoint, Midpoint, Center, Intersection, Extension and others)."),
        true,
        [this](QWidget* anchor) { showOsnapMenu(anchor); },
        &osnapBtn
    );
    if (osnapBtn) {
        addStatusToggle(osnapBtn, QStringLiteral("mode.osnap"), tl("2D Object Snap"), [](const auto& p) { return p.snap.osnapEnabled; });
        connect(osnapBtn, &QToolButton::toggled, this, [this](bool checked) {
            if (canvasWidget_) {
                canvasWidget_->setOsnapEnabled(checked);
            }
        });
    }

    // 10. Lineweight (LWDISPLAY)
    statusLineweightGroup_ = makeIconToggleGroup(
        CadIconId::PropLineweightDefault,
        tl("Lineweight"),
        tl("Shows or hides lineweights on screen"),
        tl("The width on screen does not depend on the zoom. Lines up to 0.25 mm are always one pixel wide."),
        true,
        nullptr,
        &lineweightButton_
    );
    if (lineweightButton_) {
        addStatusToggle(lineweightButton_, QStringLiteral("mode.lineweight"), tl("Lineweight"), [](const auto& p) { return p.lineweights; });
        connect(lineweightButton_, &QToolButton::toggled, this, [this](bool checked) {
            if (canvasWidget_) {
                canvasWidget_->setLineweightsShown(checked);
            }
        });
    }

    // 11. Annotation Visibility
    statusAnnoVisGroup_ = makeIconToggleGroup(
        CadIconId::StatusAnnoVis,
        tl("Annotation Visibility"),
        tl("Shows annotative objects for all scales or only for the current scale"),
        tl("When active, shows all annotative objects whatever annotation scale they have."),
        true, nullptr, &annoVisButton_
    );
    annoVisButton_->setObjectName(QStringLiteral("annoAllVisible"));
    connect(annoVisButton_, &QToolButton::clicked, this, [this] { recordCommand(QStringLiteral("ANNOALLVISIBLE")); });

    // 12. Skaluj automatycznie (AutoScale)
    statusAutoScaleGroup_ = makeIconToggleGroup(
        CadIconId::StatusAutoScale,
        tl("Add Scales Automatically"),
        tl("Adds scales to annotative objects when the annotation scale changes"),
        tl("When on, a change of the current annotation scale gives the new scale to all annotative objects."),
        false, nullptr, &autoScaleButton_
    );
    autoScaleButton_->setObjectName(QStringLiteral("annoAutoScale"));
    connect(autoScaleButton_, &QToolButton::clicked, this, [this] { recordCommand(QStringLiteral("ANNOAUTOSCALE")); });

    // 13. Skala opisu (Annotation Scale: [Icon] 1:1 ▾)
    statusAnnoScaleGroup_ = new QWidget{rightStatus};
    auto* asLayout = new QHBoxLayout{statusAnnoScaleGroup_};
    asLayout->setContentsMargins(0, 0, 0, 0);
    asLayout->setSpacing(0);
    statusAnnoScaleBtn_ = new QToolButton{statusAnnoScaleGroup_};
    statusAnnoScaleBtn_->setObjectName(QStringLiteral("annoScale"));
    statusAnnoScaleBtn_->setIcon(CadIcons::icon(CadIconId::StatusAnnoScale, 16));
    statusAnnoScaleBtn_->setIconSize(QSize{16, 16});
    statusAnnoScaleBtn_->setText(QStringLiteral(" 1:1 ▾"));
    statusAnnoScaleBtn_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    statusAnnoScaleBtn_->setFixedHeight(22);
    statusAnnoScaleBtn_->setStyleSheet(statusBtnStyle);
    statusAnnoScaleBtn_->setToolTip(formatRichToolTip(
        tl("Annotation Scale"),
        tl("Sets the scale of annotative objects relative to the viewport"),
        tl("Click to choose the drawing scale from a list (e.g. 1:1, 1:2, 1:10, 1:50, 1:100).")
    ));
    connect(statusAnnoScaleBtn_, &QToolButton::clicked, this, [this]() {
        showAnnoScaleMenu(statusAnnoScaleGroup_);
    });
    asLayout->addWidget(statusAnnoScaleBtn_);
    rsLayout->addWidget(statusAnnoScaleGroup_);

    // 14. Workspace Switching ([Gear] ▾)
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
        tl("Workspace Switching"),
        tl("Changes the active workspace and gives access to the CUI settings"),
        tl("The MicroCAD 2D workspace.")
    ));
    connect(wsBtn, &QToolButton::clicked, this, [this]() {
        showStatusWorkspaceMenu(statusWorkspaceGroup_);
    });
    wsLayout->addWidget(wsBtn);
    rsLayout->addWidget(statusWorkspaceGroup_);

    // 15. Monitor opisu (+)
    statusAnnoMonitorGroup_ = makeIconToggleGroup(
        CadIconId::StatusAnnoMonitor,
        tl("Annotation Monitor"),
        tl("Turns the monitor of dimension and annotation associativity on or off"),
        tl("Marks dimensions that are no longer tied to the geometry of objects."),
        false
    );

    // 16. Izoluj obiekty
    statusIsolateGroup_ = makeIconToggleGroup(
        CadIconId::StatusIsolateObjects,
        tl("Isolate Objects"),
        tl("Hides or isolates the selected objects in the current view"),
        tl("Lets you hide selected items in a crowded drawing for a while without turning whole layers off."),
        false
    );

    // 17. Clean Screen
    statusCleanScreenGroup_ = makeIconToggleGroup(
        CadIconId::StatusCleanScreen,
        tl("Clean Screen"),
        tl("Enlarges the drawing area by hiding toolbars and docked windows"),
        tl("Clicking again brings all docked toolbars back."),
        false
    );

    // 18. Dostosowywanie (☰ at the far right - Screenshot 1!)
    auto* customizeBtn = new QToolButton{rightStatus};
    customizeBtn->setIcon(CadIcons::icon(CadIconId::StatusCustomize, 16));
    customizeBtn->setIconSize(QSize{16, 16});
    customizeBtn->setFixedSize(24, 22);
    customizeBtn->setStyleSheet(statusBtnStyle);
    customizeBtn->setToolTip(formatRichToolTip(
        tl("Customization"),
        tl("Choose the items shown on the status bar"),
        tl("Lets you show and hide the controls of the status bar (Coordinates, Grid, Snap Mode, OSNAP and others).")
    ));
    connect(customizeBtn, &QToolButton::clicked, this, [this, customizeBtn]() {
        showStatusCustomizeMenu(customizeBtn);
    });
    rsLayout->addWidget(customizeBtn);

    // Not implemented yet (isometric drafting, workspaces, isolate):
    // hidden rather than shown as dead switches.
    for (QWidget* notYet : {statusIsoGroup_, statusWorkspaceGroup_, statusAnnoMonitorGroup_,
                            statusIsolateGroup_, statusCleanScreenGroup_}) {
        if (notYet != nullptr) {
            notYet->setVisible(false);
        }
    }

    sb->addPermanentWidget(rightStatus);
    refreshLayoutTabs();
}


} // namespace microcad::ui
