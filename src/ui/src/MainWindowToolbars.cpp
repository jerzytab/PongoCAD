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
#include "Translated.hpp"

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
        tl("Nowy"),
        tl("Tworzy nowy plik rysunku"),
        tl("Tworzy pusty dokument 2D z domyślnymi ustawieniami jednostek oraz warstwą 0."),
        QStringLiteral("NOWY")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::OpenFile),
        tl("Otwórz"),
        tl("Otwiera istniejący plik rysunku"),
        tl("Wczytuje plik rysunku z dysku w formacie natywnym JSON lub formacie wymiany DXF."),
        QStringLiteral("OTWÓRZ")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::SaveFile),
        tl("Zapisz"),
        tl("Zapisuje bieżący rysunek"),
        tl("Zapisuje stan bieżącego dokumentu wraz z warstwami i encjami geometrycznymi."),
        QStringLiteral("ZAPISZ")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::PlotPrint),
        tl("Drukuj"),
        tl("Drukuje rysunek na ploterze, drukarce lub do pliku"),
        tl("Pozwala skonfigurować arkusz, skalę wydruku oraz wyeksportować rysunek techniczny."),
        QStringLiteral("DRUKUJ")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::PrintPreview),
        tl("Podgląd wydruku"),
        tl("Wyświetla rysunek w postaci, w jakiej zostanie wydrukowany"),
        tl("Umożliwia wizualne sprawdzenie grubości linii, skali i rozmieszczenia na arkuszu przed wydrukiem."),
        QStringLiteral("PODGLĄD")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::Publish),
        tl("Opublikuj"),
        tl("Publikuje rysunki do zestawu arkuszy lub pliku wielostronicowego"),
        tl("Pozwala przygotować zestawienie dokumentacji technicznej do udostępnienia."),
        QStringLiteral("OPUBLIKUJ")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::Cut),
        tl("Wytnij"),
        tl("Usuwa wybrane obiekty z rysunku i przenosi je do schowka"),
        tl("Wycięte elementy mogą zostać wklejone w innym miejscu rysunku lub w innym dokumencie."),
        QStringLiteral("WYTNIJ")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::CopyClip),
        tl("Kopiuj"),
        tl("Kopiuje wybrane obiekty do schowka"),
        tl("Pozostawia oryginalne obiekty bez zmian i umieszcza ich kopię w schowku systemowym."),
        QStringLiteral("KOPIUJSCHOWEK")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::PasteClip),
        tl("Wklej"),
        tl("Wstawia obiekty ze schowka do bieżącego rysunku"),
        tl("Pozwala wskazać punkt wstawienia dla skopiowanych wcześniej elementów geometrycznych."),
        QStringLiteral("WKLEJ")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::MatchProperties),
        tl("Uzgodnij właściwości"),
        tl("Stosuje właściwości wybranego obiektu do innych obiektów"),
        tl("Kopiuje warstwę, kolor, rodzaj linii oraz grubość linii z obiektu źródłowego na obiekty docelowe."),
        QStringLiteral("UZGODNIJ")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::Undo),
        tl("Cofnij"),
        tl("Cofa ostatnią operację w dokumencie"),
        tl("Wycofuje ostatnie polecenie ze stosu historii zmian (UndoStack)."),
        QStringLiteral("COFNIJ")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::Redo),
        tl("Ponów"),
        tl("Przywraca działanie ostatnio cofniętego polecenia"),
        tl("Ponownie wykonuje operację cofniętą poleceniem COFNIJ."),
        QStringLiteral("PONÓW")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::Pan),
        tl("Panoramowanie w czasie rzeczywistym"),
        tl("Przesuwa widok w bieżącej rzutni bez zmiany powiększenia"),
        tl("Przeciągnij kursor przy wciśniętym przycisku myszy (lub użyj środkowego przycisku myszy), aby przesunąć obszar roboczy."),
        QStringLiteral("PAN")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::ZoomRealtime),
        tl("Zoom czasu rzeczywistego"),
        tl("Zwiększa lub zmniejsza widoczny rozmiar obiektów w bieżącej rzutni"),
        tl("Przesunięcie kursora w górę powiększa rysunek, a przesunięcie w dół pomniejsza widok."),
        QStringLiteral("ZOOM")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::ZoomWindow),
        tl("Zoom okno"),
        tl("Powiększa obszar określony przez prostokątne okno"),
        tl("Wskaż dwa przeciwległe narożniki prostokąta, aby dopasować wskazany fragment rysunku do rozmiaru widoku."),
        QStringLiteral("ZOOMOKNO")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::ZoomPrevious),
        tl("Zoom poprzedni"),
        tl("Przywraca poprzedni widok rysunku"),
        tl("Szybko cofa zmianę powiększenia lub przesunięcia widoku do poprzedniego stanu kamery."),
        QStringLiteral("ZOOMPOPRZ")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::PropertiesPalette),
        tl("Właściwości"),
        tl("Steruje właściwościami istniejących obiektów"),
        tl("Otwiera lub zamyka paletę Właściwości prezentującą parametry geometryczne i wizualne zaznaczonych encji."),
        QStringLiteral("WŁAŚCIWOŚCI")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::DesignCenter),
        QStringLiteral("DesignCenter"),
        tl("Zarządza zawartością taką jak bloki, warstwy i style zewnętrzne"),
        tl("Pozwala przeglądać i kopiować definicje warstw oraz bloków pomiędzy otwartymi rysunkami."),
        QStringLiteral("ADCENTER")
    );
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::ToolPalettes),
        tl("Okno palet narzędzi"),
        tl("Otwiera lub zamyka okno Palety narzędzi"),
        tl("Zapewnia szybki dostęp do często używanych narzędzi rysunkowych, wzorów kreskowania oraz bloków."),
        QStringLiteral("PALETYNARZ")
    );
    standardToolbar_->addSeparator();
    registerToolAction(
        standardToolbar_, static_cast<int>(CadIconId::HelpQuestion),
        tl("Pomoc"),
        tl("Wyświetla pomoc programu MicroCAD"),
        tl("Otwiera podręcznik użytkownika z opisem narzędzi geometrycznych i linii poleceń."),
        QStringLiteral("HELP")
    );

    // 2. Pasek "Style"
    stylesToolbar_ = addToolBar(tl("Style"));
    stylesToolbar_->setObjectName(QStringLiteral("StylesToolbar"));
    stylesToolbar_->setMovable(true);
    stylesToolbar_->setFloatable(true);
    stylesToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    stylesToolbar_->setIconSize(QSize{18, 18});
    configureToolbarContextMenu(stylesToolbar_);

    registerToolAction(
        stylesToolbar_, static_cast<int>(CadIconId::TextStyle),
        tl("Styl tekstu"),
        tl("Tworzy, modyfikuje lub określa style tekstu"),
        tl("Definiuje czcionkę, wysokość, kąt pochylenia oraz orientację dla obiektów tekstowych w rysunku."),
        QStringLiteral("STYL")
    );
    textStyleCombo_ = new QComboBox{stylesToolbar_};
    textStyleCombo_->setFixedWidth(105);
    textStyleCombo_->setToolTip(formatRichToolTip(
        tl("Sterowanie stylem tekstu"),
        tl("Ustawia bieżący styl dla nowo tworzonego tekstu"),
        tl("Wybierz styl z listy, aby zmienić domyślny wygląd opisów tekstowych.")
    ));
    stylesToolbar_->addWidget(textStyleCombo_);
    // Items come from the document: refreshTextStyles().
    connect(textStyleCombo_, &QComboBox::textActivated, this, &MainWindow::applyTextStyle);

    stylesToolbar_->addSeparator();
    registerToolAction(
        stylesToolbar_, static_cast<int>(CadIconId::DimStyle),
        tl("Styl wymiarowania"),
        tl("Tworzy i modyfikuje style wymiarowania"),
        tl("Zarządza wyglądem linii wymiarowych, grotów strzałek, tolerancji oraz jednostek wymiarowych (np. ISO-25)."),
        QStringLiteral("STYLWYM")
    );
    dimStyleCombo_ = new QComboBox{stylesToolbar_};
    dimStyleCombo_->setFixedWidth(105);
    dimStyleCombo_->setToolTip(formatRichToolTip(
        tl("Sterowanie stylem wymiarowania"),
        tl("Określa bieżący styl dla nowych wymiarów technicznych"),
        tl("Domyślny styl ISO-25 odpowiada normom rysunku technicznego metrycznego.")
    ));
    stylesToolbar_->addWidget(dimStyleCombo_);
    // Items come from the document: refreshDimensionStyles().
    connect(dimStyleCombo_, &QComboBox::textActivated, this, &MainWindow::applyDimensionStyle);

    stylesToolbar_->addSeparator();
    registerToolAction(
        stylesToolbar_, static_cast<int>(CadIconId::TableStyle),
        tl("Styl tabeli"),
        tl("Tworzy, modyfikuje lub określa style tabel"),
        tl("Pozwala zdefiniować obramowania komórek, wyrównanie oraz czcionki nagłówków i wierszy danych."),
        QStringLiteral("STYLTABELI")
    );
    tableStyleCombo_ = new QComboBox{stylesToolbar_};
    tableStyleCombo_->setFixedWidth(105);
    tableStyleCombo_->setToolTip(formatRichToolTip(
        tl("Sterowanie stylem tabeli"),
        tl("Określa bieżący styl nowych tabel i zmienia styl zaznaczonych"),
        tl("Style tworzy się i zmienia poleceniem STYLTABELI.")
    ));
    stylesToolbar_->addWidget(tableStyleCombo_);
    // Items come from the document: refreshTableStyles().
    connect(tableStyleCombo_, &QComboBox::textActivated, this, &MainWindow::applyTableStyle);

    stylesToolbar_->addSeparator();
    registerToolAction(
        stylesToolbar_, static_cast<int>(CadIconId::MLeaderStyle),
        tl("Styl wielolinii odniesienia"),
        tl("Tworzy i modyfikuje style dla wielolinii odniesienia"),
        tl("Określa formatowanie linii odniesienia, grotów strzałek oraz bloków lub tekstów odnośników."),
        QStringLiteral("STYLWLODN")
    );
    mleaderStyleCombo_ = new QComboBox{stylesToolbar_};
    mleaderStyleCombo_->setFixedWidth(105);
    mleaderStyleCombo_->addItems({QStringLiteral("Standard")});
    stylesToolbar_->addWidget(mleaderStyleCombo_);
}

