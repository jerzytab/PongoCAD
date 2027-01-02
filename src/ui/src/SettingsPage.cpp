#include <pongocad/ui/SettingsPage.hpp>

#include "ColorCombo.hpp"
#include "OsnapModes.hpp"
#include "GesturesPage.hpp"
#include "ShortcutsPage.hpp"
#include "ChatPage.hpp"
#include "Translated.hpp"

#include <pongocad/automation/PythonFinder.hpp>
#include <pongocad/ui/Theme.hpp>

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
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <utility>

namespace pongocad::ui {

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
    painter.setPen(QPen{QColor{CadPalette::kBlueLight}, 1.5, Qt::DashLine});
    painter.drawLine(from, to);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(QColor{0xdf, 0xe1, 0xe5});
    painter.setBrush(QColor{CadPalette::kBlue});
    const double half = p.grip / 2.0;
    for (const QPointF& at : {from, (from + to) / 2.0, to}) {
        painter.drawRect(QRectF{std::round(at.x()) - half, std::round(at.y()) - half, 2.0 * half, 2.0 * half});
    }
    const QPointF at{340.0, 75.0};
    painter.setBrush(Qt::NoBrush);
    painter.setPen(light ? QColor{0x1e, 0x1f, 0x22} : QColor{0xe6, 0xeb, 0xf2});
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
    label->setStyleSheet(Theme::css(QStringLiteral("color: #868a91;")));
    return label;
}

QLabel* heading(const QString& text) {
    auto* label = new QLabel{text};
    label->setStyleSheet(Theme::css(QStringLiteral("font-weight: 600;")));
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

/// The control of a row; the first one where a few stand side by side.
QWidget* fieldOf(const QFormLayout& form, int row) {
    auto* item = form.itemAt(row, QFormLayout::FieldRole);
    if (item == nullptr) {
        return nullptr;
    }
    if (item->layout() != nullptr) {
        item = item->layout()->itemAt(0);
    }
    return item != nullptr ? item->widget() : nullptr;
}

} // namespace

