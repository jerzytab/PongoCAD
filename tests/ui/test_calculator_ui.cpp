#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/ui/CalculatorPanel.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QComboBox>
#include <QCoreApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QSettings>
#include <QToolButton>

using microcad::ui::CalculatorPanel;
using microcad::ui::CanvasWidget;
namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;

namespace {

void press(QWidget& to, int key, const QString& text = {}) {
    QKeyEvent event{QEvent::KeyPress, key, Qt::NoModifier, text};
    QCoreApplication::sendEvent(&to, &event);
}

void click(CanvasWidget& canvas, const geo::Vec2& world) {
    const auto at = canvas.worldToScreen(world);
    QMouseEvent event{QEvent::MouseButtonPress, at, at, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
    QCoreApplication::sendEvent(&canvas, &event);
}

struct Calculator {
    CalculatorPanel panel;
    QLineEdit* input{panel.findChild<QLineEdit*>(QStringLiteral("calcInput"))};
    QListWidget* history{panel.findChild<QListWidget*>(QStringLiteral("calcHistory"))};
    QLabel* message{panel.findChild<QLabel*>(QStringLiteral("calcMessage"))};

    void key(const char* label) {
        for (auto* button : panel.findChildren<QToolButton*>()) {
            if (button->text() == QString::fromUtf8(label)) {
                button->click();
                return;
            }
        }
        FAIL("no key " << label);
    }
};

} // namespace

TEST_CASE("The calculator counts what is typed and keeps the history", "[ui][calculator]") {
    Calculator c;
    c.input->setText(QStringLiteral("2*(3+4)"));
    CHECK(c.message->text() == QStringLiteral("= 14"));
    press(*c.input, Qt::Key_Return);
    CHECK(c.input->text() == QStringLiteral("14"));
    REQUIRE(c.history->count() == 1);
    CHECK(c.history->item(0)->text() == QStringLiteral("2*(3+4) = 14"));

    press(*c.input, Qt::Key_Plus, QStringLiteral("+")); // goes on with the result
    press(*c.input, Qt::Key_1, QStringLiteral("1"));
    CHECK(c.input->text() == QStringLiteral("14+1"));
    press(*c.input, Qt::Key_Return);
    CHECK(c.input->text() == QStringLiteral("15"));
    press(*c.input, Qt::Key_7, QStringLiteral("7")); // begins anew
    CHECK(c.input->text() == QStringLiteral("7"));

    c.input->setText(QStringLiteral("1/0"));
    press(*c.input, Qt::Key_Return);
    CHECK(c.input->text() == QStringLiteral("1/0")); // to be corrected
    CHECK(c.message->text() == QStringLiteral("Dzielenie przez zero"));
    CHECK(c.history->count() == 2);
    emit c.history->itemDoubleClicked(c.history->item(0));
    CHECK(c.input->text() == QStringLiteral("2*(3+4)"));
}

TEST_CASE("The calculator has keys and a memory", "[ui][calculator]") {
    Calculator c;
    for (const char* label : {"√", "9", ")", "×", "2", "="}) {
        c.key(label);
    }
    CHECK(c.input->text() == QStringLiteral("6"));
    c.key("MS");
    c.key("−");
    c.key("1");
    c.key("M+"); // 6 + 5
    c.key("C");
    CHECK(c.input->text().isEmpty());
    c.key("MR");
    c.key("=");
    CHECK(c.input->text() == QStringLiteral("11"));
    c.key("4");
    c.key("⌫");
    CHECK(c.input->text().isEmpty());

    QString pasted;
    QObject::connect(&c.panel, &CalculatorPanel::pasteRequested, [&](const QString& text) { pasted = text; });
    c.panel.insertValue({1.5, 2.0, true});
    CHECK(c.input->text() == QStringLiteral("[1.5,2]"));
    c.panel.findChild<QToolButton*>(QStringLiteral("calcPaste"))->click();
    CHECK(pasted == QStringLiteral("1.5,2"));
}

TEST_CASE("The calculator converts units of the chosen kind", "[ui][calculator][units]") {
    Calculator c;
    const auto combo = [&](const char* name) { return c.panel.findChild<QComboBox*>(QString::fromLatin1(name)); };
    const auto* converted = c.panel.findChild<QLineEdit*>(QStringLiteral("calcConverted"));
    auto* amount = c.panel.findChild<QLineEdit*>(QStringLiteral("calcAmount"));
    amount->setText(QStringLiteral("2500"));
    CHECK(converted->text() == QStringLiteral("2.5")); // millimetres to metres
    combo("calcKind")->setCurrentIndex(1);
    CHECK(converted->text() == QStringLiteral("0.25")); // square metres to hectares
    combo("calcTo")->setCurrentText(QStringLiteral("Ary"));
    CHECK(converted->text() == QStringLiteral("25"));
    amount->setText(QStringLiteral("2*"));
    CHECK(converted->text().isEmpty());
    amount->setText(QStringLiteral("2*100"));
    c.panel.findChild<QToolButton*>(QStringLiteral("calcUse"))->click();
    CHECK(c.input->text() == QStringLiteral("2"));
}

TEST_CASE("Points are taken from the drawing while a command waits", "[ui][calculator]") {
    model::Document doc;
    microcad::core::commands::UndoStack undo;
    doc.addEntity(geo::LineSegment{{0.0, 0.0}, {300.0, 400.0}});
    CanvasWidget canvas;
    canvas.setDocumentAndUndoStack(&doc, &undo);
    canvas.resize(800, 600);
    QResizeEvent resize{QSize{800, 600}, QSize{}};
    QCoreApplication::sendEvent(&canvas, &resize);
    canvas.zoomExtents();
    canvas.setOsnapEnabled(true);
    canvas.startDrawTool(microcad::ui::ActiveDrawTool::Circle);
    click(canvas, {100.0, 100.0});

    std::vector<geo::Vec2> given;
    int answers = 0;
    const auto done = [&](const std::vector<geo::Vec2>& points) {
        given = points;
        ++answers;
    };
    const auto near = canvas.screenToWorld(canvas.worldToScreen({300.0, 400.0}) + QPointF{3.0, 2.0});
    canvas.requestPoints({QStringLiteral("a"), QStringLiteral("b")}, done);
    click(canvas, {0.0, 0.0});
    CHECK(answers == 0);
    click(canvas, near); // snaps to the end
    REQUIRE(answers == 1);
    REQUIRE(given.size() == 2);
    CHECK(geo::isClose((given[1] - given[0]).length(), 500.0, 1e-6));
    CHECK(doc.entityCount() == 1);

    canvas.requestPoints({QStringLiteral("a")}, done);
    press(canvas, Qt::Key_5, QStringLiteral("5")); // not for the circle
    press(canvas, Qt::Key_Escape);
    CHECK(answers == 2);
    CHECK(given.empty());
    REQUIRE(canvas.activeDrawTool() == microcad::ui::ActiveDrawTool::Circle); // still waits

    canvas.typeText(QStringLiteral("12.5"));
    press(canvas, Qt::Key_Return);
    REQUIRE(doc.entityCount() == 2);
    const auto* circle = std::get_if<geo::Circle>(&doc.entities().back().geometry);
    REQUIRE(circle != nullptr);
    CHECK(geo::isClose(circle->radius, 12.5));
    CHECK(geo::areClose(circle->center, {100.0, 100.0}, 1e-6));
}

TEST_CASE("QUICKCALC opens beside a running command", "[ui][calculator]") {
    microcad::ui::MainWindow window;
    const auto submit = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    };
    submit("NOWY");
    auto* canvas = window.findChild<CanvasWidget*>();
    auto* panel = window.findChild<CalculatorPanel*>();
    REQUIRE(canvas != nullptr);
    REQUIRE(panel != nullptr);
    CHECK(panel->isHidden());
    submit("KALKULATOR");
    CHECK_FALSE(panel->isHidden());
    submit("KALK");
    CHECK(panel->isHidden());