void MainWindow::setupTopToolbarsRow2() {
    // 3. Pasek "Obszary robocze"
    workspacesToolbar_ = addToolBar(tl("Obszary robocze"));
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
        tl("Przełączanie obszarów roboczych"),
        tl("Zmienia układ pasków narzędzi, menu i palet dokowalnych"),
        tl("Zapisywanie własnych obszarów roboczych pojawi się w kolejnych wersjach.")
    ));
    workspacesToolbar_->addWidget(workspaceCombo_);
    registerToolAction(
        workspacesToolbar_, static_cast<int>(CadIconId::WorkspaceGear),
        tl("Ustawienia obszaru roboczego"),
        tl("Konfiguruje zapisywanie i wyświetlanie obszarów roboczych"),
        tl("Umożliwia zapisanie bieżącego rozmieszczenia zadokowanych pasków narzędzi jako własnego profilu."),
        QStringLiteral("OBSZARROBOCZY")
    );

    // 4. Pasek "Porządek rysowania"
    drawOrderToolbar_ = addToolBar(tl("Porządek rysowania"));
    drawOrderToolbar_->setObjectName(QStringLiteral("DrawOrderToolbar"));
    drawOrderToolbar_->setMovable(true);
    drawOrderToolbar_->setFloatable(true);
    drawOrderToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    drawOrderToolbar_->setIconSize(QSize{18, 18});
    configureToolbarContextMenu(drawOrderToolbar_);

    registerToolAction(
        drawOrderToolbar_, static_cast<int>(CadIconId::OrderFront),
        tl("Przesuń na wierzch"),
        tl("Zmienia porządek rysowania obiektów, przesuwając wybrane elementy na pierwszy plan"),
        tl("Wybrane obiekty będą wyświetlane i drukowane przed pozostałymi nakładającymi się obiektami."),
        QStringLiteral("NAWIERZCH")
    );
    if (auto* button = qobject_cast<QToolButton*>(drawOrderToolbar_->widgetForAction(drawOrderToolbar_->actions().constLast()))) {
        auto* menu = new QMenu{button};
        addDrawOrderActions(menu);
        button->setMenu(menu);
        button->setPopupMode(QToolButton::MenuButtonPopup);
    }

    // 5. Pasek "Warstwy"
    layersToolbar_ = addToolBar(tl("Warstwy"));
    layersToolbar_->setObjectName(QStringLiteral("LayersToolbar"));
    layersToolbar_->setMovable(true);
    layersToolbar_->setFloatable(true);
    layersToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    layersToolbar_->setIconSize(QSize{18, 18});
    configureToolbarContextMenu(layersToolbar_);

    registerToolAction(
        layersToolbar_, static_cast<int>(CadIconId::LayerManager),
        tl("Właściwości warstwy"),
        tl("Zarządza warstwami i właściwościami warstw"),
        tl("Otwiera Menedżera właściwości warstw umożliwiającego dodawanie warstw, zmianę koloru, widoczności oraz blokady."),
        QStringLiteral("WARSTWA")
    );

    layerCombo_ = new LayerCombo{layersToolbar_};
    layerCombo_->setFixedWidth(272);
    // Items are filled from the document by refreshLayerControls().
    layerCombo_->setToolTip(formatRichToolTip(
        tl("Sterowanie warstwami"),
        tl("Ustawia bieżącą warstwę rysunku i prezentuje jej stan"),
        tl("Wszystkie nowo rysowane obiekty są umieszczane na bieżącej warstwie. Na rozwiniętej liście kliknij żarówkę, słońce lub kłódkę, aby wyłączyć, zamrozić lub zablokować warstwy. Ikona ramki ze słońcem zamraża warstwę tylko w bieżącej rzutni na arkuszu. Zmiany wejdą po zamknięciu listy.")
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
        tl("Ustaw warstwę obiektu jako bieżącą"),
        tl("Zmienia bieżącą warstwę na warstwę wybranego obiektu"),
        tl("Wskaż dowolny obiekt na rysunku, aby jego warstwa stała się aktywną warstwą dla kolejnych rysowanych elementów."),
        QStringLiteral("WARSTWABIEŻ")
    );
    registerToolAction(
        layersToolbar_, static_cast<int>(CadIconId::LayerPrevious),
        tl("Poprzednia warstwa"),
        tl("Cofa ostatnią zmianę lub zestaw zmian wprowadzonych w ustawieniach warstw"),
        tl("Przywraca poprzedni stan widoczności, kolorów i blokad warstw bez cofania zmian w geometrii rysunku."),
        QStringLiteral("WARSTWAPOPRZ")
    );

    // 6. Pasek "Właściwości"
    propertiesToolbar_ = addToolBar(tl("Właściwości"));
    propertiesToolbar_->setObjectName(QStringLiteral("PropertiesToolbar"));
    propertiesToolbar_->setMovable(true);
    propertiesToolbar_->setFloatable(true);
    propertiesToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    propertiesToolbar_->setIconSize(QSize{16, 16});
    configureToolbarContextMenu(propertiesToolbar_);

    colorCombo_ = new QComboBox{propertiesToolbar_};
    colorCombo_->setFixedWidth(130);
    colorCombo_->setIconSize(QSize{14, 14});
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::white), tl("JakWarstwa"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::lightGray), tl("JakBlok"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::red), tl("1 Czerwony"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::yellow), tl("2 Żółty"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::green), tl("3 Zielony"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::cyan), tl("4 Cyjan"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::blue), tl("5 Niebieski"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::magenta), QStringLiteral("6 Magenta"));
    colorCombo_->addItem(CadIcons::colorSwatchIcon(Qt::white), tl("7 Biały"));
    colorCombo_->setToolTip(formatRichToolTip(
        tl("Sterowanie kolorem"),
        tl("Ustawia kolor dla nowych lub wybranych obiektów"),
        tl("Opcja JakWarstwa powoduje, że obiekty dziedziczą kolor przypisany do warstwy, na której się znajdują.")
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
        tl("Sterowanie rodzajem linii"),
        tl("Określa wzór linii (ciągła, kreskowa, osiowa) dla obiektów"),
        tl("Domyślne ustawienie JakWarstwa pobiera rodzaj linii z definicji bieżącej warstwy.")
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
        tl("Sterowanie szerokością linii"),
        tl("Ustawia grubość linii na wydruku oraz na ekranie"),
        tl("Wybierz grubość zgodną z normą ISO (np. 0.18 mm dla linii cienkich, 0.50 mm dla linii konturowych grubych).")
    ));
    fillLineweightCombo(lineweightCombo_);
    connect(lineweightCombo_, &QComboBox::activated, this, [this](int index) {
        applyCurrentLineweight(lineweightOfItem(lineweightCombo_, index));
    });
    propertiesToolbar_->addWidget(lineweightCombo_);

    propertiesToolbar_->addSeparator();
    plotStyleCombo_ = new QComboBox{propertiesToolbar_};
    plotStyleCombo_->setFixedWidth(105);
    plotStyleCombo_->addItem(tl("JakKolor"));
    plotStyleCombo_->setEnabled(false);
    propertiesToolbar_->addWidget(plotStyleCombo_);
}

