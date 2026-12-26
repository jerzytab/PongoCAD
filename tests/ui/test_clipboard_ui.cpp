#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QClipboard>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QResizeEvent>
#include <QString>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
using pongocad::tools::ToolKind;
using Mode = pongocad::ui::CanvasWidget::PasteMode;

namespace {

struct Drawing {
    model::Document doc;
    pongocad::core::commands::UndoStack undo;
    pongocad::ui::CanvasWidget canvas;

    Drawing() {
        canvas.setDocumentAndUndoStack(&doc, &undo);
        canvas.resize(400, 300);
        QResizeEvent resize{QSize{400, 300}, QSize{}};
        QCoreApplication::sendEvent(&canvas, &resize);
    }
    void type(const QString& text) {
        for (const QChar c : text) {
            QKeyEvent press{QEvent::KeyPress, 0, Qt::NoModifier, QString{c}};
            QCoreApplication::sendEvent(&canvas, &press);
        }
        QKeyEvent enter{QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier};
        QCoreApplication::sendEvent(&canvas, &enter);
    }
};

} // namespace

TEST_CASE("Objects go through the clipboard to another drawing", "[ui][clipboard]") {
    Drawing from;
    const auto layer = from.doc.addLayer("Ściany", model::ColorRgb{200, 10, 10});
    from.doc.addEntity(geo::LineSegment{{10.1, 20.2}, {30, 40}}, layer);
    from.canvas.selectAll();
    from.canvas.startDrawTool(ToolKind::CopyClip);
    CHECK(from.canvas.activeDrawTool() == ToolKind::None);

    Drawing to;
    to.canvas.pasteFromClipboard(Mode::AtPoint);
    REQUIRE(to.canvas.activeDrawTool() == ToolKind::Paste);
    REQUIRE(to.canvas.submitToolInput(QStringLiteral("0,0")));
    REQUIRE(to.doc.entityCount() == 1);
    const auto& pasted = to.doc.entities().front();
    CHECK(geo::areClose(std::get<geo::LineSegment>(pasted.geometry).start, {0, 0}));
    CHECK(to.doc.findLayer(pasted.layerId)->name == "Ściany");

    to.canvas.pasteFromClipboard(Mode::InPlace);
    CHECK(to.canvas.activeDrawTool() == ToolKind::None);
    REQUIRE(to.doc.entityCount() == 2);
    CHECK(geo::areClose(std::get<geo::LineSegment>(to.doc.entities()[1].geometry).start, {10.1, 20.2}));

    for (int i = 0; i < 2; ++i) {
        to.canvas.pasteFromClipboard(Mode::AsBlock);
        REQUIRE(to.canvas.submitToolInput(QStringLiteral("5,5")));
    }
    CHECK(to.doc.blocks().size() == 2); // each paste is a block of its own
}

TEST_CASE("Foreign clipboard content is not pasted as objects", "[ui][clipboard]") {
    QGuiApplication::clipboard()->setText(QStringLiteral("zwykły\r\ntekst"));
    Drawing drawing;
    drawing.canvas.pasteFromClipboard(Mode::AtPoint);
    drawing.canvas.pasteFromClipboard(Mode::AsBlock);
    drawing.canvas.pasteFromClipboard(Mode::InPlace);
    CHECK(drawing.canvas.activeDrawTool() == ToolKind::None);
    CHECK(drawing.doc.entityCount() == 0);

    // A text being typed takes it.
    drawing.canvas.startDrawTool(ToolKind::TextSingle);
    REQUIRE(drawing.canvas.submitToolInput(QStringLiteral("0,0")));
    for (int i = 0; i < 3 && !drawing.canvas.isTypingText(); ++i) {
        drawing.canvas.finishActiveTool();
    }
    REQUIRE(drawing.canvas.isTypingText());
    drawing.canvas.pasteFromClipboard(Mode::AtPoint);
    drawing.type(QStringLiteral("!"));
    REQUIRE(drawing.doc.entityCount() == 1);
    CHECK(std::get<geo::Text>(drawing.doc.entities().front().geometry).content == "zwykły tekst!");
}

TEST_CASE("An array can be typed on the canvas", "[ui][clipboard]") {
    Drawing drawing;
    drawing.doc.addEntity(geo::LineSegment{{0, 0}, {4, 2}});
    drawing.canvas.selectAll();
    drawing.canvas.startDrawTool(ToolKind::Array);
    for (const char* line : {"P", "3", "2", "10", "-5"}) {
        drawing.type(QString::fromUtf8(line));
    }
    REQUIRE(drawing.doc.entityCount() == 6);
    CHECK(geo::areClose(std::get<geo::LineSegment>(drawing.doc.entities()[5].geometry).start, {20, -5}));
}

TEST_CASE("The new commands work from the menus", "[ui][clipboard]") {
    const pongocad::ui::MainWindow window;
    for (const char* name : {"ROZCIĄGNIJ", "UZGODNIJ", "SZYK", "WYTNIJ", "KOPIUJSCHOWEK", "KOPIUJBAZ", "WKLEJ",
                             "WKLEJBLOK", "WKLEJORYG"}) {
        INFO(name);
        CHECK(window.isCommandAvailable(QString::fromUtf8(name)));
    }
}

TEST_CASE("Objects pasted in place come in the units of the drawing", "[ui][clipboard][units]") {
    Drawing metres;
    metres.doc.setUnits({.insertUnit = 6});
    metres.doc.addEntity(geo::LineSegment{{1, 2}, {3, 4}});
    metres.canvas.selectAll();
    metres.canvas.startDrawTool(ToolKind::CopyClip);
    Drawing millimetres;
    millimetres.canvas.pasteFromClipboard(Mode::InPlace);
    REQUIRE(millimetres.doc.entityCount() == 1);
    const auto& line = std::get<geo::LineSegment>(millimetres.doc.entities()[0].geometry);
    CHECK(geo::areClose(line.start, {1000, 2000}, 1e-6));
    CHECK(geo::areClose(line.end, {3000, 4000}, 1e-6));
}
