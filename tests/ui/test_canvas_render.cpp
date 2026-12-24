#include <catch2/catch_test_macros.hpp>

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Dimension.hpp>
#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/ui/CanvasWidget.hpp>

#include <QCoreApplication>
#include <QEventLoop>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QTimer>

#include <memory>
#include <variant>
#include <vector>

namespace {

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
using microcad::ui::CanvasWidget;

constexpr int kWidth = 400;
constexpr int kHeight = 300;

/// Off-screen canvas over a shared document.
struct TestCanvas {
    CanvasWidget canvas;

    TestCanvas(model::Document& doc, microcad::core::commands::UndoStack& undo) {
        canvas.setDocumentAndUndoStack(&doc, &undo);
        canvas.resize(kWidth, kHeight);
        QResizeEvent resize{QSize{kWidth, kHeight}, QSize{}};
        QCoreApplication::sendEvent(&canvas, &resize);
    }

    QImage render() {
        QImage image{kWidth, kHeight, QImage::Format_ARGB32_Premultiplied};
        canvas.render(&image);
        return image;
    }
};

struct Fixture {
    model::Document doc;
    microcad::core::commands::UndoStack undo;

    Fixture() {
        doc.addEntity(geo::LineSegment{{0.0, 0.0}, {100.0, 50.0}});
        doc.addEntity(geo::Circle{{40.0, 20.0}, 15.0});
    }

    /// What a canvas that never painted before shows for the same state.
    QImage freshRender(bool selectAll) {
        TestCanvas fresh{doc, undo};
        fresh.canvas.zoomExtents();
        if (selectAll) {
            fresh.canvas.selectAll();
        }
        return fresh.render();
    }
};

} // namespace

TEST_CASE("Canvas scene cache follows document changes", "[ui][render]") {
    Fixture f;
    TestCanvas cached{f.doc, f.undo};
    cached.canvas.zoomExtents();
    const QImage before = cached.render();
    CHECK(before == f.freshRender(false));

    // Same extents, extra geometry inside them.
    f.doc.addEntity(geo::LineSegment{{0.0, 50.0}, {100.0, 0.0}});
    const QImage after = cached.render();
    CHECK(after != before);
    CHECK(after == f.freshRender(false));

    // Hiding and showing the layer are document changes too. (A fresh canvas
    // would zoom to different extents, so compare with this canvas' images.)
    auto layer = *f.doc.findLayer(f.doc.entities().front().layerId);
    layer.visible = false;
    f.doc.updateLayer(layer);
    CHECK(cached.render() != after);
    layer.visible = true;
    f.doc.updateLayer(layer);
    CHECK(cached.render() == after);
}

TEST_CASE("Canvas scene cache follows selection and view changes", "[ui][render]") {
    Fixture f;
    TestCanvas cached{f.doc, f.undo};
    cached.canvas.zoomExtents();
    const QImage plain = cached.render();

    cached.canvas.selectAll();
    const QImage selected = cached.render();
    CHECK(selected != plain);
    CHECK(selected == f.freshRender(true));

    cached.canvas.clearSelection();
    CHECK(cached.render() == plain);

    cached.canvas.panByScreenDelta(25.0, 0.0);
    CHECK(cached.render() != plain);
    cached.canvas.panByScreenDelta(-25.0, 0.0);
    CHECK(cached.render() == plain);

    cached.canvas.setGridVisible(false);
    CHECK(cached.render() != plain);
}

TEST_CASE("Canvas scene cache is dropped when the document is replaced", "[ui][render]") {
    Fixture first;
    TestCanvas cached{first.doc, first.undo};
    cached.canvas.zoomExtents();
    const QImage firstImage = cached.render();

    // Same revision count, different content.
    auto second = std::make_unique<Fixture>();
    second->doc.updateEntity([&] {
        auto e = second->doc.entities().back();
        e.geometry = geo::Circle{{40.0, 20.0}, 5.0};
        return e;
    }());
    first.doc.updateEntity(first.doc.entities().back());
    REQUIRE(second->doc.revision() == first.doc.revision());

    cached.canvas.setDocumentAndUndoStack(&second->doc, &second->undo);
    CHECK(cached.render() != firstImage);
    CHECK(cached.render() == second->freshRender(false));
}

TEST_CASE("Replacing the document forgets the old selection and tool", "[ui][render]") {
    Fixture first;
    TestCanvas canvas{first.doc, first.undo};
    canvas.canvas.selectAll();
    canvas.canvas.startDrawTool(microcad::ui::ActiveDrawTool::Line);
    REQUIRE_FALSE(canvas.canvas.selectedEntityIds().empty());

    Fixture second;
    canvas.canvas.setDocumentAndUndoStack(&second.doc, &second.undo);

    CHECK(canvas.canvas.selectedEntityIds().empty());
    CHECK(canvas.canvas.activeDrawTool() == microcad::ui::ActiveDrawTool::None);
}

