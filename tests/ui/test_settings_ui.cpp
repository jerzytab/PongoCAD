// OPTIONS: the tab with the settings, what it changes and what is remembered.

#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ObjectSnapDialog.hpp>
#include <pongocad/ui/SettingsPage.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <vector>
#include <QTemporaryDir>
#include <QLabel>
#include <QAbstractButton>
#include <QAction>
#include <QGroupBox>
#include <QMenu>
#include <QRegularExpression>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QShortcut>
#include <QSlider>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QWheelEvent>
#include <QMouseEvent>

using namespace pongocad;

namespace {

struct Desk {
    ui::MainWindow window;
    ui::CanvasWidget* canvas{window.findChild<ui::CanvasWidget*>()};
    QTabBar* tabs{window.findChild<QTabBar*>(QStringLiteral("drawingTabs"))};

    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    }
    template <typename T>
    T* find(const char* name) {
        auto* out = window.findChild<T*>(QString::fromLatin1(name));
        REQUIRE(out != nullptr);
        return out;
    }
    void closeTab(int index) { qobject_cast<QToolButton*>(tabs->tabButton(index, QTabBar::RightSide))->click(); }
};

} // namespace

TEST_CASE("Settings open in a tab after the drawings", "[ui][settings]") {
    Desk desk;
    desk.run("OPCJE");
    REQUIRE(desk.tabs->count() == 2);
    CHECK(desk.tabs->tabText(1) == QStringLiteral("Ustawienia"));
    CHECK(desk.tabs->currentIndex() == 1);
    desk.run("NOWY");
    REQUIRE(desk.tabs->count() == 3);
    CHECK(desk.tabs->currentIndex() == 1);
    CHECK(desk.tabs->tabText(2) == QStringLiteral("Ustawienia"));
    desk.run("USTAWIENIA"); // the same tab
    CHECK(desk.tabs->count() == 3);
    CHECK(desk.tabs->currentIndex() == 2);

    desk.closeTab(1); // the drawing; the settings stay in view
    REQUIRE(desk.tabs->count() == 2);
    CHECK(desk.tabs->currentIndex() == 1);
    desk.tabs->setCurrentIndex(0);
    desk.tabs->setCurrentIndex(1);
    CHECK(desk.find<ui::SettingsPage>("settingsPage")->isVisibleTo(&desk.window));
    desk.closeTab(1);
    CHECK(desk.tabs->count() == 1);
    CHECK(desk.tabs->currentIndex() == 0);
}

TEST_CASE("Closing the settings goes back to the drawing", "[ui][settings]") {
    Desk desk;
    desk.run("NOWY");
    desk.run("NOWY");
    desk.run("OP");
    desk.run("ZAMKNIJ");
    CHECK(desk.tabs->count() == 3); // the drawings stay
    CHECK(desk.tabs->currentIndex() == 2);
}

