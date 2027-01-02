// Shortcuts: the defaults, their changes in the settings and what they start.

#include <pongocad/tools/CommandCatalog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/Shortcuts.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QTabBar>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>

#include <set>
#include <vector>

using namespace pongocad;
using ui::Shortcuts;

namespace {

QKeySequence keys(const char* text) {
    return QKeySequence{QString::fromLatin1(text)};
}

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
    /// How many shortcuts wait for the keys; starts the first one.
    int press(const char* text) {
        QShortcut* first = nullptr;
        int count = 0;
        for (auto* shortcut : window.findChildren<QShortcut*>()) {
            if (shortcut->key() == keys(text)) {
                first = first == nullptr ? shortcut : first;
                ++count;
            }
        }
        if (first != nullptr) {
            emit first->activated();
        }
        return count;
    }
    void choose(const char* command) {
        auto* list = find<QTreeWidget>("shortcutList");
        for (int i = 0; i < list->topLevelItemCount(); ++i) {
            if (list->topLevelItem(i)->text(1) == QString::fromUtf8(command)) {
                list->setCurrentItem(list->topLevelItem(i));
                return;
            }
        }
        FAIL("no such row: " << command);
    }
    void assign(const char* text) {
        find<QKeySequenceEdit>("shortcutKeys")->setKeySequence(keys(text));
        find<QPushButton>("shortcutAssign")->click();
    }
    QString menuKeys(const char* command) {
        for (const auto* action : window.findChildren<QAction*>()) {
            if (action->property("pongoCommand") == QString::fromLatin1(command) && qobject_cast<QMenu*>(action->parent())) {
                return action->shortcut().toString();
            }
        }
        return QStringLiteral("no such item");
    }
};

} // namespace

TEST_CASE("Every default shortcut is allowed and belongs to one action", "[ui][shortcuts]") {
    const Shortcuts shortcuts;
    std::set<QString> seen;
    for (const auto& [action, all] : shortcuts.all()) {
        INFO(action.toStdString());
        const bool known = action.contains(u'.')
            ? std::ranges::any_of(ui::keyActions(), [&](const auto& one) { return action == QLatin1String{one.id}; })
            : tools::findCommand(tools::standardCommands(), action.toStdString()) != nullptr;
        CHECK(known);
        for (const auto& one : all) {
            CHECK(Shortcuts::refusal(one).isEmpty());
            CHECK(seen.insert(one.toString()).second);
        }
    }
    CHECK(shortcuts.of(QStringLiteral("mode.osnap")).size() == 2);
    CHECK(shortcuts.of(QStringLiteral("tool.cancel")).size() == 2);
    CHECK_FALSE(shortcuts.isChanged());
}

TEST_CASE("Keys needed for typing are not shortcuts", "[ui][shortcuts]") {
    for (const char* free : {"F5", "Shift+F3", "Ctrl+L", "Ctrl+Shift+1", "Ctrl+;", "Del", "PgUp"}) {
        INFO(free);
        CHECK(Shortcuts::refusal(keys(free)).isEmpty());
    }
    for (const char* taken : {"A", "Shift+A", "5", "Space", "Return", "Esc", "Tab", "Up", "Ctrl+Alt+A", "Alt+F", "Alt+F4", "Meta+E", "Ctrl+K, Ctrl+L"}) {
        INFO(taken);
        CHECK_FALSE(Shortcuts::refusal(keys(taken)).isEmpty());
    }
}

