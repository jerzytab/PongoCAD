// Several drawings open at once, each in a tab.

#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QFrame>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace native = pongocad::io::native;
using pongocad::tools::ToolKind;
using pongocad::ui::CanvasWidget;

namespace {

struct Desk {
    QTemporaryDir folder;
    pongocad::ui::MainWindow window;
    CanvasWidget* canvas{window.findChild<CanvasWidget*>()};
    QTabBar* tabs{window.findChild<QTabBar*>(QStringLiteral("drawingTabs"))};
    int asked{0};

    Desk() {
        QSettings{}.remove(QStringLiteral("files/recent"));
        canvas->resize(600, 400);
    }
    void run(const QString& command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, command));
    }
    void line(const char* to) {
        run(QStringLiteral("LINIA"));
        REQUIRE(canvas->submitToolInput(QStringLiteral("0,0")));
        REQUIRE(canvas->submitToolInput(QString::fromUtf8(to)));
        canvas->cancelActiveTool();
    }
    [[nodiscard]] int objects() {
        canvas->selectAll();
        const auto count = static_cast<int>(canvas->selectedEntityIds().size());
        canvas->clearSelection();
        return count;
    }
    QString file(const char* name, int circles) {
        const auto path = std::filesystem::path{folder.path().toStdU16String()} / name;
        model::Document doc;
        for (int i = 0; i < circles; ++i) {
            doc.addEntity(geo::Circle{{i * 10.0, 0}, 3.0});
        }
        REQUIRE(native::saveFile(doc, path));
        return QString::fromStdU16String(path.u16string());
    }
    void pressClose(int tab) {
        auto* button = qobject_cast<QToolButton*>(tabs->tabButton(tab, QTabBar::RightSide));
        REQUIRE(button != nullptr);
        button->click();
    }
    /// Answers the next question about changes.
    void answer(const QString& choice) {
        QTimer::singleShot(0, &window, [this, choice] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            REQUIRE(box != nullptr);
            ++asked;
            for (auto* button : box->buttons()) {
                if (button->text() == choice) {
                    button->click();
                    return;
                }
            }
            box->reject();
        });
    }
    [[nodiscard]] QStringList names() const {
        QStringList out;
        for (int i = 0; i < tabs->count(); ++i) {
            out << tabs->tabText(i);
        }
        return out;
    }
};

QStringList list(std::initializer_list<const char*> names) {
    QStringList out;
    for (const char* name : names) {
        out << QString::fromUtf8(name);
    }
    return out;
}

} // namespace

TEST_CASE("New drawings get tabs and keep their contents", "[ui][tabs]") {
    Desk desk;
    CHECK(desk.names() == list({"Początek"})); // the program starts there
    desk.run(QStringLiteral("NOWY"));
    CHECK(desk.names() == list({"Początek", "Rysunek1"}));
    desk.line("50,0");
    const double scale = desk.canvas->viewport().pixelsPerUnit();
    desk.window.findChild<QToolButton*>(QStringLiteral("newDrawingTab"))->click();
    CHECK(desk.names() == list({"Początek", "Rysunek1*", "Rysunek2"}));
    CHECK(desk.tabs->currentIndex() == 2);
    CHECK(desk.objects() == 0);
    desk.line("10,0");
    desk.line("20,0");
    desk.canvas->zoomExtents();

    desk.tabs->setCurrentIndex(1);
    CHECK(desk.objects() == 1);
    CHECK(desk.canvas->viewport().pixelsPerUnit() == scale);
    CHECK(desk.window.windowTitle().contains(QStringLiteral("Rysunek1")));
    // Undo is that of the shown drawing.
    desk.run(QStringLiteral("COFNIJ"));
    CHECK(desk.objects() == 0);
    CHECK(desk.names() == list({"Początek", "Rysunek1*", "Rysunek2*"}));
    desk.tabs->setCurrentIndex(2);
    CHECK(desk.objects() == 2);
    desk.run(QStringLiteral("COFNIJ"));
    CHECK(desk.objects() == 1);
}

TEST_CASE("A tool under way ends with a change of the tab", "[ui][tabs]") {
    Desk desk;
    desk.run(QStringLiteral("NOWY"));
    desk.run(QStringLiteral("NOWY"));
    desk.run(QStringLiteral("LINIA"));
    REQUIRE(desk.canvas->submitToolInput(QStringLiteral("0,0")));
    desk.tabs->setCurrentIndex(1);
    CHECK(desk.canvas->activeDrawTool() == ToolKind::None);
    CHECK(desk.objects() == 0);
}