TEST_CASE("Settings work at once and are remembered", "[ui][settings]") {
    {
        Desk desk;
        desk.run("OPCJE");
        desk.find<QCheckBox>("showGrid")->setChecked(false);
        desk.find<QCheckBox>("ortho")->setChecked(true);
        desk.find<QCheckBox>("osnapMode4")->setChecked(true); // quadrants
        desk.find<QSlider>("pickBox")->setValue(20);
        desk.find<QComboBox>("polarStep")->setCurrentText(QStringLiteral("co 45°"));
        desk.find<QComboBox>("settingsBackground")->setCurrentText(QStringLiteral("Biały"));
        desk.find<QComboBox>("settingsBlockEditor")->setCurrentText(QStringLiteral("Kremowy"));
        CHECK_FALSE(desk.canvas->isGridVisible());
        CHECK(desk.canvas->isOrthoEnabled());
        CHECK(desk.canvas->snapSettings().quadrant);
        CHECK(desk.canvas->polarStepDegrees() == 45.0);
        CHECK(desk.canvas->colors().background == QColor{Qt::white});
        CHECK(desk.canvas->preferences().pickBox == 20);
        desk.find<QComboBox>("autosave")->setCurrentText(QStringLiteral("Co 15 min"));
        desk.find<QRadioButton>("saveAsDxf")->setChecked(true);
    }
    Desk next;
    CHECK_FALSE(next.canvas->isGridVisible());
    CHECK(next.canvas->isOrthoEnabled());
    CHECK(next.canvas->snapSettings().quadrant);
    CHECK(next.canvas->colors().background == QColor{Qt::white});
    CHECK(ui::DefaultCanvasColors::load().blockEditor == core::geometry::Rgb{0xfb, 0xf6, 0xe6});
    CHECK(ui::ProgramSettings::load() == ui::ProgramSettings{.autosaveMinutes = 15, .saveAsDxf = true});

    next.run("OPCJE");
    CHECK(next.find<QSlider>("pickBox")->value() == 20);
    QTimer::singleShot(0, &next.window, [] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        REQUIRE(box != nullptr);
        box->button(QMessageBox::Yes)->click();
    });
    next.find<QPushButton>("settingsDefaults")->click();
    CHECK(next.canvas->preferences() == ui::CanvasPreferences{});
    CHECK(ui::CanvasPreferences::load() == ui::CanvasPreferences{});
    CHECK(ui::ProgramSettings::load() == ui::ProgramSettings{});
    CHECK(next.find<QComboBox>("autosave")->currentData().toInt() == 5);
}

TEST_CASE("Status bar, keys, commands and settings agree", "[ui][settings]") {
    Desk desk;
    desk.run("NOWY");
    const auto press = [&](Qt::Key key) {
        for (auto* shortcut : desk.window.findChildren<QShortcut*>()) {
            if (shortcut->key() == QKeySequence{key}) {
                emit shortcut->activated();
            }
        }
    };
    press(Qt::Key_F3);
    press(Qt::Key_F8);
    CHECK_FALSE(desk.canvas->isOsnapEnabled());
    CHECK(desk.canvas->isOrthoEnabled());
    desk.run("SIATKA");
    desk.run("OPCJE");
    CHECK_FALSE(desk.find<QCheckBox>("osnap")->isChecked());
    CHECK_FALSE(desk.find<QCheckBox>("osnapMode0")->isEnabled());
    CHECK(desk.find<QCheckBox>("ortho")->isChecked());
    CHECK_FALSE(desk.find<QCheckBox>("showGrid")->isChecked());
    press(Qt::Key_F8); // only on a drawing
    CHECK(desk.canvas->isOrthoEnabled());
    desk.find<QCheckBox>("ortho")->setChecked(false);
    desk.tabs->setCurrentIndex(1);
    press(Qt::Key_F8); // the button on the status bar knew
    CHECK(desk.canvas->isOrthoEnabled());
}

TEST_CASE("OSNAP opens its window, and the console takes a list", "[ui][settings][snap]") {
    Desk desk;
    desk.run("NOWY");
    const auto before = desk.canvas->snapSettings();
    const auto inWindow = [&](const std::function<void(ui::ObjectSnapDialog&)>& act) {
        bool seen = false;
        QTimer::singleShot(0, &desk.window, [&] {
            auto* dialog = qobject_cast<ui::ObjectSnapDialog*>(QApplication::activeModalWidget());
            REQUIRE(dialog != nullptr);
            seen = true;
            act(*dialog);
        });
        desk.run("OBIEKT");
        CHECK(seen);
    };
    inWindow([](auto& dialog) {
        dialog.template findChild<QPushButton*>(QStringLiteral("osnapNone"))->click();
        dialog.reject();
    });
    CHECK(desk.canvas->snapSettings() == before);
    inWindow([](auto& dialog) {
        dialog.template findChild<QPushButton*>(QStringLiteral("osnapNone"))->click();
        dialog.template findChild<QCheckBox*>(QStringLiteral("osnapPoint1"))->setChecked(true);
        dialog.template findChild<QCheckBox*>(QStringLiteral("osnapPages"))->setChecked(false);
        dialog.accept();
    });
    CHECK(desk.canvas->snapSettings().midpoint);
    CHECK_FALSE(desk.canvas->snapSettings().endpoint);
    CHECK_FALSE(desk.canvas->snapSettings().pageLines);
    CHECK(ui::CanvasPreferences::load().snap == desk.canvas->snapSettings());

    desk.run("-OBIEKT");
    REQUIRE(desk.canvas->submitToolInput(QStringLiteral("kon,cen")));
    CHECK(desk.canvas->activeDrawTool() == ui::ActiveDrawTool::None);
    CHECK(desk.canvas->snapSettings().endpoint);
    CHECK(desk.canvas->snapSettings().center);
    CHECK_FALSE(desk.canvas->snapSettings().midpoint);
    CHECK(desk.window.findChild<ui::CommandLineDock*>()->history().contains(QStringLiteral("-OBIEKT Punkty teraz: KON,CEN")));
}

