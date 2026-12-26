// ZOOM, PAN, VIEW and the View menu.

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/NamedViewsDialog.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QKeyEvent>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
#include <QWheelEvent>

#include <cmath>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace ui = pongocad::ui;

namespace {

struct Desk {
    QTemporaryDir folder;
    ui::MainWindow window;
    ui::CanvasWidget* canvas{nullptr};

    Desk() {
        model::Document document;
        document.addEntity(geo::LineSegment{{0, 0}, {1000, 0}});
        document.addEntity(geo::LineSegment{{500, 500}, {504, 502}});
        document.setLayouts({document.makeLayout()});
        const auto path = folder.filePath(QStringLiteral("views.pongo"));
        REQUIRE(pongocad::io::native::saveFile(document, ui::toPath(path)));
        window.resize(1200, 800);
        window.show();
        REQUIRE(window.openDrawingFile(path));
        QCoreApplication::processEvents();
        canvas = window.findChild<ui::CanvasWidget*>();
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    }
    void mouse(QEvent::Type type, const QPointF& at, Qt::MouseButton button) {
        QMouseEvent event{type, at, canvas->mapToGlobal(at), button, button, Qt::NoModifier};
        QApplication::sendEvent(canvas, &event);
    }
    void drag(const QPointF& from, const QPointF& to) {
        mouse(QEvent::MouseMove, from, Qt::NoButton);
        mouse(QEvent::MouseButtonPress, from, Qt::LeftButton);
        mouse(QEvent::MouseMove, to, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, to, Qt::LeftButton);
    }
    void click(const QPointF& at) { drag(at, at); }
    void type(const QString& letters) {
        for (const QChar c : letters) {
            const int key = c == QLatin1Char{'\n'} ? static_cast<int>(Qt::Key_Return)
                : c == QChar{27}                   ? static_cast<int>(Qt::Key_Escape)
                                                   : static_cast<int>(c.toUpper().unicode());
            QKeyEvent event{QEvent::KeyPress, key, Qt::NoModifier, QString{c}};
            QApplication::sendEvent(canvas, &event);
        }
    }
    [[nodiscard]] model::ViewArea seen() const { return canvas->shownArea(); }
};

bool same(const model::ViewArea& a, const model::ViewArea& b) {
    return geo::areClose(a.center, b.center, 1e-6 * b.height) && std::abs(a.height - b.height) < 1e-6 * b.height;
}

} // namespace

TEST_CASE("ZOOM shows a window, everything, an object and the view before", "[ui][view]") {
    Desk desk;
    const auto whole = desk.seen();
    const QPointF from{100, 100};
    const QPointF to{300, 200};
    const auto a = desk.canvas->screenToWorld(from);
    const auto b = desk.canvas->screenToWorld(to);
    SECTION("two clicks, also with Ortho on") {
        desk.canvas->setOrthoEnabled(true);
        desk.run("ZOOM");
        desk.click(from);
        desk.click(from); // a double click makes no window
        CHECK(same(desk.seen(), whole));
        desk.click(to);
    }
    SECTION("dragged from corner to corner") {
        desk.run("ZOOMOKNO");
        desk.drag(from, to);
    }
    const auto window = desk.seen();
    CHECK(geo::areClose(window.center, (a + b) * 0.5, 1e-6));
    CHECK(window.width < whole.width * 0.5);
    CHECK(window.width >= std::abs(b.x - a.x) - 1e-9);

    desk.run("ZOOM");
    desk.type(QStringLiteral("p\n"));
    CHECK(same(desk.seen(), whole));
    desk.run("ZOOM");
    desk.type(QStringLiteral("\n")); // the whole drawing
    CHECK(same(desk.seen(), whole));

    const model::EntityId small{2};
    desk.canvas->setSelection(std::span{&small, 1});
    desk.run("ZOOMOBIEKT");
    CHECK(geo::areClose(desk.seen().center, {502, 501}, 1e-6));
    CHECK(desk.seen().width < 20.0);
    desk.run("ZOOMZAKRES");
    CHECK(same(desk.seen(), whole));

    desk.run("ZOOM");
    desk.type(QString{QChar{27}});
    CHECK(same(desk.seen(), whole));
    desk.click(from); // nothing asks for corners any more
    CHECK(same(desk.seen(), whole));
}

TEST_CASE("ZOOM leaves the running command alone", "[ui][view]") {
    Desk desk;
    desk.run("LINIA");
    REQUIRE(desk.canvas->submitToolInput(QStringLiteral("0,0")));
    const auto whole = desk.seen();
    desk.type(QStringLiteral("zoomokno\n"));
    desk.drag({100, 100}, {300, 200});
    CHECK_FALSE(same(desk.seen(), whole));
    CHECK(desk.canvas->activeDrawTool() == ui::ActiveDrawTool::Line);
    desk.type(QStringLiteral("zp\n"));
    CHECK(same(desk.seen(), whole));
    CHECK(desk.canvas->activeDrawTool() == ui::ActiveDrawTool::Line);
}