TEST_CASE("Changed shortcuts are taken over, stored and restored", "[ui][shortcuts]") {
    Shortcuts shortcuts;
    shortcuts.set(QStringLiteral("LINE"), {keys("Ctrl+L"), keys("Ctrl+;"), keys("F7")});
    CHECK(shortcuts.actionWith(keys("F7")) == QStringLiteral("LINE"));
    CHECK(shortcuts.of(QStringLiteral("mode.grid")) == Shortcuts::Keys{keys("Ctrl+G")});
    shortcuts.set(QStringLiteral("ERASE"), {});
    shortcuts.save();
    CHECK(Shortcuts::load() == shortcuts);

    shortcuts.restore(QStringLiteral("mode.grid")); // takes F7 back
    CHECK_FALSE(shortcuts.isChanged(QStringLiteral("mode.grid")));
    CHECK(shortcuts.of(QStringLiteral("LINE")).size() == 2);
    Shortcuts{}.save();
    CHECK(Shortcuts::load() == Shortcuts{});

    QSettings{}.setValue(QStringLiteral("shortcuts/ARC"), QStringLiteral("A; Ctrl+Z; nonsense"));
    const auto loaded = Shortcuts::load();
    CHECK(loaded.of(QStringLiteral("ARC")) == Shortcuts::Keys{keys("Ctrl+Z")});
    CHECK(loaded.of(QStringLiteral("UNDO")).isEmpty());
}

TEST_CASE("Shortcuts start commands and switches", "[ui][shortcuts]") {
    Desk desk;
    CHECK(desk.press("Ctrl+1") == 1); // nothing to do on the start page
    CHECK(desk.press("Ctrl+N") == 1);
    REQUIRE(desk.tabs->count() == 2);
    auto* properties = desk.find<QDockWidget>("PropertiesPanel");
    CHECK(properties->isHidden());
    desk.press("Ctrl+1");
    CHECK_FALSE(properties->isHidden());

    auto* console = desk.window.findChild<ui::CommandLineDock*>();
    desk.press("Ctrl+9");
    CHECK(console->isHidden());
    desk.press("Ctrl+N"); // stays so in the next drawing
    CHECK(console->isHidden());
    desk.press("Ctrl+9");
    CHECK_FALSE(console->isHidden());

    const auto bars = [&] {
        const auto all = desk.window.findChildren<QToolBar*>(Qt::FindDirectChildrenOnly);
        return std::ranges::count_if(all, [](const auto* bar) { return !bar->isHidden(); });
    };
    const auto before = bars();
    REQUIRE(before > 3);
    desk.press("Ctrl+0");
    CHECK(bars() == 0);
    CHECK(properties->isHidden());
    desk.press("Ctrl+Tab"); // the start page
    desk.press("Ctrl+Shift+Tab");
    CHECK(bars() == 0);
    desk.press("Ctrl+0");
    CHECK(bars() == before);
    CHECK_FALSE(properties->isHidden());
    desk.press("Ctrl+Shift+H");
    CHECK(properties->isHidden());
    desk.press("Ctrl+Shift+H");
    CHECK_FALSE(properties->isHidden());

    desk.press("Ctrl+F");
    CHECK_FALSE(desk.canvas->isOsnapEnabled());
    desk.run("LINIA");
    desk.press("F8"); // the command goes on
    CHECK(desk.canvas->isOrthoEnabled());
    CHECK(desk.canvas->activeDrawTool() == ui::ActiveDrawTool::Line);
    desk.press("Ctrl+[");
    CHECK(desk.canvas->activeDrawTool() == ui::ActiveDrawTool::None);

    desk.run("OPCJE");
    CHECK(properties->isHidden()); // the settings have no panels
    desk.press("Ctrl+1"); // only on a drawing
    CHECK(properties->isHidden());
}

TEST_CASE("Layouts are changed with keys", "[ui][shortcuts]") {
    Desk desk;
    desk.run("NOWY");
    desk.run("NOWYUKŁAD");
    const auto isOn = [&](const char* tab) {
        return desk.find<QToolButton>(tab)->styleSheet() != desk.find<QToolButton>(std::string_view{tab} == "layoutTab0" ? "layoutTab1" : "layoutTab0")->styleSheet()
            && desk.find<QToolButton>(tab)->styleSheet().contains(QStringLiteral("border-top"));
    };
    CHECK(isOn("layoutTab1"));
    desk.press("Ctrl+PgUp");
    CHECK(isOn("layoutTab0"));
    desk.press("Ctrl+PgUp"); // the first one
    CHECK(isOn("layoutTab0"));
    desk.press("Ctrl+PgDown");
    CHECK(isOn("layoutTab1"));
}