SettingsPage::SettingsPage(const ChatServices& chat, QWidget* parent) : QWidget{parent} {
    setObjectName(QStringLiteral("settingsPage"));
    auto* row = new QHBoxLayout{this};
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);

    auto* side = new QWidget{this};
    side->setObjectName(QStringLiteral("settingsSide"));
    side->setFixedWidth(260);
    side->setAttribute(Qt::WA_StyledBackground);
    side->setStyleSheet(Theme::css(QStringLiteral("#settingsSide { border-right: 1px solid #1e1f23; }")));
    auto* sideLayout = new QVBoxLayout{side};
    sideLayout->setContentsMargins(24, 28, 24, 24);
    sideLayout->setSpacing(16);
    auto* title = new QLabel{tl("Settings")};
    title->setStyleSheet(Theme::css(QStringLiteral("font-size: 20px; font-weight: 600;")));
    sideLayout->addWidget(title);
    list_ = new QListWidget;
    list_->setObjectName(QStringLiteral("settingsPages"));
    list_->setFrameShape(QFrame::NoFrame);
    list_->setStyleSheet(Theme::css(QStringLiteral(
        "QListWidget { background: transparent; outline: none; }"
        "QListWidget::item { padding: 7px 10px; border-radius: 4px; color: #dfe1e5; }"
        "QListWidget::item:hover { background-color: #393b40; }"
        "QListWidget::item:selected { background-color: #2e436e; }"
    )));
    sideLayout->addWidget(list_, 1);
    auto* defaults = new QPushButton{tl("Restore Defaults...")};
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
    addChatPage(chat);
    addShortcutsPage();
    addGesturesPage();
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
    title->setStyleSheet(Theme::css(QStringLiteral("font-size: 18px; font-weight: 600;")));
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
    auto* page = addPage(tl("Appearance"), tl("The program and the drawing area. Sheets and prints do not change."));
    auto* sample = new QLabel;
    sample->setFixedSize(kSample);
    page->addWidget(sample);
    refreshers_.emplace_back([this, sample] {
        sample->setPixmap(canvasSample(CanvasColors::of({}, preferences_.colors), kSample, devicePixelRatioF()));
    });
    auto* form = addForm(page);
    auto* look = new QComboBox;
    look->setObjectName(QStringLiteral("settingsLook"));
    look->setMinimumWidth(200);
    look->addItems({tl("Dark"), tl("Light")});
    form->addRow(tl("Theme of the program:"), look);
    auto* restart = new QLabel{tl("Close and start PongoCAD again to change the theme.")};
    restart->setObjectName(QStringLiteral("lookRestart"));
    form->addRow(QString{}, restart);
    connect(look, &QComboBox::currentIndexChanged, this, [this](int index) {
        program_.look = index == 1 ? Theme::Look::Light : Theme::Look::Dark;
        edited();
    });
    refreshers_.emplace_back([this, look, restart] {
        look->setCurrentIndex(program_.look == Theme::Look::Light ? 1 : 0);
        restart->setVisible(program_.look != Theme::look());
    });
    const auto addColors = [&](const char* name, const QString& text, const QString& usual, auto member) {
        auto* combo = new ColorCombo{QString::fromLatin1(name), usual};
        combo->setMinimumWidth(200);
        combo->changed = [this, combo, member] {
            preferences_.colors.*member = combo->color();
            edited();
        };
        combo->suggested = [this, isGrid = member == &DefaultCanvasColors::grid, isEditor = member == &DefaultCanvasColors::blockEditor] {
            const auto now = isEditor ? CanvasColors::ofBlockEditor({}, preferences_.colors) : CanvasColors::of({}, preferences_.colors);
            return isGrid ? now.gridMajor : now.background;
        };
        form->addRow(text, combo);
        refreshers_.emplace_back([this, combo, member] { combo->choose(preferences_.colors.*member); });
        return combo;
    };
    addColors("settingsBackground", tl("Background color:"), tl("Program default"), &DefaultCanvasColors::background)
        ->addBackgrounds();
    addColors("settingsGrid", tl("Grid color:"), tl("Matched to background"), &DefaultCanvasColors::grid);
    addColors("settingsBlockEditor", tl("Block editor background:"), tl("Matched to the drawing"), &DefaultCanvasColors::blockEditor)
        ->addBackgrounds();
    page->addWidget(note(tl(
        "These colors apply to drawings without colors of their own. Set those in File → Drawing Properties."
    )));
    page->addWidget(heading(tl("Show")));
    addCheck(page, "showGrid", tl("Drawing grid"), {}, &CanvasPreferences::grid);
    followKeys("showGrid", "mode.grid");
    addCheck(page, "showLineweights", tl("Lineweights"), {}, &CanvasPreferences::lineweights);
    addCheck(page, "fadeLocked", tl("Objects on locked layers faded"), {}, &CanvasPreferences::lockedFaded);
    addCheck(page, "showViewCube", tl("View cube in the corner"), {}, &CanvasPreferences::viewCube);
    addCheck(page, "showQuickProperties", tl("Quick properties beside the selected objects"), {}, &CanvasPreferences::quickProperties);
    followKeys("showQuickProperties", "mode.quickProperties");
    addCheck(page, "showSuggestions", tl("Suggested commands by the selected objects"), {}, &CanvasPreferences::suggestions);
    addCheck(page, "showAxes", tl("X and Y axis icon"), {}, &CanvasPreferences::axes);
    page->addStretch(1);
}

void SettingsPage::addCursorPage() {
    auto* page = addPage(tl("Cursor and Selection"), tl("Sizes on screen. They do not depend on the zoom of the drawing."));
    auto* sample = new QLabel;
    sample->setFixedSize(kSample);
    page->addWidget(sample);
    refreshers_.emplace_back([this, sample] { sample->setPixmap(cursorSample(preferences_, devicePixelRatioF())); });
    const QString px = QStringLiteral(" px");
    auto* form = addForm(page);
    addSize(form, "cursorArm", tl("Crosshair arms:"), &CanvasPreferences::cursorArm, kCursorArms, px);
    auto* arm = findChild<QSlider*>(QStringLiteral("cursorArm"));
    addSize(form, "pickBox", tl("Pickbox:"), &CanvasPreferences::pickBox, kPickBoxes, px);
    addSize(form, "gripSize", tl("Grips:"), &CanvasPreferences::grip, kGrips, px);
    addCheck(page, "cursorFull", tl("Crosshair across the whole drawing area"), {}, &CanvasPreferences::cursorFull);
    refreshers_.emplace_back([this, arm] { arm->setEnabled(!preferences_.cursorFull); });

    page->addWidget(heading(tl("Mouse wheel")));
    auto* wheel = addForm(page);
    addSize(wheel, "zoomStep", tl("Zoom speed:"), &CanvasPreferences::zoomStep, kZoomSteps, QStringLiteral(" %"));
    addCheck(page, "wheelReversed", tl("Reverse the direction: rolling forward zooms out"), {}, &CanvasPreferences::wheelReversed);
    page->addStretch(1);
}

