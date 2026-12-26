// How long everyday work takes in a drawing with 50k objects of many kinds.
// Each operation is done once: it shows what is slow, not small differences.
//   pongocad_ui_benchmarks "[window]"

#include <catch2/catch_test_macros.hpp>

#include <pongocad/core/geometry/Dimension.hpp>
#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/model/Associations.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/tools/ObjectFilter.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <QThread>
#include <QWheelEvent>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace pongocad;
namespace geo = core::geometry;
namespace model = core::model;

constexpr int kObjects = 50'000;
constexpr int kInRow = 250;

/// In each cell of a grid something else; every tenth is a dimension of the
/// line before it.
model::Document largeDrawing() {
    model::Document doc;
    std::vector<model::LayerId> layers;
    for (int i = 0; i < 20; ++i) {
        layers.push_back(doc.addLayer("Bench " + std::to_string(i), {static_cast<std::uint8_t>(10 * i), 200, 100}));
    }
    std::vector<model::Entity> parts(5);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        parts[i].geometry = geo::Circle{{0, 0}, 1.0 + static_cast<double>(i)};
    }
    const auto block = model::makeBlock("Bench", {}, std::move(parts));
    doc.defineBlock(block);
    for (int i = 0; i < kObjects; ++i) {
        const geo::Vec2 p{20.0 * (i % kInRow), 20.0 * (i / kInRow)};
        const auto layer = layers[static_cast<std::size_t>(i / 7 % 20)];
        const auto add = [&](model::EntityGeometry geometry) { doc.addEntity(std::move(geometry), layer); };
        switch (i % 10) {
            case 0:
            case 1:
            case 2: add(geo::LineSegment{p, p + geo::Vec2{15, 10}}); break;
            case 3: {
                geo::Dimension d;
                d.first = p - geo::Vec2{20, 0};
                d.second = d.first + geo::Vec2{15, 10};
                d.linePoint = d.first + geo::Vec2{0, 14};
                auto entity = *doc.findEntity(doc.addEntity(d, layer));
                entity.links = model::linksOf(doc, entity);
                doc.updateEntity(entity);
                break;
            }
            case 4: add(geo::Circle{p, 6}); break;
            case 5: add(geo::Arc{p, 7, geo::Angle::fromDegrees(20), geo::Angle::fromDegrees(200)}); break;
            case 6:
            case 7: add(geo::Polyline::makeRectangle(p, p + geo::Vec2{12, 9})); break;
            case 8: {
                geo::Text text;
                text.position = p;
                text.content = "T" + std::to_string(i);
                add(text);
                break;
            }
            default: {
                model::Insert insert;
                insert.block = block;
                insert.position = p;
                add(insert);
            }
        }
    }
    return doc;
}

struct Work {
    QTemporaryDir folder;
    ui::MainWindow window;
    ui::CanvasWidget* canvas{window.findChild<ui::CanvasWidget*>()};

    void settle() {
        QCoreApplication::processEvents();
        static_cast<void>(canvas->grab());
        QCoreApplication::processEvents();
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    }
    void type(const char* input) { static_cast<void>(canvas->submitToolInput(QString::fromUtf8(input))); }
    void mouse(QEvent::Type kind, const QPointF& at, Qt::MouseButton button = Qt::NoButton) {
        QMouseEvent event{kind, at, canvas->mapToGlobal(at), button, kind == QEvent::MouseButtonPress ? button : Qt::NoButton, {}};
        QCoreApplication::sendEvent(canvas, &event);
    }
    void time(const char* what, const std::function<void()>& work) {
        QElapsedTimer timer;
        timer.start();
        work();
        settle();
        std::printf("%8lld ms  %s\n", static_cast<long long>(timer.elapsed()), what);
        std::fflush(stdout);
    }
};

} // namespace

