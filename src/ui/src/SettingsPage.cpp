#include <microcad/ui/SettingsPage.hpp>

#include "ColorCombo.hpp"
#include "OsnapModes.hpp"
#include "Translated.hpp"

#include <microcad/automation/PythonFinder.hpp>
#include <microcad/ui/Theme.hpp>

#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSlider>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <utility>

namespace microcad::ui {

namespace {

constexpr QSize kSample{460, 150};
constexpr int kContentWidth = 620;

/// The cursor on a selected line, with the sizes that are chosen.
QPixmap cursorSample(const CanvasPreferences& p, qreal devicePixelRatio) {
    const auto colors = CanvasColors::of({}, p.colors);
    QPixmap pixmap{(QSizeF{kSample} * devicePixelRatio).toSize()};
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(colors.background);
    QPainter painter{&pixmap};
    painter.setRenderHint(QPainter::Antialiasing);
    const bool light = isLight(colors.background);
    const QPointF from{40.0, 118.0};
    const QPointF to{200.0, 32.0};
    painter.setPen(QPen{CadPalette::kBlueLight, 1.5, Qt::DashLine});
    painter.drawLine(from, to);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(CadPalette::kGray12);
    painter.setBrush(CadPalette::kBlue);
    const double half = p.grip / 2.0;
    for (const QPointF& at : {from, (from + to) / 2.0, to}) {
        painter.drawRect(QRectF{std::round(at.x()) - half, std::round(at.y()) - half, 2.0 * half, 2.0 * half});
    }
    const QPointF at{340.0, 75.0};
    painter.setBrush(Qt::NoBrush);
    painter.setPen(light ? CadPalette::kGray1 : QColor{0xe6, 0xeb, 0xf2});
    const double arm = p.cursorFull ? kSample.width() : p.cursorArm;
    painter.drawLine(at - QPointF{arm, 0.0}, at + QPointF{arm, 0.0});
    painter.drawLine(at - QPointF{0.0, arm}, at + QPointF{0.0, arm});
    const double box = p.pickBox / 2.0;
    painter.drawRect(QRectF{at.x() - box, at.y() - box, 2.0 * box, 2.0 * box});
    return pixmap;
}

QLabel* note(const QString& text) {
    auto* label = new QLabel{text};
    label->setWordWrap(true);
    label->setStyleSheet(QStringLiteral("color: #868a91;"));
    return label;
}

QLabel* heading(const QString& text) {
    auto* label = new QLabel{text};
    label->setStyleSheet(QStringLiteral("font-weight: 600;"));
    label->setContentsMargins(0, 10, 0, 0);
    return label;
}

QFormLayout* addForm(QVBoxLayout* layout) {
    auto* form = new QFormLayout;
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(10);
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    layout->addLayout(form);
    return form;
}

} // namespace

SettingsPage::SettingsPage(QWidget* parent) : QWidget{parent} {
    setObjectName(QStringLiteral("settingsPage"));
    auto* row = new QHBoxLayout{this};
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);

    auto* side = new QWidget{this};
    side->setObjectName(QStringLiteral("settingsSide"));
    side->setFixedWidth(260);
    side->setAttribute(Qt::WA_StyledBackground);
    side->setStyleSheet(QStringLiteral("#settingsSide { border-right: 1px solid #1e1f22; }"));
    auto* sideLayout = new QVBoxLayout{side};
    sideLayout->setContentsMargins(24, 28, 24, 24);
    sideLayout->setSpacing(16);
    auto* title = new QLabel{QStringLiteral("Ustawienia")};
    title->setStyleSheet(QStringLiteral("font-size: 20px; font-weight: 600;"));
    sideLayout->addWidget(title);
    list_ = new QListWidget;
    list_->setObjectName(QStringLiteral("settingsPages"));
    list_->setFrameShape(QFrame::NoFrame);
    list_->setStyleSheet(QStringLiteral(
        "QListWidget { background: transparent; outline: none; }"
        "QListWidget::item { padding: 7px 10px; border-radius: 4px; color: #dfe1e5; }"
        "QListWidget::item:hover { background-color: #393b40; }"
        "QListWidget::item:selected { background-color: #2e436e; }"
    ));
    sideLayout->addWidget(list_, 1);
    auto* defaults = new QPushButton{QStringLiteral("Przywróć domyślne...")};
    defaults->setObjectName(QStringLiteral("settingsDefaults"));
    connect(defaults, &QPushButton::clicked, this, &SettingsPage::restoreDefaults);
    sideLayout->addWidget(defaults);
    row->addWidget(side);

