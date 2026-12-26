// The Draw menu.

#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/Plot.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QImage>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QTemporaryDir>


using namespace pongocad::ui;

TEST_CASE("Nothing in the Draw menu is greyed out", "[ui][draw][menu]") {
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("draw.pongo"));
    REQUIRE(pongocad::io::native::saveFile({}, toPath(path)));
    MainWindow window;
    REQUIRE(window.openDrawingFile(path));
    const auto check = [](const QMenu* menu, const auto& self) -> void {
        for (const auto* action : menu->actions()) {
            INFO(action->text().toStdString());
            CHECK((action->isSeparator() || action->isEnabled()));
            if (action->menu() != nullptr) {
                self(action->menu(), self);
            }
        }
    };
    check(window.findChild<QMenuBar*>()->actions()[6]->menu(), check);
}


TEST_CASE("A wipeout prints as empty paper without a frame", "[ui][draw][plot]") {
    namespace geo = pongocad::core::geometry;
    pongocad::core::model::Document doc;
    geo::Hatch ground;
    ground.loops = {geo::Polyline::makeRectangle({0, 0}, {100, 100})};
    geo::Hatch cover;
    cover.cover = true;
    cover.loops = {geo::Polyline::makeRectangle({40, 40}, {80, 80})};
    doc.addEntity(cover);
    doc.addEntity(ground); // later, but hatches go under
    pongocad::core::model::Layout sheet;
    sheet.width = sheet.height = 100.0;
    QImage out{100, 100, QImage::Format_RGB32};
    out.fill(Qt::white);
    QPainter painter{&out};
    paintPage(painter, doc, modelPage(doc, sheet, 1.0), 1.0);
    painter.end();
    CHECK(out.pixelColor(20, 50) == QColor{Qt::black});
    CHECK(out.pixelColor(60, 40) == QColor{Qt::white});
    int white = 0;
    int other = 0; // e.g. a frame
    for (int x = 25; x < 75; ++x) {
        ++(out.pixelColor(x, 40) == QColor{Qt::white} ? white : other);
        other -= out.pixelColor(x, 40) == QColor{Qt::black} ? 1 : 0;
    }
    CHECK(white >= 14);
    CHECK(other <= 2); // the smoothed edges
}