TEST_CASE("Work on a drawing with 50k objects", "[!benchmark][window]") {
    Work w;
    const auto path = w.folder.filePath(QStringLiteral("large.pongo"));
    const auto dxf = w.folder.filePath(QStringLiteral("large.dxf"));
    const auto doc = largeDrawing();
    w.canvas->resize(1600, 900);

    w.time("write .pongo", [&] { REQUIRE(ui::saveDrawing(doc, ui::toPath(path))); });
    w.time("write .dxf", [&] { REQUIRE(ui::saveDrawing(doc, ui::toPath(dxf))); });
    w.time("read .dxf", [&] { REQUIRE(ui::loadDrawing(ui::toPath(dxf))); });
    w.time("open .pongo", [&] { REQUIRE(w.window.openDrawingFile(path)); });
    w.time("zoom to everything", [&] { w.canvas->zoomExtents(); });
    w.time("pan, 10 frames", [&] {
        for (int i = 0; i < 10; ++i) {
            w.canvas->panByScreenDelta(5, 0);
            static_cast<void>(w.canvas->grab());
        }
    });
    w.time("move the mouse, 100 frames", [&] {
        for (int i = 0; i < 100; ++i) {
            w.mouse(QEvent::MouseMove, {300.0 + 5 * i, 300.0 + 2 * i});
            static_cast<void>(w.canvas->grab());
        }
    });
    w.time("draw 20 lines", [&] {
        w.run("_LINE");
        w.type("0,0");
        for (int i = 0; i < 20; ++i) {
            w.type(i % 2 == 0 ? "@7,3" : "@7,-3");
            w.settle();
        }
        w.canvas->cancelActiveTool();
    });
    w.time("snap while drawing, 100 frames", [&] {
        w.run("_LINE");
        w.type("0,0");
        for (int i = 0; i < 100; ++i) {
            w.mouse(QEvent::MouseMove, {300.0 + 5 * i, 300.0 + 2 * i});
            static_cast<void>(w.canvas->grab());
        }
        w.canvas->cancelActiveTool();
    });
    w.time("select everything", [&] { w.canvas->selectAll(); });
    w.time("open Properties", [&] { w.run("_PROPERTIES"); });
    w.time("close Properties", [&] { w.run("_PROPERTIES"); });
    w.time("quick properties", [&] { w.canvas->setQuickPropertiesShown(true); });
    w.canvas->setQuickPropertiesShown(false);
    w.time("copy", [&] { w.run("_COPYCLIP"); });
    w.time("paste", [&] {
        w.run("_PASTECLIP");
        w.type("9000,0");
    });
    w.time("undo pasting", [&] { w.run("_UNDO"); });
    w.canvas->selectAll();
    w.time("MOVE, 10 frames of the preview", [&] {
        w.run("_MOVE");
        w.type("0,0");
        for (int i = 0; i < 10; ++i) {
            w.mouse(QEvent::MouseMove, {300.0 + 5 * i, 300.0});
            static_cast<void>(w.canvas->grab());
        }
    });
    w.time("MOVE everything", [&] { w.type("3,4"); });
    w.time("undo", [&] { w.run("_UNDO"); });
    w.time("redo", [&] { w.run("_REDO"); });
    w.canvas->selectAll();
    w.time("ROTATE everything", [&] {
        w.run("_ROTATE");
        w.type("0,0");
        w.type("30");
    });
    w.time("undo", [&] { w.run("_UNDO"); });
    w.canvas->selectAll();
    w.time("ERASE everything", [&] { w.run("_ERASE"); });
    w.time("undo", [&] { w.run("_UNDO"); });
    w.canvas->selectAll();
    w.time("EXPLODE everything", [&] { w.run("_EXPLODE"); });
    w.time("undo", [&] { w.run("_UNDO"); });
    w.canvas->clearSelection();
    w.time("TRIM, one line", [&] {
        w.run("_TRIM");
        w.settle();
        w.canvas->cancelActiveTool();
    });
    w.time("properties for FILTER", [&] { static_cast<void>(tools::filterProperties(doc)); });
    w.time("save", [&] { w.run("_QSAVE"); });
}

TEST_CASE("Work on a sheet that shows 50k objects in four views", "[!benchmark][window]") {
    Work w;
    auto doc = largeDrawing();
    const auto extents = doc.computeExtents(model::SpaceId::model());
    const auto sheet = doc.makeLayout();
    doc.setLayouts({sheet});
    doc.setCurrentSpace(sheet.id);
    std::vector<model::EntityId> views;
    for (int i = 0; i < 4; ++i) {
        model::SheetView view;
        view.center = {80.0 + 140.0 * (i % 2), 60.0 + 95.0 * (i / 2)};
        view.width = 130.0;
        view.height = 85.0;
        views.push_back(doc.addEntity(view.showing(extents)));
    }
    ui::CanvasWidget canvas; // on its own: a window that is not shown would lay it out very small
    w.canvas = &canvas;
    core::commands::UndoStack undo;
    canvas.resize(1600, 900);
    canvas.setDocumentAndUndoStack(&doc, &undo);
    static_cast<void>(canvas.grab()); // learns its size
    w.time("show the sheet", [&] { canvas.zoomExtents(); });
    w.time("pan the sheet, 10 frames", [&] {
        for (int i = 0; i < 10; ++i) {
            canvas.panByScreenDelta(5, 0);
            static_cast<void>(canvas.grab());
        }
    });
    canvas.setAttribute(Qt::WA_DontShowOnScreen);
    canvas.show(); // a hidden one is always drawn sharp
    w.time("zoom the sheet with the wheel, 10 frames", [&] {
        for (int i = 0; i < 10; ++i) {
            const QPointF at{800.0, 450.0};
            QWheelEvent wheel{at, at, {}, {0, i < 5 ? 120 : -120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false};
            QCoreApplication::sendEvent(&canvas, &wheel);
            static_cast<void>(canvas.grab());
        }
    });
    QThread::msleep(200);
    w.settle(); // sharp again
    w.time("draw 10 lines on the sheet", [&] {
        for (int i = 0; i < 10; ++i) {
            doc.addEntity(geo::LineSegment{{10.0 + i, 10.0}, {12.0 + i, 14.0}});
            canvas.update();
            static_cast<void>(canvas.grab());
        }
    });
    w.time("select a view", [&] { canvas.setSelection(std::span{views}.first(1)); });
    canvas.clearSelection();
    w.settle();
    REQUIRE(canvas.enterSheetView(views[0]));
    w.settle();
    w.time("pan the model in a view, 10 frames", [&] {
        for (int i = 0; i < 10; ++i) {
            canvas.panByScreenDelta(5, 0);
            static_cast<void>(canvas.grab());
        }
    });
    canvas.setDocumentAndUndoStack(nullptr, nullptr);
}