    submit("OKRĄG");
    const auto running = canvas->activeDrawTool();
    REQUIRE(running != microcad::ui::ActiveDrawTool::None);
    canvas->typeText(QStringLiteral("kalk"));
    press(*canvas, Qt::Key_Return);
    CHECK_FALSE(panel->isHidden());
    CHECK(canvas->activeDrawTool() == running);

    CHECK_FALSE(panel->isFloating());

    // The result goes to the running command.
    canvas->typeText(QStringLiteral("0,0"));
    press(*canvas, Qt::Key_Return);
    panel->findChild<QLineEdit*>(QStringLiteral("calcInput"))->setText(QStringLiteral("100/8"));
    panel->findChild<QToolButton*>(QStringLiteral("calcPaste"))->click();
    press(*canvas, Qt::Key_Return);
    CHECK(canvas->activeDrawTool() == microcad::ui::ActiveDrawTool::None); // drawn
}

TEST_CASE("The calculator is docked and remembers its place", "[ui][calculator]") {
    QSettings{}.remove(QStringLiteral("window"));
    const auto open = [](microcad::ui::MainWindow& window) {
        window.resize(1200, 700);
        window.restoreArrangement();
        window.show();
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("NOWY")));
        if (window.findChild<CalculatorPanel*>()->isHidden()) { // only the first time
            QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("KALKULATOR")));
        }
        QCoreApplication::processEvents();
        return window.findChild<CalculatorPanel*>();
    };
    {
        microcad::ui::MainWindow window;
        auto* panel = open(window);
        CHECK_FALSE(panel->isFloating());
        CHECK(window.dockWidgetArea(panel) == Qt::RightDockWidgetArea);
        CHECK(panel->minimumSizeHint().height() < 400); // else it could not be docked in a low window
        panel->dockAt(Qt::LeftDockWidgetArea);
        CHECK(window.dockWidgetArea(panel) == Qt::LeftDockWidgetArea);
        CHECK_FALSE(panel->isHidden());
        window.close();
    }
    {
        microcad::ui::MainWindow window;
        auto* panel = open(window);
        CHECK(window.dockWidgetArea(panel) == Qt::LeftDockWidgetArea);
        panel->undock();
        CHECK(panel->isFloating());
        window.close();
    }
    microcad::ui::MainWindow window;
    auto* panel = open(window);
    CHECK(panel->isFloating());
    panel->dockAt(Qt::RightDockWidgetArea);
    CHECK_FALSE(panel->isFloating());

    // A tab beside the properties: each shortcut brings its own to the front, and only then closes it.
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QCoreApplication::processEvents();
    };
    auto* properties = window.findChild<QDockWidget*>(QStringLiteral("PropertiesPanel"));
    REQUIRE(properties != nullptr);
    run("WŁAŚCIWOŚCI");
    CHECK(window.tabifiedDockWidgets(panel).contains(properties));
    CHECK(panel->visibleRegion().isEmpty());
    run("KALKULATOR");
    CHECK_FALSE(panel->isHidden());
    CHECK_FALSE(panel->visibleRegion().isEmpty());
    run("WŁAŚCIWOŚCI");
    CHECK_FALSE(properties->isHidden());
    run("KALKULATOR");
    run("KALKULATOR");
    CHECK(panel->isHidden());
    QSettings{}.remove(QStringLiteral("window"));
}
