// Canvas rendering benchmarks (PLAN.md target: 50k entities).
// Not registered with CTest; run manually from a Release build:
//   microcad_ui_benchmarks "[!benchmark]" --benchmark-samples 20

#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/ui/CanvasWidget.hpp>

#include <QApplication>
#include <QImage>
#include <QResizeEvent>
#include <QWheelEvent>

#include <cstddef>
#include <random>

namespace {

using namespace microcad;

constexpr std::size_t kEntityCount = 50'000;
constexpr double kWorldSize = 5'000.0;
constexpr int kWidth = 1600;
constexpr int kHeight = 900;

core::model::EntityGeometry randomGeometry(std::mt19937_64& rng) {
    namespace geo = core::geometry;
    std::uniform_real_distribution<double> pos{0.0, kWorldSize};
    std::uniform_real_distribution<double> size{1.0, 40.0};
    std::uniform_real_distribution<double> deg{0.0, 360.0};
    std::uniform_int_distribution<int> kind{0, 9};

    const geo::Vec2 p{pos(rng), pos(rng)};
    const int k = kind(rng);
    if (k < 4) {
        return geo::LineSegment{p, p + geo::Vec2{size(rng), size(rng)}};
    }
    if (k < 7) {
        return geo::Circle{p, size(rng)};
    }
    if (k < 9) {
        const double start = deg(rng);
        return geo::Arc{p, size(rng), geo::Angle::fromDegrees(start), geo::Angle::fromDegrees(start + 90.0)};
    }
    return geo::Polyline::makeRectangle(p, p + geo::Vec2{size(rng), size(rng)});
}

/// A canvas showing 50k random entities, rendered off-screen.
struct Scene {
    core::model::Document doc;
    core::commands::UndoStack undo;
    ui::CanvasWidget canvas;
    QImage frame{kWidth, kHeight, QImage::Format_ARGB32_Premultiplied};

    Scene() {
        std::mt19937_64 rng{42};
        for (std::size_t i = 0; i < kEntityCount; ++i) {
            doc.addEntity(randomGeometry(rng));
        }
        canvas.setDocumentAndUndoStack(&doc, &undo);
        canvas.resize(kWidth, kHeight);
        QResizeEvent resize{QSize{kWidth, kHeight}, QSize{}};
        QCoreApplication::sendEvent(&canvas, &resize);
        canvas.zoomExtents();
        render(); // warm up
    }

    void render() {
        canvas.render(&frame);
    }

    /// Mouse-wheel zoom at the screen centre; positive notches zoom in.
    void zoom(int notches) {
        const QPointF centre{kWidth * 0.5, kHeight * 0.5};
        for (int i = 0; i < std::abs(notches); ++i) {
            QWheelEvent wheel{
                centre, centre, QPoint{}, QPoint{0, notches > 0 ? 120 : -120},
                Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false
            };
            QCoreApplication::sendEvent(&canvas, &wheel);
        }
    }
};

} // namespace

TEST_CASE("Canvas rendering with 50k entities", "[!benchmark][render]") {
    Scene scene;

    BENCHMARK("frame, whole drawing, view unchanged (mouse move)") {
        scene.render();
    };

    int direction = 1;
    BENCHMARK("frame, whole drawing, while panning") {
        scene.canvas.panByScreenDelta(direction, 0.0);
        direction = -direction;
        scene.render();
    };

    scene.zoom(12);
    BENCHMARK("frame, zoomed in, view unchanged") {
        scene.render();
    };
    BENCHMARK("frame, zoomed in, while panning") {
        scene.canvas.panByScreenDelta(direction, 0.0);
        direction = -direction;
        scene.render();
    };

    scene.canvas.zoomExtents();
    scene.canvas.selectAll();
    BENCHMARK("frame, whole drawing, everything selected") {
        scene.render();
    };
}

TEST_CASE("Canvas rendering of an empty drawing", "[!benchmark][render]") {
    core::model::Document doc;
    core::commands::UndoStack undo;
    ui::CanvasWidget canvas;
    canvas.setDocumentAndUndoStack(&doc, &undo);
    canvas.resize(kWidth, kHeight);
    QResizeEvent resize{QSize{kWidth, kHeight}, QSize{}};
    QCoreApplication::sendEvent(&canvas, &resize);
    QImage frame{kWidth, kHeight, QImage::Format_ARGB32_Premultiplied};

    BENCHMARK("frame, empty drawing (grid and overlays only)") {
        canvas.render(&frame);
    };
    canvas.setGridVisible(false);
    BENCHMARK("frame, empty drawing, grid off") {
        canvas.render(&frame);
    };
}

int main(int argc, char* argv[]) {
    QApplication app{argc, argv};
    QApplication::setOrganizationName(QStringLiteral("MicroCAD-tests")); // not the settings of the user
    return Catch::Session().run(argc, argv);
}
