// Constraints of the drawing itself in the main window.

#include <pongocad/core/model/Document.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/BlockParametersDialog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>

#include <algorithm>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace native = pongocad::io::native;
using Catch::Approx;
using pongocad::ui::BlockParametersDialog;
using pongocad::ui::CanvasWidget;
using pongocad::ui::MainWindow;

namespace {

struct Session {
    QTemporaryDir folder;
    std::filesystem::path path;
    MainWindow window;
    CanvasWidget* canvas{nullptr};

    Session() {
        QSettings{}.remove(QStringLiteral("files/recent"));
        path = std::filesystem::path{folder.path().toStdU16String()} / "wiazania.pongo";
        model::Document doc;
        doc.addEntity(geo::LineSegment{{0, 0}, {100, 0}});
        doc.addEntity(geo::LineSegment{{100, 0}, {100, 60}});
        REQUIRE(native::saveFile(doc, path));
        REQUIRE(window.openDrawingFile(QString::fromStdU16String(path.u16string())));
        canvas = window.findChild<CanvasWidget*>();
        window.resize(1200, 800);
        window.show();
        QCoreApplication::processEvents();
        canvas->zoomExtents();
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    }
    void click(const geo::Vec2& world) {
        const QPointF at = canvas->worldToScreen(world);
        for (const auto type : {QEvent::MouseMove, QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            const auto button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
            QMouseEvent event{type, at, canvas->mapToGlobal(at), button, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier};
            QCoreApplication::sendEvent(canvas, &event);
        }
    }
    [[nodiscard]] model::Document saved() {
        run("ZAPISZ");
        auto loaded = native::loadFile(path);
        REQUIRE(loaded);
        return std::move(*loaded);
    }
    [[nodiscard]] geo::LineSegment line(std::size_t at) { return std::get<geo::LineSegment>(saved().entities().at(at).geometry); }
    [[nodiscard]] QAction* item(const char* name) {
        for (auto* menu : window.findChildren<QMenu*>()) {
            if (menu->title().contains(QStringLiteral("Rodzaje wi"))) {
                for (auto* action : menu->actions()) {
                    if (action->objectName() == QLatin1String{name}) {
                        return action;
                    }
                }
            }
        }
        return nullptr;
    }
};

} // namespace

TEST_CASE("A drawing is tied, edited, saved and opened", "[ui][constraints]") {
    Session s;
    s.canvas->setSelection(std::vector{model::EntityId{1}, model::EntityId{2}});
    const auto plain = s.canvas->grab().toImage();
    s.run("WIĄZANIAAUTO");
    CHECK(s.canvas->grab().toImage() != plain); // the signs
    auto doc = s.saved();
    CHECK(doc.blockBehavior() == nullptr);
    CHECK(doc.ties().constraints.size() == 3);

    // The common corner goes along with the other line.
    s.canvas->setSelection(std::vector{model::EntityId{2}});
    s.run("PRZESUŃ");
    REQUIRE(s.canvas->submitToolInput(QStringLiteral("0,0")));
    REQUIRE(s.canvas->submitToolInput(QStringLiteral("30,20")));
    CHECK(s.line(0).end.x == Approx(130));
    CHECK(s.line(0).end.y == Approx(20));
    CHECK(s.line(0).start.y == Approx(20));

    REQUIRE(s.window.openDrawingFile(QString::fromStdU16String(s.path.u16string())));
    s.canvas->setSelection(std::vector{model::EntityId{1}, model::EntityId{2}});
    s.run("USUŃWIĄZANIA");
    CHECK(s.saved().ties().constraints.empty());
}

TEST_CASE("The menu ties lines of a drawing", "[ui][constraints]") {
    Session s;
    auto* equal = s.item("tieEqual");
    REQUIRE(equal != nullptr);
    CHECK(equal->parent() != nullptr);
    equal->trigger();
    s.click({30, 0});
    s.click({100, 40});
    s.canvas->cancelActiveTool();
    CHECK(s.line(1).length() == Approx(100));
}

TEST_CASE("A dimension of a drawing is added, double-clicked and put in the window", "[ui][constraints][formulas]") {
    Session s;
    s.run("WIĄZANIEWYM");
    s.click({40, 0});
    REQUIRE(s.canvas->submitToolInput(QStringLiteral("80")));
    REQUIRE(s.canvas->submitToolInput(QStringLiteral("Szer")));
    CHECK(s.line(0).length() == Approx(80));
    s.canvas->zoomExtents();
    (void)s.canvas->grab();

    // The dimension lies beside the line; look for it as the user would.
    const QPointF middle = s.canvas->worldToScreen(geo::midpoint(s.line(0).start, s.line(0).end));
    for (int down = -60; down <= 60 && s.canvas->activeDrawTool() == pongocad::ui::ActiveDrawTool::None; down += 6) {
        const QPointF at = middle + QPointF{0.0, static_cast<double>(down)};
        QMouseEvent twice{QEvent::MouseButtonDblClick, at, s.canvas->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
        QCoreApplication::sendEvent(s.canvas, &twice);
    }
    REQUIRE(s.canvas->activeDrawTool() != pongocad::ui::ActiveDrawTool::None);
    REQUIRE(s.canvas->submitToolInput(QStringLiteral("120")));
    CHECK(s.line(0).length() == Approx(120));

    QTimer::singleShot(0, [&] {
        auto* dialog = s.window.findChild<BlockParametersDialog*>();
        REQUIRE(dialog != nullptr);
        dialog->findChild<QPushButton*>(QStringLiteral("addVariable"))->click();
        auto* variables = dialog->findChild<QTableWidget*>(QStringLiteral("blockVariables"));
        variables->item(0, 0)->setText(QStringLiteral("n"));
        variables->item(0, 1)->setText(QStringLiteral("70"));
        auto* table = dialog->findChild<QTableWidget*>(QStringLiteral("blockParameters"));
        CHECK(table->item(0, 2)->text() == QStringLiteral("120"));
        table->item(0, 3)->setText(QStringLiteral("2 * n"));
        dialog->findChild<QPushButton*>(QStringLiteral("applyParameters"))->click();
        CHECK(s.line(0).length() == Approx(140)); // the window is still open
        variables->item(0, 1)->setText(QStringLiteral("45"));
        dialog->accept();
    });
    s.run("PARAMETRY");
    CHECK(s.line(0).length() == Approx(90));
    const auto doc = s.saved();
    REQUIRE(doc.ties().variables.size() == 1);
    CHECK(doc.ties().parameters.at(0).formula == "2 * n");
}

TEST_CASE("Tied objects go through the clipboard", "[ui][constraints]") {
    Session s;
    const std::vector both{model::EntityId{1}, model::EntityId{2}};
    s.canvas->setSelection(both);
    s.run("WIĄZANIAAUTO");
    s.canvas->setSelection(both);
    s.run("_COPYCLIP");
    s.run("_PASTECLIP");
    s.click({40, 100});
    const auto doc = s.saved();
    CHECK(doc.entityCount() == 4);
    CHECK(doc.ties().constraints.size() == 6);
}

TEST_CASE("CONSTRAINTBAR hides the signs only", "[ui][constraints]") {
    Session s;
    s.canvas->setSelection(std::vector{model::EntityId{1}, model::EntityId{2}});
    s.run("WIĄZANIAAUTO");
    s.canvas->setSelection(std::vector<model::EntityId>{});
    const auto shown = s.canvas->grab().toImage();
    s.run("PASEKWIĄZAŃ");
    CHECK(s.canvas->grab().toImage() != shown);
    CHECK_FALSE(s.canvas->constraintsShown());
    CHECK(s.saved().ties().constraints.size() == 3);
    s.run("PASEKWIĄZAŃ");
    CHECK(s.canvas->constraintsShown());
}