TEST_CASE("The language is chosen in the settings and used by the console", "[ui][settings][language]") {
    using core::text::Language;
    {
        Desk desk;
        desk.run("OPCJE");
        auto* restart = desk.find<QLabel>("languageRestart");
        CHECK(restart->isHidden());
        desk.find<QComboBox>("language")->setCurrentIndex(1);
        CHECK_FALSE(restart->isHidden());
        CHECK(core::text::language() == Language::Polish); // until the next start
        desk.run("NOWY");
        const auto* dock = desk.window.findChild<ui::CommandLineDock*>();
        desk.run("TRIM");
        CHECK(desk.canvas->activeDrawTool() == ui::ActiveDrawTool::None);
        CHECK(dock->history().contains(QStringLiteral("„TRIM” to angielska nazwa polecenia. Wpisz PRZETNIJ albo _TRIM.")));
        desk.run("_TRIM");
        CHECK(desk.canvas->activeDrawTool() == ui::ActiveDrawTool::Trim);
    }
    CHECK(ui::ProgramSettings::load().language == Language::English);
    core::text::setLanguage(Language::English);
    {
        Desk desk;
        desk.run("NEW");
        auto* dock = desk.window.findChild<ui::CommandLineDock*>();
        REQUIRE(dock != nullptr);
        for (const char* line : {"LINE", "0,0", "10,0", "10,10", "C"}) {
            emit dock->commandSubmitted(QString::fromLatin1(line));
        }
        CHECK(dock->history().contains(QStringLiteral("Command: LINE")));
        CHECK(dock->history().contains(QStringLiteral("Specify the next point or [Close/Undo]: ")));
        INFO(dock->history().toStdString());
        CHECK_FALSE(dock->history().contains(QStringLiteral("Określ")));
        desk.canvas->setTypedInput(QStringLiteral("TRI"));
        CHECK(desk.canvas->suggestedCommands().value(0) == QStringLiteral("TRIM"));
        desk.canvas->setTypedInput(QStringLiteral("_TRI"));
        CHECK(desk.canvas->suggestedCommands().value(0) == QStringLiteral("_TRIM"));
        desk.run("_TRIM");
        CHECK(desk.canvas->activeDrawTool() == ui::ActiveDrawTool::Trim);
        desk.canvas->cancelActiveTool();
        desk.canvas->selectAll();
        desk.run("E"); // ERASE, and again
        desk.run("");
        CHECK_FALSE(dock->history().contains(QStringLiteral("ELLIPSE")));
        desk.canvas->cancelActiveTool();
        desk.run("PRZETNIJ");
        CHECK(desk.canvas->activeDrawTool() == ui::ActiveDrawTool::None);
        CHECK(dock->history().contains(QStringLiteral("Type TRIM.")));
        const auto actions = desk.window.findChildren<QAction*>(); // these know the names in the code
        const auto line = std::ranges::find_if(actions, [](const auto* a) { return a->property("pongoCommand") == QStringLiteral("LINE"); });
        REQUIRE((line != actions.end()));
        (*line)->trigger();
        CHECK(desk.canvas->activeDrawTool() == ui::ActiveDrawTool::Line);
        desk.canvas->cancelActiveTool();
        desk.run(""); // again
        CHECK(desk.canvas->activeDrawTool() == ui::ActiveDrawTool::Line);
    }
    core::text::setLanguage(Language::Polish);
}