    pages_ = new QStackedWidget{this};
    row->addWidget(pages_, 1);
    addLookPage();
    addCursorPage();
    addPrecisionPage();
    addFilesPage();
    addScriptsPage();
    addLanguagePage();
    connect(list_, &QListWidget::currentRowChanged, pages_, &QStackedWidget::setCurrentIndex);
    list_->setCurrentRow(0);
    refresh();
}

QVBoxLayout* SettingsPage::addPage(const QString& name, const QString& about) {
    list_->addItem(name);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* page = new QWidget;
    auto* outer = new QHBoxLayout{page};
    outer->setContentsMargins(36, 28, 36, 24);
    auto* column = new QWidget;
    column->setMaximumWidth(kContentWidth);
    auto* layout = new QVBoxLayout{column};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    outer->addWidget(column, 1);
    outer->addStretch();
    outer->setStretch(0, 100);
    auto* title = new QLabel{name};
    title->setStyleSheet(QStringLiteral("font-size: 18px; font-weight: 600;"));
    layout->addWidget(title);
    layout->addWidget(note(about));
    scroll->setWidget(page);
    pages_->addWidget(scroll);
    return layout;
}

template <typename Member>
void SettingsPage::addCheck(QVBoxLayout* layout, const char* name, const QString& text, const QString& hint, Member member) {
    auto* check = new QCheckBox{text};
    check->setObjectName(QString::fromLatin1(name));
    check->setToolTip(hint);
    layout->addWidget(check);
    connect(check, &QCheckBox::toggled, this, [this, member](bool on) {
        std::invoke(member, preferences_) = on;
        edited();
    });
    refreshers_.emplace_back([this, check, member] { check->setChecked(std::invoke(member, preferences_)); });
}

void SettingsPage::addSize(
    QFormLayout* form, const char* name, const QString& text, int CanvasPreferences::* member, const PreferenceRange& range, const QString& suffix
) {
    auto* slider = new QSlider{Qt::Horizontal};
    slider->setObjectName(QString::fromLatin1(name));
    slider->setRange(range.least, range.most);
    slider->setFixedWidth(260);
    auto* value = new QLabel;
    value->setMinimumWidth(60);
    auto* row = new QHBoxLayout;
    row->addWidget(slider);
    row->addWidget(value);
    form->addRow(text, row);
    connect(slider, &QSlider::valueChanged, this, [this, member, value, suffix](int now) {
        value->setText(QString::number(now) + suffix);
        preferences_.*member = now;
        edited();
    });
    refreshers_.emplace_back([this, slider, value, member, suffix] {
        slider->setValue(preferences_.*member);
        value->setText(QString::number(preferences_.*member) + suffix);
    });
}

void SettingsPage::addLookPage() {
    auto* page = addPage(QStringLiteral("Wygląd"), QStringLiteral("Obszar rysowania. Arkusze i wydruk się nie zmieniają."));
    auto* sample = new QLabel;
    sample->setFixedSize(kSample);
    page->addWidget(sample);
    refreshers_.emplace_back([this, sample] {
        sample->setPixmap(canvasSample(CanvasColors::of({}, preferences_.colors), kSample, devicePixelRatioF()));
    });
    auto* form = addForm(page);
    const auto addColors = [&](const char* name, const QString& text, const QString& usual, auto member) {
        auto* combo = new ColorCombo{QString::fromLatin1(name), usual};
        combo->setMinimumWidth(200);
        combo->changed = [this, combo, member] {
            preferences_.colors.*member = combo->color();
            edited();
        };
        combo->suggested = [this, isGrid = member == &DefaultCanvasColors::grid] {
            const auto now = CanvasColors::of({}, preferences_.colors);
            return isGrid ? now.gridMajor : now.background;
        };
        form->addRow(text, combo);
        refreshers_.emplace_back([this, combo, member] { combo->choose(preferences_.colors.*member); });
        return combo;
    };
    addColors("settingsBackground", QStringLiteral("Kolor tła:"), QStringLiteral("Domyślny programu"), &DefaultCanvasColors::background)
        ->addBackgrounds();
    addColors("settingsGrid", QStringLiteral("Kolor siatki:"), QStringLiteral("Dobrany do tła"), &DefaultCanvasColors::grid);
    page->addWidget(note(QStringLiteral(
        "Kolory dotyczą rysunków, które nie mają własnych. Własne ustawisz w oknie Plik → Właściwości projektu."
    )));
    page->addWidget(heading(QStringLiteral("Pokazuj")));
    addCheck(page, "showGrid", QStringLiteral("Siatkę (F7)"), {}, &CanvasPreferences::grid);
    addCheck(page, "showLineweights", QStringLiteral("Szerokości linii"), {}, &CanvasPreferences::lineweights);
    addCheck(page, "fadeLocked", QStringLiteral("Obiekty na zablokowanych warstwach przygaszone"), {}, &CanvasPreferences::lockedFaded);
    addCheck(page, "showViewCube", QStringLiteral("Kostkę widoku w rogu"), {}, &CanvasPreferences::viewCube);
    addCheck(page, "showAxes", QStringLiteral("Znak osi X i Y"), {}, &CanvasPreferences::axes);
    page->addStretch(1);
}