TEST_CASE("Acquired tracking points carry line extensions and clear per command", "[ui][tracking]") {
    Fixture f;
    TestCanvas t{f.doc, f.undo};
    t.canvas.acquireTrackingPoint({100.0, 50.0}); // end of the line
    REQUIRE(t.canvas.trackingPoints().size() == 1);
    REQUIRE(t.canvas.trackingPoints().front().extensions.size() == 1);
    const auto dir = t.canvas.trackingPoints().front().extensions.front();
    CHECK(geo::areClose(dir, geo::Vec2{100.0, 50.0}.normalized(), 1e-9));

    t.canvas.acquireTrackingPoint({100.0, 50.0}); // resting again releases it
    CHECK(t.canvas.trackingPoints().empty());

    t.canvas.acquireTrackingPoint({40.0, 20.0});
    t.canvas.startDrawTool(microcad::tools::ToolKind::Line);
    CHECK(t.canvas.trackingPoints().empty());
    t.canvas.cancelActiveTool();
}

TEST_CASE("Text typed on the canvas keeps case, spaces and Polish letters", "[ui][text]") {
    model::Document doc;
    microcad::core::commands::UndoStack undo;
    TestCanvas test{doc, undo};
    auto& canvas = test.canvas;
    const auto press = [&](int key, const QString& text, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        QKeyEvent event{QEvent::KeyPress, key, mods, text};
        return canvas.handleDynamicKeyPress(&event);
    };

    canvas.startDrawTool(microcad::tools::ToolKind::TextSingle);
    REQUIRE(canvas.submitToolInput(QStringLiteral("0,0")));
    REQUIRE(canvas.submitToolInput(QStringLiteral("10")));
    REQUIRE(canvas.submitToolInput(QStringLiteral("0")));
    const QImage empty = test.render();
    press(Qt::Key_L, QStringLiteral("L"));
    press(Qt::Key_X, QStringLiteral("ó"), Qt::ControlModifier | Qt::AltModifier); // AltGr
    press(Qt::Key_X, QStringLiteral("x"));
    press(Qt::Key_Backspace, QString{});
    press(Qt::Key_Space, QStringLiteral(" "));
    press(Qt::Key_1, QStringLiteral("1"));
    CHECK(test.render() != empty); // shown while typing
    CHECK_FALSE(press(Qt::Key_Z, QStringLiteral("\x1a"), Qt::ControlModifier));
    CHECK(press(Qt::Key_Return, QStringLiteral("\r")));
    REQUIRE(canvas.submitToolInput(QStringLiteral("z Linii Poleceń")));
    press(Qt::Key_Return, QStringLiteral("\r"));

    CHECK(canvas.activeDrawTool() == microcad::tools::ToolKind::None);
    REQUIRE(doc.entityCount() == 2);
    CHECK(std::get<geo::Text>(doc.entities()[0].geometry).content == "Ló 1");
    CHECK(std::get<geo::Text>(doc.entities()[1].geometry).content == "z Linii Poleceń");
}

TEST_CASE("Point, ellipse and text are painted", "[ui][render]") {
    for (const model::EntityGeometry& geometry : {
             model::EntityGeometry{geo::Point{{0.0, 0.0}}},
             model::EntityGeometry{geo::Ellipse{{0.0, 0.0}, {40.0, 0.0}, 0.5, {}, {}}},
             model::EntityGeometry{geo::Text{{-20.0, 0.0}, 10.0, geo::Angle{}, "Test"}},
         }) {
        INFO("type " << geometry.index());
        model::Document doc;
        microcad::core::commands::UndoStack undo;
        TestCanvas test{doc, undo};
        const QImage blank = test.render();
        const auto id = doc.addEntity(geometry);
        const QImage drawn = test.render();
        CHECK(drawn != blank);
        test.canvas.setSelection(std::vector{id});
        CHECK(test.render() != drawn);
    }
}