void MainWindow::setupLeftDrawToolbar() {
    drawToolbar_ = new QToolBar{tl("Rysuj"), this};
    drawToolbar_->setObjectName(QStringLiteral("DrawToolbar"));
    drawToolbar_->setMovable(true);
    drawToolbar_->setFloatable(true);
    drawToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    drawToolbar_->setIconSize(QSize{20, 20});
    configureToolbarContextMenu(drawToolbar_);
    addToolBar(Qt::LeftToolBarArea, drawToolbar_);

    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawLine),
        tl("Linia"),
        tl("Tworzy proste segmenty linii"),
        tl("Za pomocą polecenia LINIA można utworzyć serię połączonych ze sobą segmentów linii. Każdy segment jest obiektem linii, który można osobno edytować."),
        QStringLiteral("LINIA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawXLine),
        tl("Linia konstrukcyjna"),
        tl("Tworzy linię prostą o nieskończonej długości"),
        tl("Linie rozciągające się w nieskończoność, takie jak proste, mogą być używane jako linie konstrukcyjne i linie odniesienia oraz jako obwiednie tnące."),
        QStringLiteral("PROSTA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawPolyline),
        tl("Polilinia"),
        tl("Tworzy polilinię 2D złożoną z połączonych segmentów liniowych i łukowych"),
        tl("Polilinia 2D jest pojedynczym obiektem płaskim zawierającym sekwencję wierzchołków ze współczynnikiem wybrzuszenia (bulge), traktowanym jako jedna całość podczas edycji."),
        QStringLiteral("PLINIA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawPolygon),
        tl("Wielobok"),
        tl("Tworzy zamkniętą polilinię równoboczną"),
        tl("Pozwala narysować wielokąt foremny (od 3 do 1024 boków) wpisany w okrąg, opisany na okręgu lub na podstawie długości krawędzi."),
        QStringLiteral("WIELOBOK")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawRectangle),
        tl("Prostokąt"),
        tl("Tworzy prostokątną polilinię"),
        tl("Tworzy zamkniętą polilinię o 4 wierzchołkach na podstawie dwóch przeciwległych narożników przekątnej lub podanych wymiarów szerokości i wysokości."),
        QStringLiteral("PROSTOKĄT")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawArc),
        tl("Łuk"),
        tl("Tworzy łuk kołowy"),
        tl("Rysuje łuk przeciwnie do ruchu wskazówek zegara na podstawie trzech punktów lub kombinacji środka, promienia, kąta początkowego i końcowego."),
        QStringLiteral("ŁUK")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawCircle),
        tl("Okrąg"),
        tl("Tworzy okrąg"),
        tl("Tworzy okrąg na podstawie punktu środkowego i promienia, średnicy bądź punktów leżących na obwodzie (2P, 3P)."),
        QStringLiteral("OKRĄG")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawRevCloud),
        tl("Chmurka wersji"),
        tl("Tworzy chmurkę rewizji złożoną z połączonych łuków"),
        tl("Otacza zmienione miejsce na rysunku. Podaj dwa narożniki, punkty wielokąta albo wskaż obiekt, który ma stać się chmurką."),
        QStringLiteral("CHMURKA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawSpline),
        tl("Splajn"),
        tl("Tworzy gładką krzywą przechodzącą przez określone punkty lub w ich pobliżu"),
        tl("Tworzy niejednorodną wymierną krzywą B-sklejaną (NURBS) przydatną do rysowania swobodnych profili i izolinii."),
        QStringLiteral("SPLAJN")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawEllipse),
        tl("Elipsa"),
        tl("Tworzy elipsę za pomocą określonego środka oraz końców półosi"),
        tl("Pierwsze dwa punkty definiują położenie i długość pierwszej osi, a trzeci punkt określa odległość od środka do końca drugiej osi."),
        QStringLiteral("ELIPSA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawEllipseArc),
        tl("Łuk eliptyczny"),
        tl("Tworzy łuk będący wycinkiem elipsy"),
        tl("Po zdefiniowaniu osi głównych elipsy pozwala wskazać kąt początkowy i końcowy wycinka eliptycznego."),
        QStringLiteral("ŁUKELIPT")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawInsertBlock),
        tl("Wstaw blok"),
        tl("Wstawia blok lub inny rysunek do bieżącego rysunku"),
        tl("Pozwala wybrać zdefiniowany blok symbolu, określić punkt wstawienia, skalę X/Y oraz kąt obrotu."),
        QStringLiteral("WSTAW")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawMakeBlock),
        tl("Utwórz blok"),
        tl("Tworzy definicję bloku z wybranych obiektów"),
        tl("Grupuje wskazane obiekty geometryczne pod wspólną nazwą i punktem bazowym do wielokrotnego użycia w rysunku."),
        QStringLiteral("BLOK")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawPoint),
        tl("Punkt"),
        tl("Tworzy obiekt punktowy"),
        tl("Obiekty punktowe mogą służyć jako węzły konstrukcyjne i punkty odniesienia, do których można przyciągać kursor w trybie OSNAP."),
        QStringLiteral("PUNKTYWIELE")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawHatch),
        tl("Kreskowanie"),
        tl("Wypełnia zamknięty obszar lub wybrane obiekty wzorem kreskowania"),
        tl("Stosowane na przekrojach technicznych do oznaczenia rodzaju materiału za pomocą znormalizowanego wzoru linii."),
        QStringLiteral("KRESKUJ")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawGradient),
        QStringLiteral("Gradient"),
        tl("Wypełnia zamknięty obszar płynnym przejściem tonalnym"),
        tl("Tworzy dwukolorowe wypełnienie gradientowe wewnątrz wskazanej obwiedni."),
        QStringLiteral("GRADIENT")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawRegion),
        QStringLiteral("Region"),
        tl("Przekształca obiekty otaczające obszar w obiekt regionu 2D"),
        tl("Regiony są płaskimi obszarami zamkniętymi utworzonymi z pętli linii, polilinii, okręgów i łuków."),
        QStringLiteral("REGION")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawTable),
        tl("Tabela"),
        tl("Tworzy pusty obiekt tabeli na rysunku"),
        tl("Służy do tworzenia tabliczek rysunkowych, wykazów części oraz zestawień materiałowych w układzie wierszy i kolumn."),
        QStringLiteral("TABELA")
    );
    registerToolAction(
        drawToolbar_, static_cast<int>(CadIconId::DrawMText),
        tl("Tekst wielowierszowy"),
        tl("Tworzy obiekt tekstu wielowierszowego (akapity tekstu)"),
        tl("Pozwala określić prostokątną ramkę tekstową i wprowadzić sformatowane opisy techniczne oraz uwagi na rysunku."),
        QStringLiteral("WTEKST")
    );
}