TEST_CASE("Shortcuts are changed in the settings and shown everywhere", "[ui][shortcuts]") {
    {
        Desk desk;
        desk.run("NOWY");
        CHECK(desk.menuKeys("PROPERTIES") == QStringLiteral("Ctrl+1"));
        CHECK(desk.menuKeys("QUIT") == QStringLiteral("Ctrl+Q"));
        CHECK(desk.menuKeys("HELP") == QStringLiteral("F1"));
        desk.run("OPCJE");
        desk.choose("LINIA");
        auto* note = desk.find<QLabel>("shortcutNote");
        auto* assign = desk.find<QPushButton>("shortcutAssign");
        auto* field = desk.find<QKeySequenceEdit>("shortcutKeys");
        field->setKeySequence(keys("L"));
        CHECK_FALSE(assign->isEnabled());
        field->setKeySequence(keys("Ctrl+L"));
        CHECK(note->text() == QStringLiteral("Ctrl+L jest wolne."));
        assign->click();
        CHECK(desk.menuKeys("LINE") == QStringLiteral("Ctrl+L"));
        field->setKeySequence(keys("F7"));
        INFO(note->text().toStdString());
        CHECK(note->text().contains(QStringLiteral("Wyświetlanie siatki")));
        assign->click();
        CHECK(desk.find<QCheckBox>("showGrid")->text() == QStringLiteral("Siatkę (Ctrl+G)"));
        desk.choose("WŁAŚCIWOŚCI");
        for (auto* remove : desk.window.findChildren<QPushButton*>(QStringLiteral("shortcutRemove"))) {
            if (!remove->isHidden()) {
                remove->click();
            }
        }
        CHECK(desk.menuKeys("PROPERTIES").isEmpty());
        CHECK(desk.press("Ctrl+1") == 0);
    }
    Desk desk; // remembered
    desk.run("NOWY");
    CHECK(desk.press("F7") == 1);
    CHECK(desk.canvas->activeDrawTool() == ui::ActiveDrawTool::Line);
    CHECK(desk.canvas->isGridVisible());
    desk.canvas->cancelActiveTool();
    desk.run("OPCJE");
    desk.choose("LINIA");
    desk.find<QPushButton>("shortcutRestore")->click();
    CHECK(desk.press("Ctrl+L") == 0);
    CHECK(desk.press("F7") == 0); // given up, not given back
    desk.find<QPushButton>("shortcutRestoreAll")->click();
    CHECK(desk.press("F7") == 1);
    CHECK(desk.menuKeys("PROPERTIES") == QStringLiteral("Ctrl+1"));
    CHECK(Shortcuts::load() == Shortcuts{});
}