void SettingsPage::addCursorPage() {
    auto* page = addPage(QStringLiteral("Kursor i wybór"), QStringLiteral("Wielkości na ekranie. Nie zależą od powiększenia rysunku."));
    auto* sample = new QLabel;
    sample->setFixedSize(kSample);
    page->addWidget(sample);
    refreshers_.emplace_back([this, sample] { sample->setPixmap(cursorSample(preferences_, devicePixelRatioF())); });
    const QString px = QStringLiteral(" px");
    auto* form = addForm(page);
    addSize(form, "cursorArm", QStringLiteral("Ramiona krzyża:"), &CanvasPreferences::cursorArm, kCursorArms, px);
    auto* arm = findChild<QSlider*>(QStringLiteral("cursorArm"));
    addSize(form, "pickBox", QStringLiteral("Kwadrat wyboru:"), &CanvasPreferences::pickBox, kPickBoxes, px);
    addSize(form, "gripSize", QStringLiteral("Uchwyty obiektów:"), &CanvasPreferences::grip, kGrips, px);
    addCheck(page, "cursorFull", QStringLiteral("Krzyż na cały obszar rysowania"), {}, &CanvasPreferences::cursorFull);
    refreshers_.emplace_back([this, arm] { arm->setEnabled(!preferences_.cursorFull); });

    page->addWidget(heading(QStringLiteral("Kółko myszy")));
    auto* wheel = addForm(page);
    addSize(wheel, "zoomStep", QStringLiteral("Szybkość powiększania:"), &CanvasPreferences::zoomStep, kZoomSteps, QStringLiteral(" %"));
    addCheck(page, "wheelReversed", QStringLiteral("Odwróć kierunek: obrót do przodu oddala"), {}, &CanvasPreferences::wheelReversed);
    page->addStretch(1);
}

void SettingsPage::addPrecisionPage() {
    auto* page = addPage(QStringLiteral("Precyzja"), QStringLiteral("Te same przełączniki co na dolnym pasku. Program pamięta je po zamknięciu."));
    page->addWidget(heading(QStringLiteral("Prowadzenie kursora")));
    addCheck(page, "ortho", QStringLiteral("Tryb Orto: tylko poziomo i pionowo (F8)"), {}, &CanvasPreferences::ortho);
    addCheck(page, "gridSnap", QStringLiteral("Skok po węzłach siatki (F9)"), {}, [](CanvasPreferences& p) -> bool& {
        return p.snap.gridSnapEnabled;
    });
    addCheck(page, "polar", QStringLiteral("Śledzenie biegunowe: linie pomocnicze pod wybranymi kątami (F10)"), {}, &CanvasPreferences::polar);
    addCheck(
        page, "tracking", QStringLiteral("Śledzenie od punktów obiektów (F11)"),
        QStringLiteral("Zatrzymaj kursor na punkcie przez pół sekundy, a poprowadzą Cię linie wychodzące z tego punktu."), &CanvasPreferences::tracking
    );
    auto* form = addForm(page);
    auto* step = new QComboBox;
    step->setObjectName(QStringLiteral("polarStep"));
    for (const int degrees : kPolarSteps) {
        step->addItem(QStringLiteral("co %1°").arg(degrees), degrees);
    }
    form->addRow(QStringLiteral("Kąty śledzenia:"), step);
    connect(step, &QComboBox::currentIndexChanged, this, [this, step] {
        if (step->currentIndex() >= 0) {
            preferences_.polarStep = step->currentData().toDouble();
            edited();
        }
    });
    refreshers_.emplace_back([this, step] {
        step->setCurrentIndex(step->findData(static_cast<int>(std::lround(preferences_.polarStep))));
    });

    page->addWidget(heading(QStringLiteral("Przyciąganie do obiektów")));
    addCheck(page, "osnap", QStringLiteral("Włączone (F3)"), {}, [](CanvasPreferences& p) -> bool& { return p.snap.osnapEnabled; });
    auto* grid = new QGridLayout;
    grid->setContentsMargins(20, 0, 0, 0);
    grid->setHorizontalSpacing(28);
    page->addLayout(grid);
    const int rows = static_cast<int>(kOsnapModes.size() + 1) / 2;
    for (int i = 0; i < static_cast<int>(kOsnapModes.size()); ++i) {
        const auto& mode = kOsnapModes[static_cast<std::size_t>(i)];
        auto* cell = new QVBoxLayout;
        grid->addLayout(cell, i % rows, i / rows);
        addCheck(cell, mode.label, QString::fromUtf8(mode.label), {}, [flag = mode.flag](CanvasPreferences& p) -> bool& {
            return p.snap.*flag;
        });
        auto* check = qobject_cast<QCheckBox*>(cell->itemAt(0)->widget());
        check->setObjectName(QStringLiteral("osnapMode%1").arg(i));
        check->setIcon(CadIcons::icon(mode.icon, 16));
        refreshers_.emplace_back([this, check] { check->setEnabled(preferences_.snap.osnapEnabled); });
    }
    grid->setColumnStretch(2, 1);
    auto* sizes = addForm(page);
    const QString px = QStringLiteral(" px");
    addSize(sizes, "snapAperture", QStringLiteral("Zasięg przyciągania:"), &CanvasPreferences::snapAperture, kSnapApertures, px);
    addSize(sizes, "snapMarker", QStringLiteral("Wielkość znacznika:"), &CanvasPreferences::snapMarker, kSnapMarkers, px);
    page->addStretch(1);
}

