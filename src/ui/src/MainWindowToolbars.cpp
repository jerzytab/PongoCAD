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
        QStringLiteral("Wyświetla pomoc programu MicroCAD"),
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
    textStyleCombo_->setToolTip(formatRichToolTip(
        QStringLiteral("Sterowanie stylem tekstu"),
        QStringLiteral("Ustawia bieżący styl dla nowo tworzonego tekstu"),
        QStringLiteral("Wybierz styl z listy, aby zmienić domyślny wygląd opisów tekstowych.")
    ));
    stylesToolbar_->addWidget(textStyleCombo_);
    // Items come from the document: refreshTextStyles().
    connect(textStyleCombo_, &QComboBox::textActivated, this, &MainWindow::applyTextStyle);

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
    dimStyleCombo_->setToolTip(formatRichToolTip(
        QStringLiteral("Sterowanie stylem wymiarowania"),
        QStringLiteral("Określa bieżący styl dla nowych wymiarów technicznych"),
        QStringLiteral("Domyślny styl ISO-25 odpowiada normom rysunku technicznego metrycznego.")
    ));
    stylesToolbar_->addWidget(dimStyleCombo_);
    // Items come from the document: refreshDimensionStyles().
    connect(dimStyleCombo_, &QComboBox::textActivated, this, &MainWindow::applyDimensionStyle);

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
    tableStyleCombo_->setToolTip(formatRichToolTip(
        QStringLiteral("Sterowanie stylem tabeli"),
        QStringLiteral("Określa bieżący styl nowych tabel i zmienia styl zaznaczonych"),
        QStringLiteral("Style tworzy się i zmienia poleceniem STYLTABELI.")
    ));
    stylesToolbar_->addWidget(tableStyleCombo_);
    // Items come from the document: refreshTableStyles().
    connect(tableStyleCombo_, &QComboBox::textActivated, this, &MainWindow::applyTableStyle);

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
        QStringLiteral("MicroCAD 2D")
    });
    workspaceCombo_->setToolTip(formatRichToolTip(
        QStringLiteral("Przełączanie obszarów roboczych"),
        QStringLiteral("Zmienia układ pasków narzędzi, menu i palet dokowalnych"),
        QStringLiteral("Zapisywanie własnych obszarów roboczych pojawi się w kolejnych wersjach.")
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
        drawOrderToolbar_, static_cast<int>(CadIconId::OrderFront),
        QStringLiteral("Przesuń na wierzch"),
        QStringLiteral("Zmienia porządek rysowania obiektów, przesuwając wybrane elementy na pierwszy plan"),
        QStringLiteral("Wybrane obiekty będą wyświetlane i drukowane przed pozostałymi nakładającymi się obiektami."),
        QStringLiteral("NAWIERZCH")
    );
    if (auto* button = qobject_cast<QToolButton*>(drawOrderToolbar_->widgetForAction(drawOrderToolbar_->actions().constLast()))) {
        auto* menu = new QMenu{button};
        addDrawOrderActions(menu);
        button->setMenu(menu);
        button->setPopupMode(QToolButton::MenuButtonPopup);
    }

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

    layerCombo_ = new LayerCombo{layersToolbar_};
    layerCombo_->setFixedWidth(272);
    // Items are filled from the document by refreshLayerControls().
    layerCombo_->setToolTip(formatRichToolTip(
        QStringLiteral("Sterowanie warstwami"),
        QStringLiteral("Ustawia bieżącą warstwę rysunku i prezentuje jej stan"),
        QStringLiteral("Wszystkie nowo rysowane obiekty są umieszczane na bieżącej warstwie. Na rozwiniętej liście kliknij żarówkę, słońce lub kłódkę, aby wyłączyć, zamrozić lub zablokować warstwy. Ikona ramki ze słońcem zamraża warstwę tylko w bieżącej rzutni na arkuszu. Zmiany wejdą po zamknięciu listy.")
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
        QStringLiteral("Sterowanie rodzajem linii"),
        QStringLiteral("Określa wzór linii (ciągła, kreskowa, osiowa) dla obiektów"),
        QStringLiteral("Domyślne ustawienie JakWarstwa pobiera rodzaj linii z definicji bieżącej warstwy.")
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
        QStringLiteral("Sterowanie szerokością linii"),
        QStringLiteral("Ustawia grubość linii na wydruku oraz na ekranie"),
        QStringLiteral("Wybierz grubość zgodną z normą ISO (np. 0.18 mm dla linii cienkich, 0.50 mm dla linii konturowych grubych).")
    ));
    fillLineweightCombo(lineweightCombo_);
    connect(lineweightCombo_, &QComboBox::activated, this, [this](int index) {
        applyCurrentLineweight(lineweightOfItem(lineweightCombo_, index));
    });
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
        QStringLiteral("Otacza zmienione miejsce na rysunku. Podaj dwa narożniki, punkty wielokąta albo wskaż obiekt, który ma stać się chmurką."),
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
        QStringLiteral("PUNKTYWIELE")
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
        QStringLiteral("Tworzy dwukolorowe wypełnienie gradientowe wewnątrz wskazanej obwiedni."),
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
        QStringLiteral("Tworzy fazę o podanych odległościach od narożnika. Działa na liniach, łukach i narożnikach polilinii; na łuku odległość liczy się wzdłuż niego."),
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


} // namespace microcad::ui
