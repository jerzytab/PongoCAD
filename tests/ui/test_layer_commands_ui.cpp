// The layer commands in the main window, with real clicks.

#include <microcad/io/native/NativeSerializer.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QMouseEvent>
#include <QSettings>
#include <QTemporaryDir>

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
namespace native = microcad::io::native;

namespace {

/// Circles on the layers "0", "A" and "B" (locked) at x = 0, 100 and 200.
struct Session {
    QTemporaryDir folder;
    std::filesystem::path path;
    microcad::ui::MainWindow window;
    microcad::ui::CanvasWidget* canvas{nullptr};

    Session() {
        QSettings{}.remove(QStringLiteral("files/recent"));
        path = std::filesystem::path{folder.path().toStdU16String()} / "warstwy.mcad";
        model::Document doc;
        const auto zero = doc.layers().front();
        doc.setLayers({zero}, zero.id);
        const auto a = doc.addLayer("A", {255, 0, 0});
        const auto b = doc.addLayer("B", {0, 255, 0});
        double x = 0.0;
        for (const auto layer : {zero.id, a, b}) {
            doc.addEntity(geo::Circle{{x, 0}, 20}, layer);
            x += 100.0;
        }
        auto locked = *doc.findLayer(b);
        locked.locked = true;
        doc.updateLayer(locked);
        doc.setActiveLayerId(zero.id);
        REQUIRE(native::saveFile(doc, path));
        REQUIRE(window.openDrawingFile(QString::fromStdU16String(path.u16string())));
        canvas = window.findChild<microcad::ui::CanvasWidget*>();
        REQUIRE(canvas != nullptr);
        canvas->resize(600, 400);
        canvas->zoomExtents();
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(
            &window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command))
        );
    }
    void click(const geo::Vec2& world) {
        const QPointF at = canvas->worldToScreen(world);
        for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event{type, at, at, Qt::LeftButton,
                              type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier};
            QApplication::sendEvent(canvas, &event);
        }
    }
    /// The current layer, then the visible ones, '#' after a locked one.
    [[nodiscard]] std::string state() {
        run("ZAPISZ");
        const auto doc = native::loadFile(path);
        REQUIRE(doc);
        std::string out = doc->findLayer(doc->activeLayerId())->name + ":";
        for (const auto& layer : doc->layers()) {
            out += layer.visible && !layer.frozen ? layer.name + (layer.locked ? "#" : "") : "";
        }
        return out;
    }
};

} // namespace

TEST_CASE("Layer commands work with clicks and go back one by one", "[ui][layers]") {
    Session s;
    REQUIRE(s.state() == "0:0AB#");
    s.run("LAYULK");
    s.click({220, 0}); // on a locked layer
    CHECK(s.state() == "0:0AB");
    s.run("LAYMCUR");
    s.click({120, 0});
    CHECK(s.state() == "A:0AB");
    s.click({220, 0});
    REQUIRE(s.canvas->selectedEntityIds().size() == 1);
    s.run("LAYISO");
    CHECK(s.state() == "B:B");

    s.run("WARSTWAPOPRZ");
    CHECK(s.state() == "A:0AB");
    s.run("WARSTWAPOPRZ");
    CHECK(s.state() == "0:0AB");
    s.run("COFNIJ"); // the going back is a step like any other
    CHECK(s.state() == "A:0AB");
}

TEST_CASE("The layer menu has its commands", "[ui][layers]") {
    const microcad::ui::MainWindow window;
    for (const char* name : {"WARSTWABIEŻ", "WARSTWAPOPRZ", "WYŁĄCZWARSTWĘ", "WŁĄCZWSZYSTKIE", "ZAMROŹWARSTWĘ",
                             "ROZMROŹWSZYSTKIE", "ZABLOKUJWARSTWĘ", "ODBLOKUJWARSTWĘ", "IZOLUJWARSTWĘ",
                             "ODIZOLUJWARSTWĘ", "ZMIEŃNAWARSTWĘBIEŻ", "DOPASUJWARSTWĘ"}) {
        CAPTURE(name);
        bool found = false;
        for (const auto* action : window.findChildren<QAction*>()) {
            found = found || (action->property("mcadCommand").toString() == QString::fromUtf8(name) && action->isEnabled());
        }
        CHECK(found);
    }
}
