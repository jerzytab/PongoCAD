// Shortcuts: the defaults, their changes in the settings and what they start.

#include <microcad/tools/CommandCatalog.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/CommandLineDock.hpp>
#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/Shortcuts.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QCheckBox>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QTabBar>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>

#include <set>

using namespace microcad;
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
            if (action->property("mcadCommand") == QString::fromLatin1(command) && qobject_cast<QMenu*>(action->parent())) {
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
    desk.press("Ctrl+1"); // only on a drawing
    CHECK_FALSE(properties->isHidden());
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
        CHECK(desk.menuKeys("WORKSHOP").isEmpty()); // not there yet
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