void MainWindow::setupRightModifyToolbar() {
    modifyToolbar_ = new QToolBar{tl("Zmień"), this};
    modifyToolbar_->setObjectName(QStringLiteral("ModifyToolbar"));
    modifyToolbar_->setMovable(true);
    modifyToolbar_->setFloatable(true);
    modifyToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    modifyToolbar_->setIconSize(QSize{20, 20});
    configureToolbarContextMenu(modifyToolbar_);
    addToolBar(Qt::RightToolBarArea, modifyToolbar_);

    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModErase),
        tl("Wymaż"),
        tl("Usuwa obiekty z rysunku"),
        tl("Usuwa zaznaczone encje z dokumentu. Operacja jest w pełni odwracalna za pomocą polecenia COFNIJ (Undo)."),
        QStringLiteral("WYMAŻ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModCopy),
        tl("Kopiuj"),
        tl("Kopiuje obiekty na określoną odległość w określonym kierunku"),
        tl("Wskaż punkt bazowy oraz drugi punkt przemieszczenia, aby utworzyć jedną lub wiele kopii wybranych obiektów."),
        QStringLiteral("KOPIUJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModMirror),
        tl("Lustro"),
        tl("Tworzy lustrzaną kopię wybranych obiektów"),
        tl("Wskaż dwa punkty definiujące oś symetrii. Możesz zachować lub usunąć oryginalne obiekty źródłowe."),
        QStringLiteral("LUSTRO")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModOffset),
        tl("Odsuń"),
        tl("Tworzy okręgi koncentryczne, linie równoległe i krzywe równoległe"),
        tl("Odsunięcie obiektu tworzy nowy obiekt w zadanej odległości od oryginału lub przechodzący przez wskazany punkt."),
        QStringLiteral("ODSUŃ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModArray),
        tl("Szyk"),
        tl("Rozmieszcza wiele kopii obiektów we wzorze prostokątnym lub kołowym"),
        tl("Pozwala szybko powielić elementy w równomiernej siatce kolumn i wierszy bądź wokół punktu środkowego."),
        QStringLiteral("SZYK")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModMove),
        tl("Przesuń"),
        tl("Przesuwa obiekty na określoną odległość w określonym kierunku"),
        tl("Użyj współrzędnych, skoku siatki oraz trybu OSNAP, aby precyzyjnie przemieścić obiekty bez zmiany ich orientacji i wielkości."),
        QStringLiteral("PRZESUŃ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModRotate),
        tl("Obróć"),
        tl("Obraca obiekty wokół punktu bazowego"),
        tl("Wybrane obiekty są obracane o bezwzględny lub względny kąt wokół wskazanego punktu obrotu."),
        QStringLiteral("OBRÓĆ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModScale),
        tl("Skala"),
        tl("Powiększa lub pomniejsza wybrane obiekty z zachowaniem ich proporcji"),
        tl("Współczynnik skali większy od 1 powiększa obiekty, a wartość z przedziału od 0 do 1 powoduje ich pomniejszenie względem punktu bazowego."),
        QStringLiteral("SKALA")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModStretch),
        tl("Rozciągnij"),
        tl("Rozciąga obiekty przecięte oknem wyboru lub wielobokiem"),
        tl("Wierzchołki znajdujące się wewnątrz okna przecinającego są przesuwane, natomiast punkty końcowe poza oknem pozostają nieruchome."),
        QStringLiteral("ROZCIĄGNIJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModTrim),
        tl("Utnij"),
        tl("Ucina obiekty do krawędzi tnących wyznaczonych przez inne obiekty"),
        tl("Pozwala precyzyjnie przyciąć wystające fragmenty linii, łuków, okręgów oraz polilinii w punktach ich przecięcia."),
        QStringLiteral("UTNIJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModExtend),
        tl("Wydłuż"),
        tl("Wydłuża obiekty tak, aby stykały się z krawędziami innych obiektów"),
        tl("Przedłuża wybrane linie lub łuki aż do przecięcia z wyznaczoną obwiednią graniczną."),
        QStringLiteral("WYDŁUŻ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModBreakAtPoint),
        tl("Przerwij w punkcie"),
        tl("Dzieli wybrany obiekt na dwa obiekty we wskazanym punkcie"),
        tl("Rozdziela pojedynczą linię, łuk lub polilinię na dwie niezależne części bez pozostawiania szczeliny między nimi."),
        QStringLiteral("PRZERWIJPUNKT")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModBreak),
        tl("Przerwij"),
        tl("Przerywa wybrany obiekt między dwoma punktami"),
        tl("Usuwa fragment obiektu pomiędzy dwoma wskazanymi punktami przerwania, dzieląc go na dwa osobne elementy."),
        QStringLiteral("PRZERWIJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModJoin),
        tl("Połącz"),
        tl("Łączy punkty końcowe obiektów liniowych i zakrzywionych w jeden obiekt"),
        tl("Scala współliniowe odcinki, łuki o tym samym środku lub otwarte polilinie w pojedynczą encję."),
        QStringLiteral("POŁĄCZ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModChamfer),
        tl("Fazuj"),
        tl("Ścina narożniki dwóch nie-równoległych obiektów za pomocą odcinka skośnego"),
        tl("Tworzy fazę o podanych odległościach od narożnika. Działa na liniach, łukach i narożnikach polilinii; na łuku odległość liczy się wzdłuż niego."),
        QStringLiteral("FAZUJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModFillet),
        tl("Zaokrąglij"),
        tl("Zaokrągla i łączy krawędzie dwóch obiektów łukiem o zadanym promieniu"),
        tl("Automatycznie przycina lub wydłuża przecinające się linie bądź segmenty polilinii, wstawiając styczny łuk o promieniu R."),
        QStringLiteral("ZAOKRĄGLIJ")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModBlend),
        tl("Zespol krzywe"),
        tl("Tworzy splajn w przerwie między dwiema wybranymi liniami lub krzywymi"),
        tl("Łączy końce dwóch otwartych krzywych gładkim przejściem stycznym lub o ciągłości krzywizny."),
        QStringLiteral("ZESPOL")
    );
    registerToolAction(
        modifyToolbar_, static_cast<int>(CadIconId::ModExplode),
        tl("Rozbij"),
        tl("Dzieli obiekt złożony na jego obiekty składowe"),
        tl("Rozbija obiekt złożony (np. polilinię, prostokąt lub blok) na pojedyncze odcinki linii i łuki do niezależnej edycji."),
        QStringLiteral("ROZBIJ")
    );
}


} // namespace microcad::ui
