// MainWindow: start page, recent files and document tab previews.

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
} // namespace opencad2d::ui