TEST_CASE("Files open in tabs, each once", "[ui][tabs]") {
    Desk desk;
    const auto first = desk.file("a.pongo", 1);
    const auto second = desk.file("b.pongo", 2);
    REQUIRE(desk.window.openDrawingFile(first));
    REQUIRE(desk.window.openDrawingFile(second));
    CHECK(desk.names() == list({"Początek", "a.pongo", "b.pongo"}));
    CHECK(desk.objects() == 2);
    REQUIRE(desk.window.openDrawingFile(first));
    CHECK(desk.tabs->count() == 3);
    CHECK(desk.tabs->currentIndex() == 1);
    CHECK(desk.objects() == 1);

    // Saved where it came from, and only it.
    desk.line("5,5");
    desk.tabs->setCurrentIndex(2);
    desk.tabs->setCurrentIndex(1);
    desk.run(QStringLiteral("ZAPISZ"));
    CHECK(desk.names() == list({"Początek", "a.pongo", "b.pongo"}));
    const auto stored = native::loadFile(std::filesystem::path{first.toStdU16String()});
    REQUIRE(stored.has_value());
    CHECK(stored->entityCount() == 2);
    CHECK(native::loadFile(std::filesystem::path{second.toStdU16String()})->entityCount() == 2);
}

TEST_CASE("Tabs of drawings are dragged to another place", "[ui][tabs]") {
    Desk desk;
    desk.window.resize(1300, 700);
    desk.window.show();
    REQUIRE(desk.window.openDrawingFile(desk.file("a.pongo", 1)));
    REQUIRE(desk.window.openDrawingFile(desk.file("b.pongo", 2)));
    REQUIRE(desk.window.openDrawingFile(desk.file("c.pongo", 3)));
    desk.run(QStringLiteral("OPCJE"));
    const auto drag = [&](int tab, int byPixels) {
        const QPointF from = desk.tabs->tabRect(tab).center();
        const auto send = [&](QEvent::Type type, double x, Qt::MouseButton button, Qt::MouseButtons buttons) {
            const QPointF at{x, from.y()};
            QMouseEvent event{type, at, desk.tabs->mapToGlobal(at), button, buttons, Qt::NoModifier};
            QCoreApplication::sendEvent(desk.tabs, &event);
        };
        send(QEvent::MouseButtonPress, from.x(), Qt::LeftButton, Qt::LeftButton);
        for (int step = 1; step <= 20; ++step) {
            send(QEvent::MouseMove, from.x() + byPixels * step / 20.0, Qt::NoButton, Qt::LeftButton);
        }
        send(QEvent::MouseButtonRelease, from.x() + byPixels, Qt::LeftButton, Qt::NoButton);
    };
    drag(3, -2000); // not before the start page
    CHECK(desk.names() == list({"Początek", "c.pongo", "a.pongo", "b.pongo", "Ustawienia"}));
    CHECK(desk.tabs->currentIndex() == 1);
    CHECK(desk.objects() == 3);
    drag(2, 2000);
    CHECK(desk.names() == list({"Początek", "c.pongo", "b.pongo", "Ustawienia", "a.pongo"}));
    CHECK(desk.objects() == 1);
    drag(3, 2000); // the settings can be anywhere too
    CHECK(desk.tabs->currentIndex() == 4);
    drag(0, 2000);
    CHECK(desk.names() == list({"Początek", "c.pongo", "b.pongo", "a.pongo", "Ustawienia"}));

    // Every tab still shows and closes its own drawing.
    desk.tabs->setCurrentIndex(2);
    CHECK(desk.objects() == 2);
    desk.tabs->moveTab(1, 3); // while another one is shown
    CHECK(desk.names() == list({"Początek", "b.pongo", "a.pongo", "c.pongo", "Ustawienia"}));
    CHECK(desk.tabs->currentIndex() == 1);
    CHECK(desk.window.windowTitle().contains(QStringLiteral("b.pongo")));
    desk.pressClose(2);
    CHECK(desk.names() == list({"Początek", "b.pongo", "c.pongo", "Ustawienia"}));
    CHECK(desk.objects() == 2);
    desk.tabs->setCurrentIndex(2);
    CHECK(desk.objects() == 3);
}

