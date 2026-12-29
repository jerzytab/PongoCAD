// The windows of multilines and how they are painted.

#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/MultilineEditDialog.hpp>
#include <pongocad/ui/MultilineStyleDialog.hpp>
#include <pongocad/ui/Plot.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QImage>
#include <QPainter>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>

using namespace pongocad;
using namespace pongocad::ui;
namespace geo = core::geometry;
namespace model = core::model;

namespace {

model::Multiline wall(model::MultilineStyle style = {}) {
    model::Multiline out;
    out.points = {{50, 100}, {250, 100}};
    out.scale = 40.0;
    out.align = model::MultilineAlign::Zero;
    out.style = std::move(style);
    return out;
}

} // namespace

TEST_CASE("The window of multiline styles changes a style", "[ui][multiline]") {
    model::Document doc;
    MultilineStyleDialog dialog{doc};
    REQUIRE(dialog.addStyle(QStringLiteral("Wall")));
    auto* add = dialog.findChild<QPushButton*>(QStringLiteral("multilineAddElement"));
    auto* remove = dialog.findChild<QPushButton*>(QStringLiteral("multilineRemoveElement"));
    auto* elements = dialog.findChild<QTableWidget*>(QStringLiteral("multilineElements"));
    add->click();
    CHECK(elements->rowCount() == 3);
    dialog.findChild<QDoubleSpinBox*>(QStringLiteral("multilineOffset2"))->setValue(0.25);
    dialog.findChild<QCheckBox*>(QStringLiteral("multilineStartLine"))->setChecked(true);
    dialog.findChild<QDoubleSpinBox*>(QStringLiteral("multilineEndAngle"))->setValue(45.0);
    dialog.findChild<QCheckBox*>(QStringLiteral("multilineJoints"))->setChecked(true);
    elements->selectRow(0);
    remove->click();

    const auto& styles = dialog.styles();
    REQUIRE(styles.styles.size() == 2);
    const auto& style = styles.styles[styles.current];
    CHECK(style.name == "Wall");
    REQUIRE(style.elements.size() == 2);
    CHECK(style.elements[1].offset == 0.25);
    CHECK(style.start.line);
    CHECK(style.end.angle == 45.0);
    CHECK(style.joints);
    CHECK(styles.styles.front() == model::MultilineStyle{});
    remove->click();
    CHECK_FALSE(remove->isEnabled()); // one line has to stay
}

TEST_CASE("MLEDIT is chosen from pictures and cuts a gap", "[ui][multiline]") {
    model::Document doc;
    doc.addEntity(wall());
    QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("walls.pongo"));
    REQUIRE(io::native::saveFile(doc, toPath(path)));
    MainWindow window;
    REQUIRE(window.openDrawingFile(path));
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QCoreApplication::processEvents();
    };
    bool asked = false;
    QTimer::singleShot(0, qApp, [&asked] {
        auto* dialog = qobject_cast<MultilineEditDialog*>(QApplication::activeModalWidget());
        asked = dialog != nullptr;
        if (dialog != nullptr) {
            CHECK(dialog->findChildren<QToolButton*>().size() == 12);
            dialog->findChild<QToolButton*>(QStringLiteral("multilineEdit7"))->click(); // all the lines
        }
    });
    run("_MLEDIT");
    REQUIRE(asked);
    auto& canvas = *window.findChild<CanvasWidget*>();
    CHECK(canvas.submitToolInput(QStringLiteral("100,120")));
    CHECK(canvas.submitToolInput(QStringLiteral("150,120")));
    run("_QSAVE");
    const auto saved = io::native::loadFile(toPath(path));
    REQUIRE(saved);
    const auto* line = std::get_if<model::Multiline>(&saved->entities().front().geometry);
    REQUIRE(line != nullptr);
    CHECK(line->pieces().lines.size() == 4);
}

TEST_CASE("A multiline is printed with its fill and the colors of its lines", "[ui][multiline][plot]") {
    model::Document doc;
    model::MultilineStyle style;
    style.fill = model::ColorRgb{0, 200, 0};
    style.elements[0].color = {255, 0, 0};
    doc.setMultilineStyles({{style}, 0});
    auto layout = doc.makeLayout();
    layout.monochrome = false;
    doc.setLayouts({layout});
    doc.setCurrentSpace(doc.layouts().front().id);
    auto line = wall(style);
    line.points = {{50, 100}, {150, 100}, {250, 150}};
    doc.addEntity(line);

    QImage image{static_cast<int>(layout.width) * 4, static_cast<int>(layout.height) * 4, QImage::Format_RGB32};
    image.fill(Qt::white);
    {
        QPainter painter{&image};
        paintPage(painter, doc, PlotPage{doc.layouts().front(), std::nullopt}, 4.0);
    }
    const auto at = [&](double x, double y) { return image.pixelColor(static_cast<int>(x * 4), static_cast<int>((layout.height - y) * 4)); };
    CHECK(at(100, 100) == QColor{0, 200, 0});
    CHECK(at(150, 100) == QColor{0, 200, 0}); // no seam at the vertex
    CHECK(at(100, 140) == QColor{Qt::white});
    bool red = false;
    for (int dy = -3; dy <= 3; ++dy) {
        red = red || image.pixelColor(400, static_cast<int>((layout.height - 120) * 4) + dy).red() > 200;
    }
    CHECK(red);
}
