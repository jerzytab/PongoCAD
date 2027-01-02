#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Dimension.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/EditGeometry.hpp>
#include <pongocad/ui/CanvasWidget.hpp>

#include <QCoreApplication>
#include <QEventLoop>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QTimer>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <utility>
#include <variant>
#include <vector>

namespace {

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
using pongocad::ui::CanvasWidget;

constexpr int kWidth = 400;
constexpr int kHeight = 300;

/// Off-screen canvas over a shared document.
struct TestCanvas {
    CanvasWidget canvas;

    TestCanvas(model::Document& doc, pongocad::core::commands::UndoStack& undo) {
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
    pongocad::core::commands::UndoStack undo;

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

TEST_CASE("After panning the drawing looks as if drawn anew", "[ui][render]") {
    Fixture f;
    for (int i = 0; i < 60; ++i) {
        const geo::Vec2 p{-150.0 + 17.0 * (i % 20), -60.0 + 40.0 * (i / 20)};
        f.doc.addEntity(geo::Circle{p, 9.0});
        f.doc.addEntity(geo::Polyline::makeRectangle(p, p + geo::Vec2{30.0, 11.0}));
        f.doc.addEntity(geo::Text{.position = p, .height = 6.0, .content = "Ag"});
    }
    const bool selected = GENERATE(false, true);
    TestCanvas panned{f.doc, f.undo};
    TestCanvas other{f.doc, f.undo};
    if (selected) {
        panned.canvas.selectAll();
        other.canvas.selectAll();
    }
    static_cast<void>(panned.render());
    for (const auto& [dx, dy] : {std::pair{30.0, 0.0}, std::pair{0.0, -17.0}, std::pair{-55.0, 23.0}, std::pair{8.0, 5.0}, std::pair{399.0, 0.0}, std::pair{0.5, 0.0}}) {
        panned.canvas.panByScreenDelta(dx, dy);
        other.canvas.panByScreenDelta(dx, dy); // painted only at the end of each step, by a grid turned off and on
        other.canvas.setGridVisible(false);
        static_cast<void>(other.render());
        other.canvas.setGridVisible(true);
        INFO(dx << ", " << dy);
        const auto shown = panned.render();
        const auto anew = other.render();
        int different = 0;
        for (int y = 0; y < kHeight; ++y) {
            for (int x = 0; x < kWidth; ++x) {
                const auto a = shown.pixelColor(x, y);
                const auto b = anew.pixelColor(x, y);
                const int most = std::max({std::abs(a.red() - b.red()), std::abs(a.green() - b.green()), std::abs(a.blue() - b.blue())});
                different += most > 16 ? 1 : 0; // antialiasing rounds a little otherwise
            }
        }
        CHECK(different == 0);
    }
}

TEST_CASE("After a change of objects or of the selection the drawing looks as if drawn anew", "[ui][render]") {
    Fixture f;
    std::vector<model::EntityId> ids;
    for (int i = 0; i < 40; ++i) {
        const geo::Vec2 p{8.0 * (i % 10), 12.0 * (i / 10)};
        ids.push_back(f.doc.addEntity(geo::Circle{p, 5.0}));
        ids.push_back(f.doc.addEntity(geo::Text{.position = p, .height = 4.0, .content = "Ag"}));
    }
    f.doc.addEntity(geo::Point{{30.0, 14.0}});
    TestCanvas kept{f.doc, f.undo};
    kept.canvas.zoomExtents();
    static_cast<void>(kept.render());
    const auto check = [&](const char* what) {
        INFO(what);
        const auto shown = kept.render();
        kept.canvas.setGridVisible(false);
        static_cast<void>(kept.render());
        kept.canvas.setGridVisible(true);
        CHECK(shown == kept.render());
    };
    const auto moved = [&](std::size_t at, geo::Vec2 by) {
        auto entity = *f.doc.findEntity(ids[at]);
        entity.geometry = model::translateGeometry(entity.geometry, by);
        f.doc.updateEntity(entity);
    };
    f.doc.addEntity(geo::LineSegment{{10.0, 10.0}, {20.0, 13.0}});
    check("added");
    moved(5, {3.0, 2.0});
    check("moved");
    kept.canvas.setSelection(std::array{ids[21], ids[24]});
    check("selected");
    kept.canvas.setSelection(std::array{ids[24], ids[7]});
    check("another selection");
    moved(24, {-4.0, 6.0});
    check("a selected one moved");
    f.doc.removeEntity(ids[7]);
    check("a selected one removed");
    kept.canvas.clearSelection();
    check("nothing selected");
    auto layer = f.doc.layers().front();
    layer.color = {250, 30, 30};
    f.doc.updateLayer(layer);
    f.doc.addEntity(geo::Circle{{50.0, 20.0}, 1.0});
    check("a layer changed too");
}

TEST_CASE("While the wheel turns a slow drawing is shown enlarged, then sharp", "[ui][render]") {
    Fixture f;
    TestCanvas quick{f.doc, f.undo};
    TestCanvas exact{f.doc, f.undo};
    quick.canvas.setAttribute(Qt::WA_DontShowOnScreen);
    quick.canvas.show();
    quick.canvas.resize(kWidth, kHeight);
    const bool slow = GENERATE(true, false);
    quick.canvas.setQuickZoomFrom(std::chrono::milliseconds{slow ? 0 : 1'000'000});
    for (auto* canvas : {&quick.canvas, &exact.canvas}) {
        canvas->zoomExtents();
    }
    static_cast<void>(quick.render());
    static_cast<void>(exact.render());
    for (auto* canvas : {&quick.canvas, &exact.canvas}) {
        const QPointF at{150.0, 120.0};
        QWheelEvent event{at, at, {}, {0, 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false};
        QCoreApplication::sendEvent(canvas, &event);
    }
    const auto sharp = exact.render();
    const auto soon = quick.render();
    CHECK((soon != sharp) == slow);
    // The middle of the circle is where it belongs already.
    const auto middle = [](const QImage& picture, const QPoint& at) { return picture.pixelColor(at); };
    const auto inside = quick.canvas.worldToScreen({44.0, 14.0}).toPoint();
    CHECK(middle(soon, inside) == middle(sharp, inside));

    QEventLoop wait;
    QTimer::singleShot(400, &wait, &QEventLoop::quit);
    wait.exec();
    CHECK(quick.render() == sharp);
}

TEST_CASE("Details smaller than a pixel are left out, and what they make up is still seen", "[ui][render]") {
    model::Document document;
    document.addEntity(geo::Polyline::makeRectangle({0, 0}, {1000, 750}));
    const auto inked = [&](const model::EntityGeometry& geometry) {
        pongocad::core::commands::UndoStack undo;
        const auto id = document.addEntity(geometry);
        TestCanvas with{document, undo};
        with.canvas.setGridVisible(false);
        with.canvas.zoomExtents();
        const auto shown = with.render();
        document.removeEntity(id);
        TestCanvas without{document, undo};
        without.canvas.setGridVisible(false);
        without.canvas.zoomExtents();
        const auto empty = without.render();
        int count = 0;
        for (int y = 0; y < shown.height(); ++y) {
            for (int x = 0; x < shown.width(); ++x) {
                count += shown.pixel(x, y) != empty.pixel(x, y) ? 1 : 0;
            }
        }
        return count;
    };

    SECTION("a line with a vertex at every step") {
        geo::Polyline line;
        for (int i = 0; i <= 8000; ++i) {
            line.vertices.push_back({{100.0 + i * 0.1, 300.0}});
        }
        const int dense = inked(line);
        line.vertices = {line.vertices.front(), line.vertices.back()};
        const int plain = inked(line);
        CHECK(plain > 250);
        CHECK(std::abs(dense - plain) <= 4);
    }
    SECTION("an arc after many close vertices keeps its shape") {
        geo::Polyline line;
        for (int i = 0; i < 20; ++i) {
            line.vertices.push_back({{200.0 + i * 0.01, 300.0}});
        }
        line.vertices.back().bulge = 1.0;
        line.vertices.push_back({{700.0, 300.0}});
        CHECK(inked(line) > 300); // half a circle, and not its chord
    }
    SECTION("a block of many small parts") {
        std::vector<model::Entity> parts;
        for (int i = 0; i < 40; ++i) {
            for (int k = 0; k < 40; ++k) {
                model::Entity part;
                part.id = model::EntityId{static_cast<std::uint64_t>(i * 40 + k + 1)};
                part.geometry = geo::Circle{{i * 1.0, k * 1.0}, 0.5};
                parts.push_back(part);
            }
        }
        model::Insert insert;
        insert.block = model::makeBlock("dots", {0, 0}, parts);
        insert.position = {400, 300};
        CHECK(inked(insert) > 100); // a square of about 14 pixels
        insert.scaleX = insert.scaleY = 0.01;
        insert.scaleX = insert.scaleY = 0.05;
        CHECK(inked(insert) >= 1);

        model::Entity whole;
        whole.geometry = insert;
        const geo::BoundingBox everything{{0, 0}, {1000, 750}};
        model::CoarseBlocks coarse;
        CHECK(model::clippedPartsNear(whole, everything).entities.size() == 1600);
        CHECK(model::clippedPartsNear(whole, everything, 3.0, coarse).entities.size() <= 9);
    }
}

TEST_CASE("Many selected objects have no grips", "[ui][render]") {
    Fixture f;
    for (int i = 0; i < 98; ++i) {
        f.doc.addEntity(geo::LineSegment{{-20.0, -10.0}, {-15.0, -10.0}});
    }
    TestCanvas shown{f.doc, f.undo};
    shown.canvas.zoomExtents();
    shown.canvas.selectAll(); // 100 of them
    const auto hasGrip = [&] {
        const auto picture = shown.render();
        const auto at = shown.canvas.worldToScreen({40.0, 20.0}).toPoint(); // the middle of the circle
        return picture.pixelColor(at + QPoint{1, 1}) == QColor{0x35, 0x74, 0xf0}; // the ordinary look of a grip
    };
    CHECK(hasGrip());
    f.doc.addEntity(geo::LineSegment{{-20.0, -12.0}, {-15.0, -12.0}});
    shown.canvas.selectAll();
    CHECK_FALSE(hasGrip());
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
    canvas.canvas.startDrawTool(pongocad::ui::ActiveDrawTool::Line);
    REQUIRE_FALSE(canvas.canvas.selectedEntityIds().empty());

    Fixture second;
    canvas.canvas.setDocumentAndUndoStack(&second.doc, &second.undo);

    CHECK(canvas.canvas.selectedEntityIds().empty());
    CHECK(canvas.canvas.activeDrawTool() == pongocad::ui::ActiveDrawTool::None);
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
    t.canvas.startDrawTool(pongocad::tools::ToolKind::Line);
    CHECK(t.canvas.trackingPoints().empty());
    t.canvas.cancelActiveTool();
}

TEST_CASE("Text typed on the canvas keeps case, spaces and Polish letters", "[ui][text]") {
    model::Document doc;
    pongocad::core::commands::UndoStack undo;
    TestCanvas test{doc, undo};
    auto& canvas = test.canvas;
    const auto press = [&](int key, const QString& text, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        QKeyEvent event{QEvent::KeyPress, key, mods, text};
        return canvas.handleDynamicKeyPress(&event);
    };

    canvas.startDrawTool(pongocad::tools::ToolKind::TextSingle);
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

    CHECK(canvas.activeDrawTool() == pongocad::tools::ToolKind::None);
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
        pongocad::core::commands::UndoStack undo;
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
    pongocad::core::commands::UndoStack undo;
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
    using pongocad::tools::ToolKind;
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
    pongocad::core::commands::UndoStack undo;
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
    t.canvas.startDrawTool(pongocad::tools::ToolKind::Line);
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
    pongocad::core::commands::UndoStack undo;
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
    pongocad::core::commands::UndoStack undo;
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