TEST_CASE("Canvas draws linetypes and lineweights", "[ui][render][linestyle]") {
    model::Document doc;
    microcad::core::commands::UndoStack undo;
    const auto id = doc.addEntity(geo::LineSegment{{0.0, 0.0}, {200.0, 0.0}});
    doc.addEntity(geo::Point{{0.0, 60.0}});
    TestCanvas view{doc, undo};
    view.canvas.setGridVisible(false);
    view.canvas.zoomExtents();

    // Pixels of the line: brighter than the background, near its row.
    const auto litPixels = [&] {
        const QImage image = view.render();
        const int row = qRound(view.canvas.worldToScreen({0.0, 0.0}).y());
        const int left = qRound(view.canvas.worldToScreen({100.0, 0.0}).x());
        const int right = qRound(view.canvas.worldToScreen({195.0, 0.0}).x());
        int lit = 0;
        for (int y = row - 4; y <= row + 4; ++y) {
            for (int x = left; x < right; ++x) {
                lit += qGray(image.pixel(x, y)) > 120 ? 1 : 0;
            }
        }
        return lit;
    };
    const int solid = litPixels();
    REQUIRE(solid > 0);

    auto entity = *doc.findEntity(id);
    entity.linetype = doc.findLinetypeByName("HIDDEN")->id;
    doc.updateEntity(entity);
    const int dashed = litPixels();
    CHECK(dashed < solid * 85 / 100);
    CHECK(dashed > solid * 45 / 100);

    entity.linetype = {};
    entity.lineweight = model::Lineweight{100};
    doc.updateEntity(entity);
    CHECK(litPixels() >= solid * 3);
    view.canvas.setLineweightsShown(false);
    CHECK(litPixels() == solid);
}

TEST_CASE("Dimension commands work through the real canvas", "[ui][dimension]") {
    using microcad::tools::ToolKind;
    Fixture f;
    TestCanvas view{f.doc, f.undo};
    auto& canvas = view.canvas;
    canvas.zoomExtents();
    const auto type = [&](const char* input) {
        INFO(input);
        CHECK(canvas.submitToolInput(QString::fromUtf8(input)));
    };
    const auto press = [&](int key, const QString& text = {}) {
        QKeyEvent event{QEvent::KeyPress, key, Qt::NoModifier, text};
        canvas.handleDynamicKeyPress(&event);
    };

    // Picks the circle, then places the text.
    canvas.startDrawTool(ToolKind::DimRadius);
    type("55,20");
    const QImage preview = view.render();
    type("40,60");
    CHECK(canvas.activeDrawTool() == ToolKind::None);
    REQUIRE(f.doc.entityCount() == 3);
    CHECK(std::get<geo::Dimension>(f.doc.entities()[2].geometry).measuredText() == "R15");
    CHECK(preview != view.render());

    // Two points, own text typed key by key, then the place.
    canvas.startDrawTool(ToolKind::DimLinear);
    type("0,0");
    type("100,50");
    type("T");
    press(Qt::Key_A, QStringLiteral("około <>"));
    press(Qt::Key_Return);
    type("50,-20");
    REQUIRE(f.doc.entityCount() == 4);
    CHECK(std::get<geo::Dimension>(f.doc.entities()[3].geometry).displayedText() == "około 100");

    // The chain ends with Enter and is undone one dimension at a time.
    canvas.startDrawTool(ToolKind::DimContinue);
    type("130,50");
    type("150,50");
    press(Qt::Key_Return);
    CHECK(canvas.activeDrawTool() == ToolKind::None);
    CHECK(f.doc.entityCount() == 6);
    f.undo.undo(f.doc);
    CHECK(f.doc.entityCount() == 5);

}

TEST_CASE("Resting on lines feeds the Parallel and Apparent Intersection modes", "[ui][tracking][curves]") {
    model::Document doc;
    microcad::core::commands::UndoStack undo;
    doc.addEntity(geo::LineSegment{{0, 60}, {60, 90}});
    doc.addEntity(geo::LineSegment{{120, 100}, {120, 60}});
    doc.addEntity(geo::Point{{220, 190}}); // keeps the rest away from the view cube
    TestCanvas t{doc, undo};
    auto settings = t.canvas.snapSettings();
    // both off by default, as in AutoCAD
    CHECK_FALSE((settings.parallel || settings.apparentIntersection));
    settings.parallel = settings.apparentIntersection = true;
    t.canvas.setSnapSettings(settings);
    t.canvas.setObjectTrackingEnabled(false);
    t.canvas.zoomExtents();
    t.canvas.setPolarTrackingEnabled(false);
    const auto mouse = [&](QEvent::Type type, const geo::Vec2& at) {
        const QPointF p = t.canvas.worldToScreen(at);
        const auto button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event{type, p, p, button, button, Qt::NoModifier};
        QCoreApplication::sendEvent(&t.canvas, &event);
    };
    const auto rest = [&](const geo::Vec2& at) {
        mouse(QEvent::MouseMove, at);
        QEventLoop loop;
        QTimer::singleShot(650, &loop, &QEventLoop::quit);
        loop.exec();
    };
    const auto click = [&](const geo::Vec2& at) {
        mouse(QEvent::MouseMove, at);
        mouse(QEvent::MouseButtonPress, at);
        mouse(QEvent::MouseButtonRelease, at);
    };
    t.canvas.startDrawTool(microcad::tools::ToolKind::Line);
    click({0, 0});
    rest({15, 67.5});
    rest({120, 70});
    click({80, 40.5}); // parallel to the first line
    const auto line = std::get<geo::LineSegment>(doc.entities().back().geometry);
    CHECK(geo::isClose(line.end.y / line.end.x, 0.5, 1e-9));

    click({120.5, 119.5}); // where both would meet
    CHECK(geo::areClose(std::get<geo::LineSegment>(doc.entities().back().geometry).end, {120, 120}, 1e-9));
    t.canvas.cancelActiveTool();
}

