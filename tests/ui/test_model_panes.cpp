// VPORTS in the model: parts of the screen, each with its own view.

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QMouseEvent>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <functional>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace ui = pongocad::ui;

namespace {

struct Desk {
    QTemporaryDir folder;
    ui::MainWindow window;
    ui::CanvasWidget* canvas{nullptr};
    QWidget* whole{nullptr};

    Desk() {
        model::Document document;
        document.addEntity(geo::LineSegment{{0, 0}, {1000, 0}});
        document.addEntity(geo::LineSegment{{500, 500}, {504, 502}});
        document.setLayouts({document.makeLayout()});
        const auto path = folder.filePath(QStringLiteral("panes.pongo"));
        REQUIRE(pongocad::io::native::saveFile(document, ui::toPath(path)));
        window.resize(1200, 800);
        window.show();
        REQUIRE(window.openDrawingFile(path));
        QCoreApplication::processEvents();
        canvas = window.findChild<ui::CanvasWidget*>();
        whole = canvas->parentWidget();
        canvas->setSnapSettings({});
        canvas->setOsnapEnabled(false);
        canvas->setGridSnapEnabled(false);
        canvas->setPolarTrackingEnabled(false);
        canvas->setOrthoEnabled(false);
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QCoreApplication::processEvents();
    }
    static void mouse(QWidget* on, QEvent::Type type, const QPointF& at, Qt::MouseButton button) {
        QMouseEvent event{type, at, on->mapToGlobal(at), button, button, Qt::NoModifier};
        QApplication::sendEvent(on, &event);
    }
    static void click(QWidget* on, const QPointF& at) {
        mouse(on, QEvent::MouseMove, at, Qt::NoButton);
        mouse(on, QEvent::MouseButtonPress, at, Qt::LeftButton);
        mouse(on, QEvent::MouseButtonRelease, at, Qt::LeftButton);
    }
    static void wheel(QWidget* on, const QPointF& at) {
        QWheelEvent event{at, on->mapToGlobal(at), {}, {0, 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false};
        QApplication::sendEvent(on, &event);
    }
    [[nodiscard]] std::vector<QWidget*> others() const {
        std::vector<QWidget*> out;
        for (auto* pane : whole->findChildren<QWidget*>(QStringLiteral("modelPane"), Qt::FindDirectChildrenOnly)) {
            if (pane->isVisible()) {
                out.push_back(pane);
            }
        }
        return out;
    }
    [[nodiscard]] model::ViewArea seen() const { return canvas->shownArea(); }
    [[nodiscard]] model::Document saved() {
        run("_QSAVE");
        auto document = pongocad::io::native::loadFile(ui::toPath(folder.filePath(QStringLiteral("panes.pongo"))));
        REQUIRE(document);
        return std::move(*document);
    }
};

bool same(const model::ViewArea& a, const model::ViewArea& b) {
    return geo::areClose(a.center, b.center, 1e-6 * b.height) && std::abs(a.height - b.height) < 1e-6 * b.height;
}

} // namespace

TEST_CASE("The model is divided into parts and joined again", "[ui][viewport]") {
    Desk desk;
    const auto before = desk.seen();
    const QSize whole = desk.whole->size();
    CHECK(desk.canvas->size() == whole);

    desk.run("RZUTNIE4");
    CHECK(desk.others().size() == 3);
    CHECK(desk.canvas->width() < whole.width() / 2);
    CHECK(desk.canvas->height() < whole.height() / 2);
    CHECK(same(desk.seen(), before)); // the same middle and height

    desk.run("RZUTNIE1");
    CHECK(desk.others().empty());
    CHECK(desk.canvas->size() == whole);
    CHECK(same(desk.seen(), before));

    desk.run("RZUTNIE"); // asks how many and how
    CHECK(desk.canvas->submitToolInput(QStringLiteral("_R")));
    CHECK(desk.canvas->submitToolInput(QStringLiteral("_L")));
    CHECK(desk.others().size() == 2);
    CHECK(desk.canvas->height() > whole.height() - 10); // the large one
    CHECK_FALSE(desk.canvas->activeDrawTool() == ui::ActiveDrawTool::Views);
}

TEST_CASE("A line begins in one part and ends in another", "[ui][viewport]") {
    Desk desk;
    desk.run("RZUTNIE2");
    REQUIRE(desk.canvas->submitToolInput(QStringLiteral("_S")));
    REQUIRE(desk.others().size() == 1);
    const auto here = desk.seen();
    const auto place = desk.canvas->geometry();
    auto* other = desk.others().front();

    // The wheel works there without choosing it.
    for (int i = 0; i < 5; ++i) {
        Desk::wheel(other, {200, 200});
    }
    CHECK(same(desk.seen(), here));
    CHECK(desk.canvas->geometry() == place);

    desk.run("LINIA");
    const auto from = desk.canvas->screenToWorld({150, 150});
    Desk::click(desk.canvas, {150, 150});
    const auto otherPlace = other->geometry();
    Desk::click(other, {100, 300}); // only chooses it
    CHECK(desk.canvas->geometry() == otherPlace);
    CHECK(other->geometry() == place);
    CHECK(desk.seen().height < here.height * 0.9);
    const auto to = desk.canvas->screenToWorld({220, 260});
    Desk::click(desk.canvas, {220, 260});
    desk.canvas->cancelActiveTool();

    const auto saved = desk.saved();
    REQUIRE(saved.entities().size() == 3);
    const auto* line = std::get_if<geo::LineSegment>(&saved.entities().back().geometry);
    REQUIRE(line != nullptr);
    CHECK(geo::areClose(line->start, from, 1e-6));
    CHECK(geo::areClose(line->end, to, 1e-6));

    Desk::click(other, {50, 50}); // back
    CHECK(same(desk.seen(), here));
    CHECK(desk.canvas->geometry() == place);
}

TEST_CASE("Parts are resized and shown only in the model", "[ui][viewport]") {
    Desk desk;
    desk.run("RZUTNIE4");
    const auto before = desk.canvas->geometry();
    const QPointF cross{desk.whole->width() / 2.0, desk.whole->height() / 2.0};
    Desk::mouse(desk.whole, QEvent::MouseButtonPress, cross, Qt::LeftButton);
    Desk::mouse(desk.whole, QEvent::MouseMove, cross + QPointF{100, 60}, Qt::LeftButton);
    Desk::mouse(desk.whole, QEvent::MouseButtonRelease, cross + QPointF{100, 60}, Qt::LeftButton);
    const auto large = desk.canvas->geometry();
    CHECK(std::abs(large.width() - before.width() - 100) <= 1);
    CHECK(std::abs(large.height() - before.height() - 60) <= 1);
    for (const auto* pane : desk.others()) {
        CHECK_FALSE(pane->geometry().intersects(large));
    }

    Desk::wheel(desk.canvas, {50, 50});
    const auto seen = desk.seen();
    model::SpaceId sheet;
    {
        const auto saved = desk.saved();
        sheet = saved.layouts().front().id;
    }
    desk.canvas->showSpace(sheet);
    CHECK(desk.others().empty());
    CHECK(desk.canvas->size() == desk.whole->size());
    desk.canvas->showSpace(model::SpaceId::model());
    CHECK(desk.others().size() == 3);
    CHECK(desk.canvas->geometry() == large);
    CHECK(same(desk.seen(), seen));

    // Each drawing has its own division.
    desk.run("_NEW");
    CHECK(desk.others().empty());
    desk.window.findChild<QTabBar*>(QStringLiteral("drawingTabs"))->setCurrentIndex(1);
    QCoreApplication::processEvents();
    CHECK(desk.others().size() == 3);
    CHECK(same(desk.seen(), seen));
}

TEST_CASE("A drawing opens divided as it was saved", "[ui][viewport]") {
    Desk desk;
    CHECK_FALSE(desk.window.isWindowModified());
    desk.run("RZUTNIE2");
    REQUIRE(desk.canvas->submitToolInput(QStringLiteral("_S")));
    CHECK(desk.window.isWindowModified()); // else it would be lost without a question
    for (int i = 0; i < 4; ++i) {
        Desk::wheel(desk.others().front(), {200, 200});
        Desk::wheel(desk.canvas, {50, 60});
    }
    const auto seen = desk.seen();
    const auto place = desk.canvas->geometry();
    const auto saved = desk.saved();
    REQUIRE(saved.screenParts().size() == 2);
    CHECK_FALSE(desk.window.isWindowModified());
    Desk::wheel(desk.canvas, {50, 60}); // looking around changes nothing
    CHECK_FALSE(desk.window.isWindowModified());

    desk.run("_CLOSE");
    REQUIRE(desk.window.openDrawingFile(desk.folder.filePath(QStringLiteral("panes.pongo"))));
    QCoreApplication::processEvents();
    CHECK_FALSE(desk.window.isWindowModified());
    REQUIRE(desk.others().size() == 1);
    CHECK(desk.canvas->geometry() == place);
    CHECK(same(desk.seen(), seen));
    Desk::click(desk.others().front(), {50, 50});
    CHECK(same(desk.seen(), saved.screenParts()[1].area));
}

TEST_CASE("Viewports are saved under a name and shown again", "[ui][viewport]") {
    Desk desk;
    desk.run("RZUTNIE3");
    REQUIRE(desk.canvas->submitToolInput(QStringLiteral("_L")));
    Desk::wheel(desk.canvas, {50, 60});
    const auto seen = desk.seen();
    const auto place = desk.canvas->geometry();
    const auto inDialog = [&](const std::function<void(QWidget&)>& action) {
        bool done = false;
        QTimer::singleShot(0, [&] {
            auto* dialog = QApplication::activeModalWidget();
            REQUIRE(dialog != nullptr);
            action(*dialog);
            done = true;
            if (dialog->isVisible()) {
                dialog->close();
            }
        });
        desk.run("NAZWANERZUTNIE");
        CHECK(done);
    };
    inDialog([](QWidget& dialog) {
        dialog.findChild<QPushButton*>(QStringLiteral("partsNew"))->click();
        auto* list = dialog.findChild<QListWidget*>(QStringLiteral("screenParts"));
        list->item(0)->setText(QStringLiteral("*zla"));
        CHECK_FALSE(list->item(0)->text().startsWith(QLatin1Char{'*'}));
        list->item(0)->setText(QStringLiteral("Detal"));
    });
    const auto saved = desk.saved();
    REQUIRE(saved.namedScreenParts().size() == 1);
    CHECK(saved.namedScreenParts()[0].name == "Detal");
    CHECK(saved.namedScreenParts()[0].parts.size() == 3);

    desk.run("RZUTNIE1");
    CHECK(desk.others().empty());
    SECTION("from the window") {
        inDialog([](QWidget& dialog) { dialog.findChild<QPushButton*>(QStringLiteral("partsShow"))->click(); });
    }
    SECTION("from the menu, also when a sheet is shown") {
        desk.canvas->showSpace(saved.layouts().front().id);
        QAction* found = nullptr;
        for (auto* menu : desk.window.findChildren<QMenu*>()) {
            emit menu->aboutToShow();
            for (auto* action : menu->actions()) {
                found = action->text() == QStringLiteral("Detal") ? action : found;
            }
            if (found != nullptr) {
                break;
            }
        }
        REQUIRE(found != nullptr);
        found->trigger();
    }
    CHECK(desk.others().size() == 2);
    CHECK(desk.canvas->geometry() == place);
    CHECK(same(desk.seen(), seen));
}

TEST_CASE("Every part shows the drawing and its selection", "[ui][viewport]") {
    Desk desk;
    desk.run("RZUTNIE2");
    REQUIRE(desk.canvas->submitToolInput(QStringLiteral("_S")));
    auto* other = desk.others().front();
    const auto plain = other->grab().toImage();
    CHECK(plain == other->grab().toImage());
    desk.canvas->selectAll();
    CHECK(plain != other->grab().toImage());
    desk.canvas->clearSelection();
    CHECK(plain == other->grab().toImage());
    desk.canvas->setGridVisible(!desk.canvas->isGridVisible());
    CHECK(plain != other->grab().toImage());
}