void SettingsPage::addPrecisionPage() {
    auto* page = addPage(tl("Precision"), tl("The same switches as on the bottom bar. The program remembers them after closing."));
    page->addWidget(heading(tl("Cursor guides")));
    addCheck(page, "ortho", tl("Ortho mode: only horizontal and vertical"), {}, &CanvasPreferences::ortho);
    addCheck(page, "gridSnap", tl("Snap to grid nodes"), {}, [](CanvasPreferences& p) -> bool& {
        return p.snap.gridSnapEnabled;
    });
    addCheck(page, "polar", tl("Polar tracking: guide lines at chosen angles"), {}, &CanvasPreferences::polar);
    addCheck(
        page, "tracking", tl("Tracking from points of objects"),
        tl("Hold the cursor on a point for half a second and lines from that point will guide you."), &CanvasPreferences::tracking
    );
    followKeys("ortho", "mode.ortho");
    followKeys("gridSnap", "mode.snap");
    followKeys("polar", "mode.polar");
    followKeys("tracking", "mode.tracking");
    auto* form = addForm(page);
    auto* step = new QComboBox;
    step->setObjectName(QStringLiteral("polarStep"));
    for (const int degrees : kPolarSteps) {
        step->addItem(QStringLiteral("co %1°").arg(degrees), degrees);
    }
    form->addRow(tl("Tracking angles:"), step);
    connect(step, &QComboBox::currentIndexChanged, this, [this, step] {
        if (step->currentIndex() >= 0) {
            preferences_.polarStep = step->currentData().toDouble();
            edited();
        }
    });
    refreshers_.emplace_back([this, step] {
        step->setCurrentIndex(step->findData(static_cast<int>(std::lround(preferences_.polarStep))));
    });

    page->addWidget(heading(tl("Object snap")));
    addCheck(page, "osnap", tl("Snap to objects"), {}, [](CanvasPreferences& p) -> bool& { return p.snap.osnapEnabled; });
    followKeys("osnap", "mode.osnap");
    auto* grid = new QGridLayout;
    grid->setContentsMargins(20, 0, 0, 0);
    grid->setHorizontalSpacing(28);
    page->addLayout(grid);
    const int rows = static_cast<int>(kOsnapModes.size() + 1) / 2;
    for (int i = 0; i < static_cast<int>(kOsnapModes.size()); ++i) {
        const auto& mode = kOsnapModes[static_cast<std::size_t>(i)];
        auto* cell = new QVBoxLayout;
        grid->addLayout(cell, i % rows, i / rows);
        addCheck(cell, mode.label, tl(mode.label), {}, [flag = mode.flag](CanvasPreferences& p) -> bool& {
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
    addSize(sizes, "snapAperture", tl("Snap range:"), &CanvasPreferences::snapAperture, kSnapApertures, px);
    addSize(sizes, "snapMarker", tl("Marker size:"), &CanvasPreferences::snapMarker, kSnapMarkers, px);
    page->addStretch(1);
}

void SettingsPage::addFilesPage() {
    auto* page = addPage(tl("Files"), tl("Saving drawings."));
    auto* form = addForm(page);
    auto* autosave = new QComboBox;
    autosave->setObjectName(QStringLiteral("autosave"));
    autosave->addItem(tl("Never"), 0);
    for (const int minutes : {1, 2, 5, 10, 15, 30}) {
        autosave->addItem(minutes == 1 ? tl("Every minute") : tl("Every %1 min").arg(minutes), minutes);
    }
    form->addRow(tl("Automatic copy:"), autosave);
    connect(autosave, &QComboBox::currentIndexChanged, this, [this, autosave] {
        program_.autosaveMinutes = autosave->currentData().toInt();
        edited();
    });
    refreshers_.emplace_back([this, autosave] {
        if (autosave->findData(program_.autosaveMinutes) < 0) { // written by hand
            autosave->addItem(tl("Every %1 min").arg(program_.autosaveMinutes), program_.autosaveMinutes);
        }
        autosave->setCurrentIndex(autosave->findData(program_.autosaveMinutes));
    });
    page->addWidget(note(tl(
        "The copy is made in a separate file, your drawing does not change. If the program closes "
        "unexpectedly, it offers to open the copy at the next start."
    )));
    page->addWidget(heading(tl("Save a new drawing as")));
    auto* native = new QRadioButton{tl("PongoCAD drawing (.pongo): keeps everything")};
    auto* dxf = new QRadioButton{tl("DXF (.dxf): to exchange with AutoCAD")};
    dxf->setObjectName(QStringLiteral("saveAsDxf"));
    page->addWidget(native);
    page->addWidget(dxf);
    connect(dxf, &QRadioButton::toggled, this, [this](bool on) {
        program_.saveAsDxf = on;
        edited();
    });
    refreshers_.emplace_back([this, native, dxf] { (program_.saveAsDxf ? dxf : native)->setChecked(true); });
    page->addWidget(note(tl("This is only a suggestion: you can always choose the other format in the save window.")));
    page->addStretch(1);
}

void SettingsPage::addScriptsPage() {
    auto* page = addPage(tl("Scripts"), tl("Scripts are run by the Python installed on this computer."));
    auto* row = new QHBoxLayout;
    auto* path = new QLineEdit;
    path->setObjectName(QStringLiteral("pythonPath"));
    path->setReadOnly(true);
    path->setPlaceholderText(tl("Newest one found"));
    auto* choose = new QPushButton{tl("Choose...")};
    connect(choose, &QPushButton::clicked, this, &SettingsPage::choosePython);
    auto* find = new QPushButton{tl("Detect Automatically")};
    find->setObjectName(QStringLiteral("pythonFind"));
    connect(find, &QPushButton::clicked, this, [this] {
        program_.python.clear();
        edited();
    });
    row->addWidget(path, 1);
    row->addWidget(choose);
    row->addWidget(find);
    page->addWidget(new QLabel{tl("Python program:")});
    page->addLayout(row);
    auto* used = note({});
    used->setTextFormat(Qt::PlainText);
    page->addWidget(used);
    refreshers_.emplace_back([this, path, find, used] {
        path->setText(QDir::toNativeSeparators(program_.python));
        find->setEnabled(!program_.python.isEmpty());
        const auto python = automation::findPython();
        QString text = python ? tl("In use: %1").arg(QDir::toNativeSeparators(*python))
                              : tl("Python was not found. Install it from python.org or point to python.exe.");
        if (!program_.python.isEmpty() && python != program_.python) {
            text.prepend(tl("The chosen file cannot be run. "));
        }
        used->setText(text);
    });
    page->addStretch(1);
}

void SettingsPage::addChatPage(const ChatServices& chat) {
    chatPage_ = list_->count();
    auto* page = addPage(tl("AI Chat"), tl("A language model that answers and draws, in a panel beside the drawing."));
    auto* settings = new ChatPage{chat};
    page->addWidget(settings);
    page->addStretch(1);
    connect(settings, &ChatPage::edited, this, [this](bool on, const assistant::ChatChoice& choice, const QString& instructions) {
        program_.chat = on;
        program_.chatChoice = choice;
        program_.chatInstructions = instructions;
        edited();
    });
    connect(settings, &ChatPage::keyChanged, this, &SettingsPage::chatKeyChanged);
    connect(settings, &ChatPage::forgetChatsRequested, this, &SettingsPage::forgetChatsRequested);
    refreshers_.emplace_back([this, settings] { settings->setValue(program_); });
}

void SettingsPage::showChat() { list_->setCurrentRow(chatPage_); }

void SettingsPage::showShortcuts() { list_->setCurrentRow(shortcutsPage_); }

std::vector<SettingPlace> SettingsPage::places() const {
    std::vector<SettingPlace> out;
    for (int i = 0; i < pages_->count(); ++i) {
        const QString page = list_->item(i)->text();
        out.push_back({page, {}, pages_->widget(i)});
        for (auto* check : pages_->widget(i)->findChildren<QCheckBox*>()) {
            out.push_back({check->text(), page, check});
        }
        for (const auto* form : pages_->widget(i)->findChildren<QFormLayout*>()) {
            for (int row = 0; row < form->rowCount(); ++row) {
                const auto* item = form->itemAt(row, QFormLayout::LabelRole);
                const auto* label = item != nullptr ? qobject_cast<QLabel*>(item->widget()) : nullptr;
                auto* control = fieldOf(*form, row);
                if (label != nullptr && control != nullptr && !label->text().isEmpty()) {
                    out.push_back({QString{label->text()}.remove(QLatin1Char{':'}), page, control});
                }
            }
        }
    }
    return out;
}

void SettingsPage::showPlace(QWidget& control) {
    for (int i = 0; i < pages_->count(); ++i) {
        auto* page = pages_->widget(i);
        if (page != &control && !page->isAncestorOf(&control)) {
            continue;
        }
        list_->setCurrentRow(i);
        if (page != &control) {
            control.setFocus(Qt::ShortcutFocusReason);
            // A page shown for the first time has no places of controls yet.
            QTimer::singleShot(0, &control, [scroll = qobject_cast<QScrollArea*>(page), &control] { scroll->ensureWidgetVisible(&control); });
        }
        return;
    }
}

void SettingsPage::addShortcutsPage() {
    shortcutsPage_ = list_->count();
    auto* page = addPage(tl("Keyboard Shortcuts"), tl("Choose an action, then press the keys that should start it."));
    shortcuts_ = new ShortcutsPage;
    page->addWidget(shortcuts_, 1);
    connect(shortcuts_, &ShortcutsPage::edited, this, [this](const Shortcuts& now) {
        program_.shortcuts = now;
        edited();
    });
    refreshers_.emplace_back([this] { shortcuts_->setValue(program_.shortcuts); });
}

void SettingsPage::addGesturesPage() {
    auto* page = addPage(
        tl("Mouse Gestures"),
        tl("Hold the right button, move the mouse to one of the sides and let go. A click of the right button works as before.")
    );
    addCheck(page, "gestures", tl("Start commands with the right button held"), {}, &CanvasPreferences::gestures);
    gestures_ = new GesturesPage;
    page->addWidget(gestures_);
    page->addStretch(1);
    connect(gestures_, &GesturesPage::edited, this, [this](const MouseGestures& now) {
        program_.gestures = now;
        edited();
    });
    refreshers_.emplace_back([this] {
        gestures_->setValue(program_.gestures);
        gestures_->setEnabled(preferences_.gestures);
    });
}

void SettingsPage::setKeyActions(std::vector<KeyActionRow> rows) {
    gestures_->setActions(rows);
    shortcuts_->setActions(std::move(rows));
}

void SettingsPage::followKeys(const char* name, const char* action) {
    auto* check = findChild<QCheckBox*>(QString::fromLatin1(name));
    refreshers_.emplace_back([this, check, title = check->text(), id = QString::fromLatin1(action)] {
        check->setText(withKeys(title, program_.shortcuts.text(id)));
    });
}

void SettingsPage::addLanguagePage() {
    using core::text::Language;
    auto* page = addPage(tl("Language"), tl("Menus, windows, commands and the console in the chosen language."));
    auto* form = addForm(page);
    auto* combo = new QComboBox;
    combo->setObjectName(QStringLiteral("language"));
    combo->setMinimumWidth(200);
    for (const auto installed = InstalledLanguages::here(); const auto language : installed.all) {
        combo->addItem(nameOf(language), static_cast<int>(language));
    }
    form->addRow(tl("Language of the program:"), combo);
    auto* restart = new QLabel{tl("Close and start PongoCAD again to change the language.")};
    restart->setObjectName(QStringLiteral("languageRestart"));
    page->addWidget(restart);
    connect(combo, &QComboBox::currentIndexChanged, this, [this, combo] {
        program_.language = static_cast<Language>(combo->currentData().toInt());
        edited();
    });
    refreshers_.emplace_back([this, combo, restart] {
        combo->setCurrentIndex(combo->findData(static_cast<int>(program_.language)));
        restart->setVisible(program_.language != core::text::language());
    });
    page->addWidget(note(tl(
        "Command names and options are in the language of the program. The English ones always work after an "
        "underscore, e.g. the command _TRIM and the option _C."
    )));
    if (combo->count() == 1) {
        page->addWidget(note(tl("To add another language, run the installer of PongoCAD again.")));
    }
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
        this, tl("Choose the Python Program"), now ? QFileInfo{*now}.absolutePath() : QString{}, filter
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
        QMessageBox::Question, tl("Restore Defaults"),
        tl("Restore all settings on this page to their defaults? Drawings do not change."), QMessageBox::Yes | QMessageBox::No, this
    };
    box.button(QMessageBox::Yes)->setText(tl("Restore"));
    box.button(QMessageBox::No)->setText(tl("Cancel"));
    if (box.exec() == QMessageBox::Yes) {
        preferences_ = {};
        // To be still understood, and not to lose what the user has written.
        program_ = {.python = {}, .language = program_.language, .chatChoice = {}, .chatInstructions = program_.chatInstructions};
        edited();
    }
}

} // namespace pongocad::ui