TEST_CASE("Only the languages chosen in the installer are used", "[ui][settings][language]") {
    using core::text::Language;
    const QTemporaryDir folder;
    int count = 0;
    // A new file each time: QSettings takes one of the same size and time for the one it has read.
    const auto written = [&](const QByteArray& text) {
        const auto file = folder.filePath(QStringLiteral("languages%1.ini").arg(++count));
        QFile out{file};
        REQUIRE(out.open(QIODevice::WriteOnly));
        out.write("[languages]\r\n" + text); // as Inno Setup writes it
        out.close();
        return ui::InstalledLanguages::of(file);
    };
    using Languages = std::vector<Language>;
    const auto none = ui::InstalledLanguages::of(folder.filePath(QStringLiteral("languages.ini"))); // the ZIP archive
    CHECK(none.all == Languages{Language::Polish, Language::English});
    CHECK(none.first == Language::Polish);

    const auto english = written("installed=en\r\nfirst=en\r\n");
    CHECK(english.all == Languages{Language::English});
    CHECK(english.first == Language::English);
    CHECK(english.orOther(Language::Polish) == Language::English);

    const auto polish = written("installed=pl\r\nfirst=en\r\n");
    CHECK(polish.all == Languages{Language::Polish});
    CHECK(polish.first == Language::Polish);

    const auto both = written("installed=en,pl\r\nfirst=pl\r\n");
    CHECK(both.all == Languages{Language::English, Language::Polish});
    CHECK(both.first == Language::Polish);
    CHECK(both.orOther(Language::English) == Language::English);

    // One that this version does not know.
    CHECK(written("installed=xx,en\r\nfirst=xx\r\n").all == Languages{Language::English});
    CHECK(written("installed=xx\r\n").all == none.all);
}

