// Hiding objects and selecting those that touch, on the canvas.

#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QTemporaryDir>

#include <vector>

using namespace pongocad;
using namespace pongocad::ui;
namespace geo = core::geometry;
namespace model = core::model;

namespace {

struct Opened {
    QTemporaryDir folder;
    QString path = folder.filePath(QStringLiteral("sight.pongo"));
    MainWindow window;
    CanvasWidget* canvas{nullptr};
    std::vector<model::EntityId> ids;

    Opened() {
        model::Document doc;
        ids.push_back(doc.addEntity(geo::LineSegment{{0, 0}, {100, 0}}));
        ids.push_back(doc.addEntity(geo::LineSegment{{100, 0}, {100, 100}}));
        ids.push_back(doc.addEntity(geo::Circle{{300, 0}, 20.0}));
        REQUIRE(io::native::saveFile(doc, toPath(path)));
        REQUIRE(window.openDrawingFile(path));
        canvas = window.findChild<CanvasWidget*>();
        canvas->resize(800, 600);
        static_cast<void>(canvas->grab()); // a window that is not shown learns its size only now
        canvas->zoomExtents();
    }

    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QCoreApplication::processEvents();
    }
};

} // namespace

TEST_CASE("Hidden objects are neither seen nor selected, but are saved", "[ui][sight]") {
    Opened own;
    const auto all = own.canvas->grab().toImage();
    own.canvas->setSelection(std::span{&own.ids[2], 1});
    own.run("_HIDEOBJECTS");
    CHECK(own.canvas->selectedEntityIds().empty());
    CHECK(own.canvas->grab().toImage() != all);
    own.run("_SELECTALL");
    CHECK(own.canvas->selectedEntityIds().size() == 2);
    own.canvas->clearSelection();

    own.run("_QSAVE");
    const auto saved = io::native::loadFile(toPath(own.path));
    REQUIRE(saved);
    CHECK(saved->entityCount() == 3);

    own.run("_UNISOLATEOBJECTS");
    CHECK(own.canvas->grab().toImage() == all);
}

TEST_CASE("FS leaves what it found selected", "[ui][touching]") {
    Opened own;
    own.canvas->setSelection(std::span{&own.ids[0], 1});
    own.run("_FS");
    CHECK(own.canvas->selectedEntityIds().size() == 2);
    CHECK_FALSE(own.canvas->isEntitySelected(own.ids[2]));
}