TEST_CASE("The right button drawn to a side starts a command", "[ui][gestures]") {
    QSettings{}.clear(); // each part begins anew
    Desk desk;
    desk.window.show();
    desk.run("_NEW");
    auto* canvas = desk.canvas;
    int menus = 0;
    QObject::disconnect(canvas, &ui::CanvasWidget::canvasContextMenuRequested, &desk.window, nullptr); // it would wait for a click
    QObject::connect(canvas, &ui::CanvasWidget::canvasContextMenuRequested, canvas, [&] { ++menus; });
    const QPointF from = canvas->rect().center();
    const auto mouse = [&](QEvent::Type type, const QPointF& at, Qt::MouseButton button = Qt::RightButton) {
        const auto held = type == QEvent::MouseButtonRelease ? Qt::MouseButtons{} : Qt::MouseButtons{Qt::RightButton};
        QMouseEvent event{type, at, canvas->mapToGlobal(at), type == QEvent::MouseMove ? Qt::NoButton : button, held, Qt::NoModifier};
        QApplication::sendEvent(canvas, &event);
    };
    const auto askForMenu = [&] {
        QContextMenuEvent event{QContextMenuEvent::Mouse, from.toPoint(), canvas->mapToGlobal(from.toPoint())};
        QApplication::sendEvent(canvas, &event);
    };
    const bool menuAtPress = GENERATE(false, true); // Windows and Linux
    const auto drag = [&](std::initializer_list<QPointF> ways) {
        mouse(QEvent::MouseButtonPress, from);
        if (menuAtPress) {
            askForMenu();
        }
        QPointF at = from;
        for (const auto& way : ways) {
            at = from + way;
            mouse(QEvent::MouseMove, at);
        }
        CHECK(menus == 0);
        mouse(QEvent::MouseButtonRelease, at);
        if (!menuAtPress) {
            askForMenu();
        }
        QApplication::processEvents();
    };
    std::vector<QString> started;
    QObject::connect(canvas, &ui::CanvasWidget::gestureMade, canvas, [&](int side) { started.push_back(QString::number(side)); });

    SECTION("a click is a click") {
        drag({{5, 3}});
        CHECK(menus == 1);
        menus = 0;
        drag({{0, 20}}); // not far enough
        CHECK(menus == 1);
        CHECK(started.empty());
    }
    SECTION("each side") {
        drag({{0, -80}});
        drag({{80, -80}});
        drag({{80, 5}});
        drag({{80, 80}});
        drag({{-5, 80}});
        drag({{-80, 80}});
        drag({{-80, 0}});
        drag({{-80, -80}});
        CHECK(started == std::vector<QString>{"0", "1", "2", "3", "4", "5", "6", "7"});
        CHECK(menus == 0);
    }
    SECTION("the command") {
        drag({{0, -20}, {0, -80}});
        CHECK(canvas->activeDrawTool() == ui::ActiveDrawTool::Line);
        drag({{-60, -60}}); // in place of the one under way
        CHECK(canvas->activeDrawTool() == ui::ActiveDrawTool::Circle);
    }
    SECTION("given up") {
        drag({{0, -80}, {0, -4}});
        mouse(QEvent::MouseButtonPress, from);
        mouse(QEvent::MouseMove, from + QPointF{0, -80});
        QKeyEvent escape{QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier};
        QApplication::sendEvent(canvas, &escape);
        mouse(QEvent::MouseButtonRelease, from + QPointF{0, -80});
        askForMenu();
        QApplication::processEvents();
        CHECK(started.empty());
        CHECK(menus == 0);
        drag({{1, 1}});
        CHECK(menus == 1);
    }
    SECTION("switched off") {
        auto preferences = canvas->preferences();
        preferences.gestures = false;
        canvas->setPreferences(preferences);
        mouse(QEvent::MouseButtonPress, from);
        mouse(QEvent::MouseMove, from + QPointF{0, -80});
        mouse(QEvent::MouseButtonRelease, from + QPointF{0, -80});
        QApplication::processEvents();
        CHECK(started.empty());
    }
}

TEST_CASE("Gestures are chosen in the settings", "[ui][gestures]") {
    {
        Desk desk;
        desk.run("_OPTIONS");
        auto* up = desk.find<QComboBox>("gesture0");
        CHECK(up->currentData().toString() == QStringLiteral("LINE"));
        CHECK_FALSE(desk.find<QPushButton>("gesturesRestore")->isEnabled());
        up->lineEdit()->setText(QStringLiteral("nothing like that"));
        emit up->lineEdit()->editingFinished();
        CHECK(up->currentData().toString() == QStringLiteral("LINE"));
        CHECK(up->lineEdit()->text() == up->itemText(up->currentIndex()));
        up->lineEdit()->setText(up->itemText(up->findData(QStringLiteral("ARC"))));
        emit up->lineEdit()->editingFinished();
        auto* down = desk.find<QComboBox>("gesture4");
        emit down->activated(0);
        CHECK(ui::MouseGestures::load().at(0) == QStringLiteral("ARC"));
        CHECK(ui::MouseGestures::load().at(4).isEmpty());
    }
    Desk next;
    next.run("_OPTIONS");
    CHECK(next.find<QComboBox>("gesture0")->currentData().toString() == QStringLiteral("ARC"));
    CHECK(next.find<QComboBox>("gesture4")->currentIndex() == 0);
    next.find<QPushButton>("gesturesRestore")->click();
    CHECK(ui::MouseGestures::load() == ui::MouseGestures{});
    next.find<QCheckBox>("gestures")->setChecked(false);
    CHECK_FALSE(next.canvas->preferences().gestures);
    CHECK_FALSE(next.find<QComboBox>("gesture0")->isEnabled());
}