TEST_CASE("Nothing in the window stays in the other language", "[ui][settings][language]") {
    const auto language = GENERATE(core::text::Language::English, core::text::Language::Polish);
    const bool inEnglish = language == core::text::Language::English;
    core::text::setLanguage(language);
    {
        Desk desk;
        desk.run(inEnglish ? "NEW" : "_NEW");
        for (const char* line : {inEnglish ? "CIRCLE" : "_CIRCLE", "0,0", "5"}) {
            emit desk.window.findChild<ui::CommandLineDock*>()->commandSubmitted(QString::fromLatin1(line));
        }
        desk.canvas->selectAll();
        QStringList seen;
        const auto look = [&](QObject& root) {
            for (const auto* action : root.findChildren<QAction*>()) {
                seen << action->text() << action->toolTip();
            }
            for (const auto* widget : root.findChildren<QWidget*>()) {
                seen << widget->toolTip() << widget->windowTitle();
                if (const auto* menu = qobject_cast<const QMenu*>(widget)) {
                    seen << menu->title();
                } else if (const auto* button = qobject_cast<const QAbstractButton*>(widget)) {
                    seen << button->text();
                } else if (const auto* label = qobject_cast<const QLabel*>(widget)) {
                    seen << label->text();
                } else if (const auto* group = qobject_cast<const QGroupBox*>(widget)) {
                    seen << group->title();
                } else if (const auto* combo = qobject_cast<const QComboBox*>(widget)) {
                    for (int i = 0; i < combo->count(); ++i) {
                        seen << combo->itemText(i) << combo->itemData(i, Qt::ToolTipRole).toString();
                    }
                }
            }
        };
        look(desk.window);
        for (const char* command :
             {"UNITS", "STYLE", "DIMSTYLE", "TABLESTYLE", "LAYERSTATE", "LAYER", "QSELECT", "TABLE", "BLOCK", "DWGPROPS",
              "LINETYPE", "GRADIENT", "HATCH", "PLOT", "ABOUT", "OPTIONS"}) {
            INFO(command);
            bool opened = false;
            QTimer::singleShot(0, [&] {
                if (auto* dialog = QApplication::activeModalWidget()) {
                    opened = true;
                    seen << dialog->windowTitle();
                    look(*dialog);
                    dialog->close();
                }
            });
            desk.run((std::string{inEnglish ? "" : "_"} + command).c_str());
            QApplication::processEvents();
            CHECK((opened || std::string_view{command} == "OPTIONS"));
        }
        look(desk.window);
        CHECK(seen.size() > 2000);
        static const QRegularExpression polish{QStringLiteral("[ąćęłńśźżĄĆĘŁŃŚŹŻ]|ó")};
        seen.removeDuplicates();
        for (const auto& text : seen) {
            const auto utf8 = text.toStdString();
            if (!inEnglish && (utf8 == "Style" || utf8 == "Continuous")) {
                continue; // Polish for "Styles"; the name of a linetype
            }
            INFO(utf8);
            CHECK((inEnglish ? core::text::english(utf8) : core::text::polish(utf8)).value_or(utf8) == utf8);
            if (inEnglish && text.contains(polish) && !text.contains(QStringLiteral("Podkład"))) {
                CHECK_FALSE(text.contains(polish));
            }
        }
    }
    core::text::setLanguage(core::text::Language::Polish);
}

TEST_CASE("Stored sizes out of range are not used", "[ui][settings]") {
    QSettings{}.setValue(QStringLiteral("cursor/pickBox"), 5000);
    QSettings{}.setValue(QStringLiteral("cursor/grip"), QStringLiteral("bzdura"));
    QSettings{}.setValue(QStringLiteral("precision/polarStep"), 0.0);
    const auto loaded = ui::CanvasPreferences::load();
    CHECK(loaded.pickBox == ui::kPickBoxes.most);
    CHECK(loaded.grip >= ui::kGrips.least);
    CHECK(loaded.polarStep == 1.0);
}

TEST_CASE("Pick box and wheel follow the settings", "[ui][settings]") {
    core::model::Document document;
    document.addEntity(core::geometry::LineSegment{{-100.0, 0.0}, {100.0, 0.0}});
    core::commands::UndoStack undo;
    ui::CanvasWidget canvas;
    canvas.setDocumentAndUndoStack(&document, &undo);
    canvas.resize(400, 300);
    canvas.zoomExtents();
    const auto clickOver = [&](double pixels) {
        canvas.clearSelection();
        const QPointF at = canvas.worldToScreen({20.0, 0.0}) - QPointF{0.0, pixels};
        for (const auto type : {QEvent::MouseMove, QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            const auto button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
            QMouseEvent event{type, at, at, button, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier};
            QCoreApplication::sendEvent(&canvas, &event);
        }
        const auto count = canvas.selectedEntityIds().size();
        canvas.cancelActiveTool();
        return count;
    };
    CHECK(clickOver(5.0) == 1);
    auto preferences = canvas.preferences();
    preferences.pickBox = 30;
    preferences.wheelReversed = true;
    preferences.zoomStep = 50;
    canvas.setPreferences(preferences);
    CHECK(clickOver(15.0) == 1);

    const double before = canvas.viewport().pixelsPerUnit();
    const QPointF middle{200.0, 150.0};
    QWheelEvent wheel{middle, middle, {}, {0, 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false};
    QCoreApplication::sendEvent(&canvas, &wheel);
    CHECK(core::geometry::isClose(canvas.viewport().pixelsPerUnit(), before / 1.5, 1e-9));
}