void SettingsPage::addFilesPage() {
    auto* page = addPage(QStringLiteral("Pliki"), QStringLiteral("Zapisywanie rysunków."));
    auto* form = addForm(page);
    auto* autosave = new QComboBox;
    autosave->setObjectName(QStringLiteral("autosave"));
    autosave->addItem(QStringLiteral("Nigdy"), 0);
    for (const int minutes : {1, 2, 5, 10, 15, 30}) {
        autosave->addItem(minutes == 1 ? QStringLiteral("Co minutę") : QStringLiteral("Co %1 min").arg(minutes), minutes);
    }
    form->addRow(QStringLiteral("Automatyczna kopia:"), autosave);
    connect(autosave, &QComboBox::currentIndexChanged, this, [this, autosave] {
        program_.autosaveMinutes = autosave->currentData().toInt();
        edited();
    });
    refreshers_.emplace_back([this, autosave] {
        if (autosave->findData(program_.autosaveMinutes) < 0) { // written by hand
            autosave->addItem(QStringLiteral("Co %1 min").arg(program_.autosaveMinutes), program_.autosaveMinutes);
        }
        autosave->setCurrentIndex(autosave->findData(program_.autosaveMinutes));
    });
    page->addWidget(note(QStringLiteral(
        "Kopia powstaje w osobnym pliku, Twój rysunek się nie zmienia. Gdy program zamknie się niespodziewanie, przy następnym uruchomieniu zaproponuje jej otwarcie."
    )));
    page->addWidget(heading(QStringLiteral("Nowy rysunek zapisuj jako")));
    auto* native = new QRadioButton{QStringLiteral("Rysunek MicroCAD (.mcad): zachowuje wszystko")};
    auto* dxf = new QRadioButton{QStringLiteral("DXF (.dxf): do wymiany z AutoCAD-em")};
    dxf->setObjectName(QStringLiteral("saveAsDxf"));
    page->addWidget(native);
    page->addWidget(dxf);
    connect(dxf, &QRadioButton::toggled, this, [this](bool on) {
        program_.saveAsDxf = on;
        edited();
    });
    refreshers_.emplace_back([this, native, dxf] { (program_.saveAsDxf ? dxf : native)->setChecked(true); });
    page->addWidget(note(QStringLiteral("To tylko propozycja: w oknie zapisu zawsze możesz wybrać drugi format.")));
    page->addStretch(1);
}