TEST_CASE("A second click on its button only closes the application menu", "[ui][tabs]") {
    Desk desk;
    desk.window.resize(1300, 700);
    desk.window.show();
    auto* button = desk.window.findChild<QToolButton*>(QStringLiteral("applicationMenuButton"));
    REQUIRE(button != nullptr);
    // Whether the press that closes the menu goes also to what is under it: only on Windows Qt does it for real.
    const auto passesOn = [&](const QPoint& global) {
        button->click();
        const QPointer popup{QApplication::activePopupWidget()};
        REQUIRE(popup);
        CHECK(popup->objectName() == QStringLiteral("applicationMenu"));
        const QPointF at = popup->mapFromGlobal(QPointF{global});
        QMouseEvent press{QEvent::MouseButtonPress, at, QPointF{global}, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
        QCoreApplication::sendEvent(popup, &press);
        REQUIRE(popup);
        CHECK_FALSE(popup->isVisible());
        return !popup->testAttribute(Qt::WA_NoMouseReplay);
    };
    CHECK_FALSE(passesOn(button->mapToGlobal(button->rect().center())));
    CHECK(passesOn(desk.window.mapToGlobal(QPoint{1000, 650})));
}

TEST_CASE("Tabs close, with a question only about changes", "[ui][tabs]") {
    Desk desk;
    REQUIRE(desk.window.openDrawingFile(desk.file("a.pongo", 1)));
    REQUIRE(desk.window.openDrawingFile(desk.file("b.pongo", 2)));
    REQUIRE(desk.window.openDrawingFile(desk.file("c.pongo", 3)));
    desk.pressClose(1); // not the shown one
    CHECK(desk.names() == list({"Początek", "b.pongo", "c.pongo"}));
    CHECK(desk.tabs->currentIndex() == 2);
    CHECK(desk.objects() == 3);

    desk.line("5,5");
    desk.tabs->setCurrentIndex(1);
    desk.answer(QStringLiteral("Anuluj"));
    desk.pressClose(2);
    CHECK(desk.asked == 1);
    CHECK(desk.tabs->count() == 3);
    CHECK(desk.objects() == 4); // shown for the question

    desk.tabs->setCurrentIndex(1);
    desk.answer(QStringLiteral("Zapisz"));
    desk.pressClose(2);
    CHECK(desk.asked == 2);
    CHECK(desk.names() == list({"Początek", "b.pongo"}));
    CHECK(desk.objects() == 2);
    const auto path = std::filesystem::path{desk.folder.path().toStdU16String()} / "c.pongo";
    CHECK(native::loadFile(path)->entityCount() == 4);
}

TEST_CASE("Without drawings there is the start page", "[ui][tabs]") {
    Desk desk;
    desk.run(QStringLiteral("NOWY"));
    desk.run(QStringLiteral("NOWY"));
    desk.run(QStringLiteral("ZAMKNIJWSZYSTKO"));
    CHECK(desk.names() == list({"Początek"}));
    CHECK(desk.tabs->currentIndex() == 0);
    const auto enabled = [&](const char* command) {
        for (auto* action : desk.window.findChildren<QAction*>()) {
            if (action->property("pongoCommand").toString() == QString::fromUtf8(command)) {
                return action->isEnabled();
            }
        }
        return false;
    };
    CHECK_FALSE(enabled("QSAVE"));
    CHECK_FALSE(enabled("CLOSE"));
    CHECK(enabled("NEW"));
    desk.run(QStringLiteral("LINIA"));
    CHECK(desk.canvas->activeDrawTool() == ToolKind::None);

    desk.run(QStringLiteral("NOWY"));
    CHECK(desk.names() == list({"Początek", "Rysunek3"}));
    CHECK(enabled("QSAVE"));
    desk.line("5,5");
    CHECK(desk.objects() == 1);
}

TEST_CASE("A block edited in one tab waits there", "[ui][tabs]") {
    Desk desk;
    const auto path = std::filesystem::path{desk.folder.path().toStdU16String()} / "blok.pongo";
    model::Document doc;
    model::Entity circle;
    circle.geometry = geo::Circle{{0, 0}, 10.0};
    doc.addEntity(model::Insert{model::makeBlock("Okno", {}, {circle}), {0, 0}, 1.0, 1.0, {}});
    REQUIRE(native::saveFile(doc, path));
    REQUIRE(desk.window.openDrawingFile(QString::fromStdU16String(path.u16string())));
    emit desk.canvas->blockEditRequested(QStringLiteral("Okno"));
    desk.line("50,0");
    const auto* bar = desk.window.findChild<QFrame*>(QStringLiteral("blockEditBar"));
    CHECK_FALSE(bar->isHidden());
    desk.run(QStringLiteral("NOWY"));
    CHECK(bar->isHidden());
    CHECK(desk.names() == list({"Początek", "blok.pongo*", "Rysunek1"}));
    desk.tabs->setCurrentIndex(1);
    CHECK_FALSE(bar->isHidden());
    CHECK(desk.objects() == 2);
    desk.window.findChild<QPushButton*>(QStringLiteral("saveBlockEdit"))->click();
    CHECK(desk.objects() == 1); // the insert
    desk.run(QStringLiteral("ZAPISZ"));
    CHECK(native::loadFile(path)->findBlock("Okno")->entities.size() == 2);
}

TEST_CASE("Closing the program asks about every changed drawing", "[ui][tabs]") {
    Desk desk;
    desk.run(QStringLiteral("NOWY"));
    desk.line("5,5");
    desk.run(QStringLiteral("NOWY"));
    desk.run(QStringLiteral("NOWY"));
    desk.line("7,7");

    QDir copies{QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/autosave")};
    const auto before = copies.entryList({QStringLiteral("*.pongo")}).size();
    for (auto* timer : desk.window.findChildren<QTimer*>()) {
        if (timer->interval() == 5 * 60 * 1000) {
            QMetaObject::invokeMethod(timer, "timeout");
        }
    }
    copies.refresh();
    CHECK(copies.entryList({QStringLiteral("*.pongo")}).size() == before + 2);

    QCloseEvent refused;
    desk.answer(QStringLiteral("Anuluj"));
    QApplication::sendEvent(&desk.window, &refused);
    CHECK_FALSE(refused.isAccepted());
    CHECK(desk.asked == 1);
    CHECK(desk.tabs->currentIndex() == 1);
    CHECK(desk.tabs->count() == 4);

    QCloseEvent closed;
    desk.answer(QStringLiteral("Nie zapisuj"));
    // The second question comes when the first one is answered.
    QTimer::singleShot(0, &desk.window, [&] { desk.answer(QStringLiteral("Nie zapisuj")); });
    QApplication::sendEvent(&desk.window, &closed);
    CHECK(closed.isAccepted());
    CHECK(desk.asked == 3);
    copies.refresh();
    CHECK(copies.entryList({QStringLiteral("*.pongo")}).size() == before);
}

TEST_CASE("The first drawing is fitted to the canvas as shown", "[ui][tabs]") {
    Desk desk;
    desk.window.resize(1300, 800);
    desk.window.show();
    QApplication::processEvents();
    CHECK_FALSE(desk.canvas->isVisible());
    REQUIRE(desk.window.openDrawingFile(desk.file("a.pongo", 5)));
    const auto size = desk.canvas->size();
    const double scale = desk.canvas->viewport().pixelsPerUnit();
    QApplication::processEvents();
    CHECK(desk.canvas->isVisible());
    CHECK(desk.canvas->size() == size);
    desk.canvas->zoomExtents();
    CHECK(desk.canvas->viewport().pixelsPerUnit() == scale);

    // Nothing between the only tab and the plus.
    desk.run(QStringLiteral("ZAMKNIJ"));
    QApplication::processEvents();
    const auto* plus = desk.window.findChild<QToolButton*>(QStringLiteral("newDrawingTab"));
    CHECK(desk.tabs->minimumSizeHint().width() < 10); // with any font
    CHECK(plus->x() - (desk.tabs->x() + desk.tabs->tabRect(0).right()) < 8);
}

namespace {

struct TwoDrawings : Desk {
    CanvasWidget* side{nullptr};

    /// "a" with one circle and "b" with two; b is worked on.
    explicit TwoDrawings(const QString& command) {
        run(QStringLiteral("NOWY"));
        line("50,0");
        run(QStringLiteral("NOWY"));
        line("10,0");
        line("20,0");
        window.resize(1200, 800);
        window.show();
        run(command);
        side = window.findChild<CanvasWidget*>(QStringLiteral("sideCanvas"));
        QApplication::processEvents();
    }
    void press(QWidget& on, Qt::MouseButton button) {
        const QPointF at{50, 60};
        QMouseEvent event{QEvent::MouseButtonPress, at, on.mapToGlobal(at), button, button, Qt::NoModifier};
        QApplication::sendEvent(&on, &event);
        QApplication::processEvents();
    }
    [[nodiscard]] static QPoint place(const QWidget& widget) { return widget.mapToGlobal(QPoint{0, 0}); }
};

} // namespace

TEST_CASE("Two drawings are seen side by side and a click changes the active one", "[ui][tabs][tiles]") {
    TwoDrawings desk{QStringLiteral("NOTHING")};
    const auto middle = [&] { return desk.canvas->screenToWorld(QRectF{desk.canvas->rect()}.center()); };
    const auto before = middle();
    desk.run(QStringLiteral("OBOKSIEBIE"));
    QApplication::processEvents();
    CHECK(geo::areClose(middle(), before, 0.5));
    desk.side = desk.window.findChild<CanvasWidget*>(QStringLiteral("sideCanvas"));
    REQUIRE(desk.side != nullptr);
    CHECK(desk.side->isVisible());
    CHECK(desk.objects() == 2);
    CHECK(desk.place(*desk.canvas).x() < desk.place(*desk.side).x());
    CHECK(desk.place(*desk.canvas).y() == desk.place(*desk.side).y());
    CHECK(std::abs(desk.canvas->width() - desk.side->width()) < 5);

    const auto seen = desk.side->viewport().pixelsPerUnit();
    desk.side->showBox({{0, 0}, {5, 5}});
    const auto zoomed = desk.side->viewport().pixelsPerUnit();
    REQUIRE(zoomed != seen);

    desk.press(*desk.side, Qt::LeftButton);
    CHECK(desk.tabs->currentIndex() == 1);
    CHECK(desk.objects() == 1);
    CHECK(desk.canvas->viewport().pixelsPerUnit() == zoomed); // as it was seen there
    CHECK(desk.place(*desk.canvas).x() > desk.place(*desk.side).x()); // the drawings stay in place

    desk.run(QStringLiteral("JEDENPODDRUGIM"));
    QApplication::processEvents();
    CHECK(desk.place(*desk.canvas).x() == desk.place(*desk.side).x());
    CHECK(desk.place(*desk.canvas).y() > desk.place(*desk.side).y());
    desk.run(QStringLiteral("JEDENPODDRUGIM"));
    CHECK(desk.side->isHidden() == false);
    CHECK_FALSE(desk.side->isVisible());
    desk.tabs->setCurrentIndex(2);
    CHECK(desk.objects() == 2);
}

TEST_CASE("Tiling follows moved and closed drawings", "[ui][tabs][tiles]") {
    TwoDrawings desk{QStringLiteral("OBOKSIEBIE")};
    desk.run(QStringLiteral("NOWY")); // takes the place of the active one
    QApplication::processEvents();
    CHECK(desk.side->isVisible());
    CHECK(desk.objects() == 0);
    desk.tabs->moveTab(1, 3); // the drawing beside
    QApplication::processEvents();
    desk.press(*desk.side, Qt::LeftButton);
    CHECK(desk.tabs->currentIndex() == 3);
    CHECK(desk.objects() == 1);

    desk.answer(QStringLiteral("Nie zapisuj"));
    desk.pressClose(3);
    QApplication::processEvents();
    CHECK(desk.side->isVisible()); // two are left
    desk.pressClose(static_cast<int>(desk.names().indexOf(QStringLiteral("Rysunek3")))); // has no changes
    QApplication::processEvents();
    CHECK_FALSE(desk.side->isVisible());
    CHECK(desk.tabs->count() == 2);
}

TEST_CASE("One drawing cannot be tiled", "[ui][tabs][tiles]") {
    Desk desk;
    desk.run(QStringLiteral("NOWY"));
    desk.run(QStringLiteral("OBOKSIEBIE"));
    CHECK(desk.window.findChild<CanvasWidget*>(QStringLiteral("sideCanvas")) == nullptr);
}

TEST_CASE("The help menu opens the shortcuts without a drawing", "[ui][tabs][help]") {
    Desk desk;
    desk.run(QStringLiteral("SKRÓTY"));
    auto* page = desk.window.findChild<QWidget*>(QStringLiteral("shortcutKeys"));
    REQUIRE(page != nullptr);
    desk.window.show();
    CHECK(page->isVisible());
}