TEST_CASE("Canvas draws texts and symbols of a linetype", "[ui][render][linestyle]") {
    model::Document doc;
    microcad::core::commands::UndoStack undo;
    const auto posts = doc.defineLinetype(
        "PLOT", "", geo::LinePattern{.dashes = {40.0}, .marks = {{.at = 20.0, .strokes = {{{-3, 4}, {3, 4}, {3, 10}, {-3, 10}}}, .filled = true}}}
    );
    const auto letters = doc.defineLinetype("LITERA", "", geo::LinePattern{.dashes = {30.0, -10.0}, .marks = {{.at = 35.0, .text = "M", .height = 8.0}}});
    doc.addEntity(geo::LineSegment{{0.0, 0.0}, {200.0, 0.0}}, std::nullopt, std::nullopt, posts);
    doc.addEntity(geo::LineSegment{{0.0, 60.0}, {200.0, 60.0}}, std::nullopt, std::nullopt, letters);
    TestCanvas view{doc, undo};
    view.canvas.setGridVisible(false);
    view.canvas.zoomExtents();
    const QImage image = view.render();
    const auto lit = [&](geo::Vec2 low, geo::Vec2 high) {
        const auto a = view.canvas.worldToScreen({low.x, high.y});
        const auto b = view.canvas.worldToScreen({high.x, low.y});
        int count = 0;
        for (int y = qRound(a.y()); y < qRound(b.y()); ++y) {
            for (int x = qRound(a.x()); x < qRound(b.x()); ++x) {
                count += qGray(image.pixel(x, y)) > 120 ? 1 : 0;
            }
        }
        return count;
    };
    CHECK(lit({118, 5}, {122, 9}) > 0); // 5 repeats of 40: symbols at 0, 40... from the middle of the first dash
    CHECK(lit({135, 4}, {145, 10}) == 0);
    CHECK(lit({140, 5}, {162, 9}) > 0);
    // Letters reach 4 above the line, in the gap only.
    CHECK(lit({0, 62}, {200, 64}) > 0);
}

TEST_CASE("Wide polylines are filled and picked by the strip", "[ui][render][width]") {
    model::Document doc;
    microcad::core::commands::UndoStack undo;
    geo::Polyline wall;
    wall.vertices = {{{0.0, 0.0}, 0.0, 20.0, 20.0}, {{100.0, 0.0}, 0.0, 20.0, 20.0}, {{100.0, 60.0}}};
    const auto id = doc.addEntity(wall);
    TestCanvas shown{doc, undo};
    shown.canvas.zoomExtents();
    const auto colorAt = [&](const QImage& image, double x, double y) {
        return image.pixelColor(shown.canvas.worldToScreen({x, y}).toPoint());
    };
    const auto clicked = [&](const geo::Vec2& at) {
        shown.canvas.clearSelection();
        const auto p = shown.canvas.worldToScreen(at);
        for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            const auto held = type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton;
            QMouseEvent event{type, p, shown.canvas.mapToGlobal(p), Qt::LeftButton, held, Qt::NoModifier};
            QCoreApplication::sendEvent(&shown.canvas, &event);
        }
        const auto ids = shown.canvas.selectedEntityIds();
        return std::vector<model::EntityId>{ids.begin(), ids.end()};
    };
    const auto image = shown.render();
    const auto filled = colorAt(image, 50.0, 7.0);
    CHECK(colorAt(image, 50.0, 30.0) != filled);
    CHECK(colorAt(image, 108.0, -8.0) == filled); // the corner has no notch
    CHECK(clicked({50.0, 14.0}).empty());
    CHECK(clicked({50.0, 7.0}) == std::vector{id});

    // What lies on the strip can still be picked.
    const auto line = doc.addEntity(geo::LineSegment{{40.0, 6.0}, {60.0, 6.0}});
    CHECK(clicked({50.0, 6.5}) == std::vector{line});

    // Gaps of a dashed one show the ground, but not at the corner.
    auto dashed = *doc.findEntity(id);
    dashed.linetype = doc.defineLinetype("WIDE", "", std::vector{10.0, -10.0});
    REQUIRE(doc.updateEntity(dashed));
    const auto gaps = shown.render();
    int empty = 0;
    for (int x = 0; x < 100; ++x) {
        empty += colorAt(gaps, x, -7.0) != filled ? 1 : 0;
    }
    CHECK(empty > 25);
    CHECK(empty < 75);
    CHECK(colorAt(gaps, 108.0, -8.0) == filled);
}