void SettingsPage::addScriptsPage() {
    auto* page = addPage(QStringLiteral("Skrypty"), QStringLiteral("Skrypty uruchamia Python zainstalowany na tym komputerze."));
    auto* row = new QHBoxLayout;
    auto* path = new QLineEdit;
    path->setObjectName(QStringLiteral("pythonPath"));
    path->setReadOnly(true);
    path->setPlaceholderText(QStringLiteral("Najnowszy znaleziony"));
    auto* choose = new QPushButton{QStringLiteral("Wybierz...")};
    connect(choose, &QPushButton::clicked, this, &SettingsPage::choosePython);
    auto* find = new QPushButton{QStringLiteral("Wykryj automatycznie")};
    find->setObjectName(QStringLiteral("pythonFind"));
    connect(find, &QPushButton::clicked, this, [this] {
        program_.python.clear();
        edited();
    });
    row->addWidget(path, 1);
    row->addWidget(choose);
    row->addWidget(find);
    page->addWidget(new QLabel{QStringLiteral("Program Pythona:")});
    page->addLayout(row);
    auto* used = note({});
    used->setTextFormat(Qt::PlainText);
    page->addWidget(used);
    refreshers_.emplace_back([this, path, find, used] {
        path->setText(QDir::toNativeSeparators(program_.python));
        find->setEnabled(!program_.python.isEmpty());
        const auto python = automation::findPython();
        QString text = python ? QStringLiteral("Używany: %1").arg(QDir::toNativeSeparators(*python))
                              : QStringLiteral("Nie znaleziono Pythona. Zainstaluj go ze strony python.org albo wskaż python.exe.");
        if (!program_.python.isEmpty() && python != program_.python) {
            text.prepend(QStringLiteral("Wskazanego pliku nie da się uruchomić. "));
        }
        used->setText(text);
    });
    page->addStretch(1);
}

void SettingsPage::addLanguagePage() {
    using core::text::Language;
    // Both names, to be found by those who do not know the language set now.
    auto* page = addPage(QStringLiteral("Język / Language"), tl("Komendy, opcje i konsola w wybranym języku."));
    auto* form = addForm(page);
    auto* combo = new QComboBox;
    combo->setObjectName(QStringLiteral("language"));
    combo->setMinimumWidth(200);
    combo->addItem(QStringLiteral("Polski"));
    combo->addItem(QStringLiteral("English"));
    form->addRow(tl("Język programu:"), combo);
    auto* restart = new QLabel{QStringLiteral(
        "Zamknij i uruchom MicroCAD ponownie, aby zmienić język.\nClose and start MicroCAD again to change the language."
    )};
    restart->setObjectName(QStringLiteral("languageRestart"));
    page->addWidget(restart);
    connect(combo, &QComboBox::currentIndexChanged, this, [this](int index) {
        program_.language = index == 1 ? Language::English : Language::Polish;
        edited();
    });
    refreshers_.emplace_back([this, combo, restart] {
        combo->setCurrentIndex(program_.language == Language::English ? 1 : 0);
        restart->setVisible(program_.language != core::text::language());
    });
    page->addWidget(note(tl(
        "Angielskie nazwy komend działają zawsze, np. TRIM albo _TRIM. Angielską opcję wpiszesz po podkreślniku, np. _C."
    )));
    page->addWidget(note(tl("Menu i okna są na razie tylko po polsku.")));
    page->addStretch(1);
}

void SettingsPage::choosePython() {
    const auto now = automation::findPython();
#ifdef Q_OS_WIN
    const QString filter = QStringLiteral("Python (python*.exe)");
#else
    const QString filter;
#endif
    const QString chosen = QFileDialog::getOpenFileName(
        this, QStringLiteral("Wskaż program Pythona"), now ? QFileInfo{*now}.absolutePath() : QString{}, filter
    );
    if (!chosen.isEmpty()) {
        program_.python = chosen;
        edited();
    }
}

void SettingsPage::setValues(const CanvasPreferences& preferences, const ProgramSettings& program) {
    preferences_ = preferences;
    program_ = program;
    refresh();
}

void SettingsPage::edited() {
    if (filling_) {
        return;
    }
    // Copies: the answer comes back through setValues().
    const auto preferences = preferences_;
    const auto program = program_;
    emit preferencesEdited(preferences);
    emit programEdited(program);
    refresh();
}

void SettingsPage::refresh() {
    if (std::exchange(filling_, true)) {
        return;
    }
    for (const auto& refresher : refreshers_) {
        refresher();
    }
    filling_ = false;
}

void SettingsPage::restoreDefaults() {
    QMessageBox box{
        QMessageBox::Question, QStringLiteral("Przywróć domyślne"),
        QStringLiteral("Przywrócić wszystkie ustawienia na tej karcie do domyślnych? Rysunki się nie zmienią."), QMessageBox::Yes | QMessageBox::No, this
    };
    box.button(QMessageBox::Yes)->setText(QStringLiteral("Przywróć"));
    box.button(QMessageBox::No)->setText(QStringLiteral("Anuluj"));
    if (box.exec() == QMessageBox::Yes) {
        preferences_ = {};
        program_ = {.python = {}, .language = program_.language}; // to be still understood
        edited();
    }
}

} // namespace microcad::ui