TEST_CASE("Turns of the wheel in a row are one step back", "[ui][view]") {
    Desk desk;
    const auto whole = desk.seen();
    for (int i = 0; i < 5; ++i) {
        QWheelEvent wheel{{200, 200}, desk.canvas->mapToGlobal(QPointF{200, 200}), {}, {0, 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false};
        QApplication::sendEvent(desk.canvas, &wheel);
    }
    CHECK_FALSE(same(desk.seen(), whole));
    desk.run("ZOOMPOPRZEDNI");
    CHECK(same(desk.seen(), whole));
    desk.run("ZOOMPOPRZEDNI"); // there is none
    CHECK(same(desk.seen(), whole));
}

TEST_CASE("PAN moves the view with the left button until Esc", "[ui][view]") {
    Desk desk;
    const auto whole = desk.seen();
    desk.run("PAN");
    REQUIRE(desk.canvas->isPanningByHand());
    desk.drag({300, 300}, {400, 350});
    desk.drag({300, 300}, {400, 350});
    const double unit = whole.height / desk.canvas->height();
    CHECK(geo::areClose(desk.seen().center, whole.center + geo::Vec2{-200 * unit, 100 * unit}, 1e-6 * whole.height));
    CHECK(desk.canvas->selectedEntityIds().empty());
    desk.type(QString{QChar{27}});
    CHECK_FALSE(desk.canvas->isPanningByHand());
    desk.run("PAN");
    desk.run("LINIA");
    CHECK_FALSE(desk.canvas->isPanningByHand());
    desk.type(QString{QChar{27}});
    desk.run("ZOOMPOPRZEDNI");
    desk.run("ZOOMPOPRZEDNI");
    CHECK(same(desk.seen(), whole));
}

TEST_CASE("Views are saved under names and shown from the menu", "[ui][view]") {
    Desk desk;
    const auto withDialog = [&](auto&& use) {
        QTimer::singleShot(0, &desk.window, [&] {
            auto* dialog = qobject_cast<ui::NamedViewsDialog*>(QApplication::activeModalWidget());
            REQUIRE(dialog != nullptr);
            use(*dialog);
            dialog->close();
        });
        desk.run("WIDOK");
    };
    const auto press = [](ui::NamedViewsDialog& dialog, const char* name) { dialog.findChild<QPushButton*>(QLatin1String{name})->click(); };
    desk.run("ZOOMOKNO");
    desk.drag({100, 100}, {300, 200});
    const auto corner = desk.seen();
    withDialog([&](ui::NamedViewsDialog& dialog) {
        press(dialog, "viewNew");
        auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("namedViews"));
        table->item(0, 0)->setText(QStringLiteral("Narożnik"));
        press(dialog, "viewNew");
        table->item(1, 0)->setText(QStringLiteral("narożnik")); // taken
        CHECK(table->item(1, 0)->text() == QStringLiteral("Widok 1"));
        press(dialog, "viewRemove");
        CHECK(table->rowCount() == 1);
    });
    desk.run("ZOOMZAKRES");
    auto* menu = desk.window.findChild<QMenuBar*>()->actions()[2]->menu();
    QMenu* views = nullptr;
    for (auto* action : menu->actions()) {
        if (action->text() == QString::fromUtf8("&Nazwane widoki")) {
            views = action->menu();
        }
    }
    REQUIRE(views != nullptr);
    emit views->aboutToShow();
    REQUIRE(views->actions().size() == 3);
    CHECK(views->actions()[0]->text() == QString::fromUtf8("Narożnik"));
    views->actions()[0]->trigger();
    CHECK(same(desk.seen(), corner));

    desk.run("COFNIJ");
    emit views->aboutToShow();
    CHECK(views->actions().size() == 1);
}

TEST_CASE("Nothing in the View menu is greyed out", "[ui][view][menu]") {
    Desk desk;
    const auto check = [](const QMenu* menu, const auto& self) -> void {
        for (const auto* action : menu->actions()) {
            INFO(action->text().toStdString());
            CHECK((action->isSeparator() || action->isEnabled()));
            if (action->menu() != nullptr) {
                self(action->menu(), self);
            }
        }
    };
    const auto* bar = desk.window.findChild<QMenuBar*>();
    check(bar->actions()[1]->menu(), check);
    check(bar->actions()[2]->menu(), check);

    const bool cube = desk.canvas->preferences().viewCube;
    desk.run("KOSTKAWIDOKU");
    CHECK(desk.canvas->preferences().viewCube != cube);
    desk.run("KOSTKAWIDOKU");
    CHECK(desk.canvas->preferences().viewCube == cube);
}
