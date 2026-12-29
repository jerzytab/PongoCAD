#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/PageSetupDialog.hpp>
#include <pongocad/ui/Plot.hpp>
#include <pongocad/ui/PlotDialog.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QTimer>
#include <QTableWidget>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFrame>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QTemporaryDir>
#include <QToolButton>
#include <QWheelEvent>

#include <algorithm>
#include <cstdlib>
#include <span>
#include <variant>
#include <vector>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace commands = pongocad::core::commands;
using namespace pongocad::ui;

namespace {

/// A 1000 x 500 rectangle with a red cross line, seen on an A4 sheet at 1:5.
struct Sheet {
    model::Document doc;
    commands::UndoStack undo;
    CanvasWidget canvas;
    model::SpaceId space;

    Sheet() {
        doc.addEntity(geo::Polyline::makeRectangle({0.0, 0.0}, {1000.0, 500.0}));
        doc.addEntity(geo::LineSegment{{0.0, 250.0}, {1000.0, 250.0}}, std::nullopt, model::ColorRgb{255, 0, 0});
        const auto layout = doc.makeLayout();
        space = layout.id;
        undo.executeAndPush(commands::addLayout(doc, layout), doc);
        canvas.setDocumentAndUndoStack(&doc, &undo);
        canvas.resize(800, 600);
        QResizeEvent resize{QSize{800, 600}, QSize{}};
        QCoreApplication::sendEvent(&canvas, &resize);
        canvas.showSpace(space);
    }
    [[nodiscard]] const model::SheetView& view() const {
        return std::get<model::SheetView>(doc.entities().back().geometry);
    }
    QColor pixelAt(const geo::Vec2& onSheet) {
        QImage image{800, 600, QImage::Format_ARGB32_Premultiplied};
        canvas.render(&image);
        return image.pixelColor(canvas.worldToScreen(onSheet).toPoint());
    }
    void press(const geo::Vec2& onSheet, QEvent::Type type = QEvent::MouseButtonPress) {
        const QPointF at = canvas.worldToScreen(onSheet);
        QMouseEvent event{type, at, at, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
        QCoreApplication::sendEvent(&canvas, &event);
    }
    void wheel(const geo::Vec2& onSheet, int delta) {
        const QPointF at = canvas.worldToScreen(onSheet);
        QWheelEvent event{at, at, {}, {0, delta}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false};
        QCoreApplication::sendEvent(&canvas, &event);
    }
    void escape() {
        QKeyEvent key{QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier};
        QCoreApplication::sendEvent(&canvas, &key);
    }
};

/// Also a thin line blended with the paper.
bool isRed(const QColor& c) { return c.red() > 200 && c.red() > c.green() + 60 && c.red() > c.blue() + 60; }

QImage printed(const model::Document& doc, const PlotPage& page, double pixelsPerMm) {
    QImage image{
        qRound(page.layout.width * pixelsPerMm), qRound(page.layout.height * pixelsPerMm), QImage::Format_ARGB32_Premultiplied
    };
    image.fill(Qt::white);
    QPainter painter{&image};
    paintPage(painter, doc, page, pixelsPerMm);
    return image;
}

} // namespace

TEST_CASE("A layout shows the sheet with the model in its view", "[ui][layout]") {
    Sheet s;
    CHECK(s.canvas.isPaperSpace());
    CHECK(s.pixelAt({3.0, 3.0}) == QColor{Qt::white}); // paper
    CHECK(s.pixelAt({-10.0, 100.0}) != QColor{Qt::white}); // the table under it
    CHECK(isRed(s.pixelAt(s.view().toSheet({300.0, 250.0}))));
    CHECK(s.canvas.selectedEntityIds().empty());
    s.canvas.selectAll();
    CHECK(s.canvas.selectedEntityIds().size() == 1); // only what lies on the sheet

    s.canvas.showSpace(model::SpaceId::model());
    CHECK_FALSE(s.canvas.isPaperSpace());
    CHECK(s.canvas.selectedEntityIds().empty());
    CHECK(s.doc.currentSpace().isModel());
}

TEST_CASE("A sheet drawn in parts looks as if drawn anew", "[ui][layout][render]") {
    Sheet s;
    auto second = s.view();
    s.doc.setCurrentSpace(model::SpaceId::model());
    for (int i = 0; i < 40; ++i) {
        const geo::Vec2 p{100.0 * (i % 10), 120.0 * (i / 10)};
        s.doc.addEntity(geo::Circle{p, 55.0});
    }
    s.doc.setCurrentSpace(s.space);
    second.resize(60.0, 45.0);
    second.center = {250.0, 170.0};
    const auto small = s.doc.addEntity(second);
    const auto thick = s.doc.addEntity(
        geo::LineSegment{{20.0, 30.0}, {70.0, 40.0}}, std::nullopt, std::nullopt, std::nullopt, model::Lineweight{211}
    );
    const auto drawn = [&] {
        QImage image{800, 600, QImage::Format_ARGB32_Premultiplied};
        s.canvas.render(&image);
        return image;
    };
    static_cast<void>(drawn());
    const auto check = [&](const char* what) {
        INFO(what);
        const auto shown = drawn();
        s.canvas.walkLayers(std::nullopt); // forgets the picture
        const auto anew = drawn();
        int different = 0;
        for (int y = 0; y < 600; ++y) {
            for (int x = 0; x < 800; ++x) {
                const auto a = shown.pixelColor(x, y);
                const auto b = anew.pixelColor(x, y);
                const int most = std::max({std::abs(a.red() - b.red()), std::abs(a.green() - b.green()), std::abs(a.blue() - b.blue())});
                different += most > 16 ? 1 : 0;
            }
        }
        CHECK(different == 0);
    };
    s.canvas.panByScreenDelta(40.0, 0.0);
    check("panned across");
    s.canvas.panByScreenDelta(-90.0, 35.0);
    check("panned both ways");
    s.doc.addEntity(geo::LineSegment{{30.0, 60.0}, {60.0, 65.0}});
    check("a line on the sheet");
    s.doc.removeEntity(thick);
    check("a thick line gone");
    s.canvas.setSelection(std::span{&small, 1});
    check("a view selected");
    REQUIRE(s.canvas.enterSheetView(small));
    check("in the view");
    s.canvas.panByScreenDelta(7.0, 4.0);
    check("the model moved in the view");
    s.escape();
    check("out of the view");
    s.canvas.clearSelection();
    s.doc.setCurrentSpace(model::SpaceId::model());
    s.doc.addEntity(geo::Circle{{300.0, 200.0}, 90.0});
    s.doc.setCurrentSpace(s.space);
    s.canvas.update();
    check("the model changed");
}

TEST_CASE("Each space keeps its own zoom", "[ui][layout]") {
    Sheet s;
    s.wheel({50.0, 50.0}, 120);
    const auto corner = s.canvas.screenToWorld({0.0, 0.0});
    s.canvas.showSpace(model::SpaceId::model());
    CHECK_FALSE(geo::areClose(s.canvas.screenToWorld({0.0, 0.0}), corner));
    s.canvas.showSpace(s.space);
    CHECK(geo::areClose(s.canvas.screenToWorld({0.0, 0.0}), corner));
}

TEST_CASE("Double click in a view lets the wheel change its scale in one undo step", "[ui][layout]") {
    Sheet s;
    const auto before = s.view();
    const geo::Vec2 cursor{100.0, 90.0};
    const auto corner = s.canvas.screenToWorld({0.0, 0.0});
    s.press(cursor);
    s.press(cursor, QEvent::MouseButtonDblClick);
    REQUIRE(s.canvas.isInSheetView());
    s.wheel(cursor, 120);
    s.wheel(cursor, 120);
    s.canvas.panByScreenDelta(0.0, 0.0);
    CHECK(geo::isClose(s.view().scale, before.scale)); // not yet in the drawing
    s.escape();
    CHECK_FALSE(s.canvas.isInSheetView());
    CHECK(geo::isClose(s.view().scale, before.scale * 1.18 * 1.18));
    CHECK(geo::areClose(s.view().toModel(cursor), before.toModel(cursor), 1e-6)); // zoomed at the cursor
    CHECK(geo::areClose(s.canvas.screenToWorld({0.0, 0.0}), corner));             // the sheet did not move

    s.undo.undo(s.doc);
    CHECK(geo::isClose(s.view().scale, before.scale));

    s.press(cursor, QEvent::MouseButtonDblClick);
    s.press({-20.0, -5.0}); // outside: leaves, changes nothing
    CHECK_FALSE(s.canvas.isInSheetView());
    CHECK(geo::isClose(s.view().scale, before.scale));
    CHECK_FALSE(s.undo.undoDescription() == std::string_view{"Widok w rzutni"});
}

TEST_CASE("Undoing the layout returns to the model", "[ui][layout]") {
    Sheet s;
    s.press({100.0, 90.0}, QEvent::MouseButtonDblClick);
    REQUIRE(s.canvas.isInSheetView());
    s.undo.undo(s.doc);
    s.canvas.syncWithDocument();
    CHECK_FALSE(s.canvas.isPaperSpace());
    CHECK_FALSE(s.canvas.isInSheetView());
}

TEST_CASE("Printing keeps the scale, turns white black and leaves out the frame", "[ui][layout][plot]") {
    Sheet s;
    const auto& layout = s.doc.layouts().front();
    constexpr double kPixelsPerMm = 10.0;
    const auto image = printed(s.doc, {layout, std::nullopt}, kPixelsPerMm);
    const auto pixel = [&](const geo::Vec2& onSheet) {
        return image.pixelColor(
            static_cast<int>(onSheet.x * kPixelsPerMm), static_cast<int>((layout.height - onSheet.y) * kPixelsPerMm)
        );
    };
    CHECK(pixel(s.view().toSheet({0.0, 100.0})).lightness() < 60); // the white rectangle
    CHECK(isRed(pixel(s.view().toSheet({300.0, 250.0}))));
    const auto frame = s.view().boundingBox();
    CHECK(pixel({frame.min.x, frame.center().y + 3.0}) == QColor{Qt::white});

    auto black = layout;
    black.monochrome = true;
    const auto mono = printed(s.doc, {black, std::nullopt}, kPixelsPerMm);
    const auto at = s.view().toSheet({300.0, 250.0});
    CHECK(mono.pixelColor(static_cast<int>(at.x * 10.0), static_cast<int>((layout.height - at.y) * 10.0)).lightness() < 60);
}

TEST_CASE("The model prints without a layout, fitted or at a scale", "[ui][layout][plot]") {
    Sheet s;
    const auto fitted = modelPage(s.doc, model::Layout{}, std::nullopt);
    REQUIRE(fitted.model.has_value());
    CHECK(geo::isClose(fitted.model->scale, 277.0 / 1000.0));
    const auto scaled = modelPage(s.doc, model::Layout{}, 0.1);
    CHECK(geo::isClose(scaled.model->scale, 0.1));
    CHECK(isRed(printed(s.doc, fitted, 10.0).pixelColor(1000, 1050)));
}

TEST_CASE("PDF files have the size of the sheet", "[ui][layout][plot]") {
    Sheet s;
    QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("układ.pdf"));
    REQUIRE(writePdf(path, s.doc, {s.doc.layouts().front(), std::nullopt}).has_value());
    QFile file{path};
    REQUIRE(file.open(QIODevice::ReadOnly));
    const auto bytes = file.readAll();
    CHECK(bytes.startsWith("%PDF"));
    // A4 landscape in points.
    const auto box = bytes.mid(bytes.indexOf("/MediaBox"), 60);
    INFO(box.toStdString());
    CHECK((box.contains("842") || box.contains("841.")));
    CHECK((box.contains("595")));

    CHECK_FALSE(writePdf(folder.filePath(QStringLiteral("nie/ma.pdf")), s.doc, {s.doc.layouts().front(), std::nullopt}).has_value());
}

TEST_CASE("Page setup refuses taken names and margins without a sheet", "[ui][layout]") {
    model::Layout layout;
    layout.name = "Układ1";
    PageSetupDialog dialog{layout, {QStringLiteral("Rzut")}};
    auto* ok = dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
    auto* name = dialog.findChild<QLineEdit*>(QStringLiteral("layoutName"));
    CHECK(ok->isEnabled());
    CHECK(dialog.layout() == layout);
    for (const char* wrong : {"rzut", "", "Model", "a/b"}) {
        name->setText(QString::fromUtf8(wrong));
        CHECK_FALSE(ok->isEnabled());
    }
    name->setText(QStringLiteral("Przekrój"));
    CHECK(ok->isEnabled());

    dialog.findChild<QComboBox*>(QStringLiteral("sheetPaper"))->setCurrentIndex(1); // A3
    dialog.findChild<QComboBox*>(QStringLiteral("sheetOrientation"))->setCurrentIndex(1);
    CHECK(geo::isClose(dialog.layout().width, 297.0));
    CHECK(geo::isClose(dialog.layout().height, 420.0));
    dialog.findChild<QDoubleSpinBox*>(QStringLiteral("sheetMargin"))->setValue(150.0);
    CHECK_FALSE(ok->isEnabled());
}

TEST_CASE("The print dialog previews the page", "[ui][layout][plot]") {
    Sheet s;
    PlotDialog dialog{s.doc, model::Layout{}, true, true};
    CHECK(dialog.printerName().isEmpty());
    CHECK_FALSE(dialog.findChild<QLabel*>(QStringLiteral("plotPreview"))->pixmap().isNull());
    auto* summary = dialog.findChild<QLabel*>(QStringLiteral("plotSummary"));
    CHECK_FALSE(summary->text().contains(QStringLiteral("nie mieści")));
    auto* scale = dialog.findChild<QComboBox*>(QStringLiteral("plotScale"));
    scale->setCurrentIndex(scale->findText(QStringLiteral("1:1")));
    CHECK(geo::isClose(dialog.page().model->scale, 1.0));
    CHECK(summary->text().contains(QStringLiteral("nie mieści")));

    const PlotDialog ofLayout{s.doc, s.doc.layouts().front(), false, true};
    CHECK_FALSE(ofLayout.page().model.has_value());
    CHECK(ofLayout.findChild<QComboBox*>(QStringLiteral("plotScale")) == nullptr);
}

TEST_CASE("Tabs follow the layouts of the drawing", "[ui][layout]") {
    MainWindow window;
    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, QStringLiteral("NOWY")));
    auto* canvas = window.findChild<CanvasWidget*>();
    auto* add = window.findChild<QToolButton*>(QStringLiteral("addLayoutTab"));
    REQUIRE(canvas != nullptr);
    REQUIRE(add != nullptr);
    const auto tab = [&](int i) { return window.findChild<QToolButton*>(QStringLiteral("layoutTab%1").arg(i)); };
    REQUIRE(tab(0) != nullptr);
    CHECK(tab(1) == nullptr);

    add->click();
    REQUIRE(tab(1) != nullptr);
    CHECK(tab(1)->text() == QStringLiteral("Układ1"));
    CHECK(canvas->isPaperSpace());
    add->click();
    REQUIRE(tab(2) != nullptr);
    tab(0)->click();
    CHECK_FALSE(canvas->isPaperSpace());
    tab(2)->click();
    CHECK(canvas->isPaperSpace());
}

TEST_CASE("Layouts are dragged to another place", "[ui][layout]") {
    MainWindow window;
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, QString::fromLatin1(command)));
    };
    run("_NEW");
    window.resize(1200, 700);
    window.show();
    for (int i = 0; i < 3; ++i) {
        window.findChild<QToolButton*>(QStringLiteral("addLayoutTab"))->click();
    }
    QCoreApplication::processEvents();
    const auto tab = [&](int i) { return window.findChild<QToolButton*>(QStringLiteral("layoutTab%1").arg(i)); };
    const auto order = [&] {
        QString out;
        for (int i = 0; i < 4; ++i) {
            out += tab(i)->text().back();
        }
        return out;
    };
    const auto send = [&](QToolButton* to, QEvent::Type type, const QPoint& global) {
        QMouseEvent event{type, QPointF{to->mapFromGlobal(global)}, QPointF{global}, type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier};
        QCoreApplication::sendEvent(to, &event);
    };
    // Takes tab `from` and holds it over the given part of tab `to`.
    const auto drag = [&](int from, int to, double part, int up = 0) {
        QCoreApplication::processEvents(); // the row lays itself out
        auto* taken = tab(from);
        const QPoint start = taken->mapToGlobal(taken->rect().center());
        const QPoint end = tab(to)->mapToGlobal(QPoint{static_cast<int>(tab(to)->width() * part), 10 - up});
        send(taken, QEvent::MouseButtonPress, start);
        send(taken, QEvent::MouseMove, (start + end) / 2);
        send(taken, QEvent::MouseMove, end);
        return end;
    };
    const auto isMarked = [&] {
        const auto* mark = window.findChild<QFrame*>(QStringLiteral("layoutDropMark"));
        return mark != nullptr && mark->isVisible();
    };
    REQUIRE(order() == QStringLiteral("l123"));

    auto at = drag(3, 1, 0.2);
    CHECK(isMarked());
    CHECK(order() == QStringLiteral("l123")); // not yet
    send(tab(3), QEvent::MouseButtonRelease, at);
    CHECK_FALSE(isMarked());
    CHECK(order() == QStringLiteral("l312"));
    CHECK(tab(1)->styleSheet().contains(QStringLiteral("border-top: 2px"))); // still the current one

    at = drag(1, 3, 0.9);
    send(tab(1), QEvent::MouseButtonRelease, at);
    CHECK(order() == QStringLiteral("l123"));
    run("_U");
    CHECK(order() == QStringLiteral("l312"));

    at = drag(2, 0, 0.1); // the model stays the first
    send(tab(2), QEvent::MouseButtonRelease, at);
    CHECK(order() == QStringLiteral("l132"));

    at = drag(1, 3, 0.9, 200); // far from the row
    CHECK_FALSE(isMarked());
    send(tab(1), QEvent::MouseButtonRelease, at);
    CHECK(order() == QStringLiteral("l132"));

    at = drag(1, 3, 0.9);
    QKeyEvent escape{QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier};
    QCoreApplication::sendEvent(tab(1), &escape);
    CHECK_FALSE(isMarked());
    send(tab(1), QEvent::MouseButtonRelease, at);
    CHECK(order() == QStringLiteral("l132"));

    at = drag(0, 3, 0.9);
    send(tab(0), QEvent::MouseButtonRelease, at);
    CHECK(order() == QStringLiteral("l132"));
    tab(2)->click(); // a click still switches
    CHECK(tab(2)->styleSheet().contains(QStringLiteral("border-top: 2px")));
}

TEST_CASE("Fitting to the sheet does not cut the lines at the edge", "[ui][layout][plot]") {
    model::Document doc;
    doc.addEntity(geo::Polyline::makeRectangle({0.0, 0.0}, {2770.0, 1000.0}));
    const auto image = printed(doc, modelPage(doc, model::Layout{}, std::nullopt), 20.0);
    // The 0.25 mm line lies around x = 10 mm: 5 pixels, half of them outside the margin.
    CHECK(image.pixelColor(198, 2100).lightness() < 60);
    CHECK(image.pixelColor(201, 2100).lightness() < 60);
    CHECK(image.pixelColor(190, 2100) == QColor{Qt::white});
}

TEST_CASE("Gradients print in colour, or in gray on a monochrome sheet", "[ui][layout][plot][gradient]") {
    Sheet s;
    const auto view = s.view(); // the last object now
    s.doc.setCurrentSpace(model::SpaceId::model());
    geo::Hatch hatch;
    hatch.loops = {geo::Polyline::makeRectangle({400.0, 50.0}, {500.0, 150.0})};
    hatch.gradient = geo::HatchGradient{geo::GradientShape::Linear, {255, 0, 0}, {255, 255, 255}, true};
    s.doc.addEntity(hatch);
    auto layout = s.doc.layouts().front();
    const auto pixel = [&](double x) {
        const auto at = view.toSheet({x, 100.0});
        return printed(s.doc, {layout, std::nullopt}, 10.0)
            .pixelColor(static_cast<int>(at.x * 10.0), static_cast<int>((layout.height - at.y) * 10.0));
    };
    CHECK(isRed(pixel(405.0)));
    CHECK(pixel(495.0).lightness() > 230);
    layout.monochrome = true;
    const auto left = pixel(405.0);
    CHECK(left.red() == left.blue());
    CHECK(left.lightness() < pixel(495.0).lightness());
}

TEST_CASE("A layer frozen in a sheet view is missing there, on screen and on paper", "[ui][layout][layers]") {
    Sheet s;
    const auto red = s.doc.addLayer("Czerwona", {255, 0, 0});
    auto line = s.doc.entities()[1];
    line.layerId = red;
    line.lineweight = model::Lineweight{211}; // several pixels
    s.doc.updateEntity(line);
    const auto isRed = [](const QColor& c) { return c.red() > 150 && c.green() < 100; };
    const auto on = s.view().toSheet({300.0, 250.0});
    const auto printed = [&] {
        QImage paper{297 * 4, 210 * 4, QImage::Format_ARGB32_Premultiplied};
        paper.fill(Qt::white);
        QPainter painter{&paper};
        paintPage(painter, s.doc, {s.doc.layouts().front(), std::nullopt}, 4.0);
        painter.end();
        const auto height = s.doc.layouts().front().height;
        const QPoint at{static_cast<int>(on.x * 4.0), static_cast<int>((height - on.y) * 4.0)};
        return isRed(paper.pixelColor(at)) || isRed(paper.pixelColor(at - QPoint{0, 1})) || isRed(paper.pixelColor(at + QPoint{0, 1}));
    };
    CHECK(isRed(s.pixelAt(on)));
    CHECK(printed());

    auto frame = s.doc.entities().back();
    std::get<model::SheetView>(frame.geometry).frozenLayers = {red};
    s.doc.updateEntity(frame);
    CHECK_FALSE(isRed(s.pixelAt(on)));
    CHECK_FALSE(printed());
    s.canvas.showSpace(model::SpaceId::model());
    s.canvas.zoomExtents();
    CHECK(isRed(s.pixelAt({300.0, 250.0}))); // still in the model
}

TEST_CASE("A layer looks different in one sheet view only", "[ui][layout][layers]") {
    Sheet s;
    const auto red = s.doc.addLayer("Czerwona", {255, 0, 0});
    auto line = s.doc.entities()[1];
    line.layerId = red;
    line.color = model::ColorRgb::fromByLayer();
    line.lineweight = model::Lineweight{211}; // several pixels
    s.doc.updateEntity(line);
    const auto on = s.view().toSheet({300.0, 250.0});
    const auto isBlue = [](const QColor& c) { return c.blue() > 150 && c.red() < 100; };
    const auto printedAt = [&] {
        const auto paper = printed(s.doc, {s.doc.layouts().front(), std::nullopt}, 4.0);
        return paper.pixelColor(qRound(on.x * 4.0), qRound((s.doc.layouts().front().height - on.y) * 4.0));
    };
    CHECK(isRed(s.pixelAt(on)));

    auto frame = s.doc.entities().back();
    std::get<model::SheetView>(frame.geometry).setLook({red, model::ColorRgb{0, 0, 255}, {}, {}});
    s.doc.updateEntity(frame);
    CHECK(isBlue(s.pixelAt(on)));
    CHECK(isBlue(printedAt()));
    s.canvas.showSpace(model::SpaceId::model());
    s.canvas.zoomExtents();
    CHECK(isRed(s.pixelAt({300.0, 250.0}))); // still in the model

    line.color = {255, 0, 0}; // its own colour goes first
    s.doc.updateEntity(line);
    CHECK(isRed(printedAt()));
}

TEST_CASE("Layers changed in the window for a sheet view are one undo step", "[ui][layout][layers]") {
    MainWindow window;
    const auto submit = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    };
    submit("NOWY");
    window.resize(1200, 700);
    window.show();
    window.findChild<QToolButton*>(QStringLiteral("addLayoutTab"))->click();
    QCoreApplication::processEvents();
    auto* canvas = window.findChild<CanvasWidget*>();
    REQUIRE(canvas != nullptr);
    // Presses in the columns of the window: freezes in the view, and hides the layer itself.
    int hiddenColumns = -1;
    bool frozen = false;
    bool changedLayer = false;
    QImage bulb;
    const auto inWindow = [&](bool change) {
        QTimer::singleShot(0, &window, [&, change] {
            auto* dialog = QApplication::activeModalWidget();
            REQUIRE(dialog != nullptr);
            auto* table = dialog->findChild<QTableWidget*>(QStringLiteral("layers"));
            hiddenColumns = 0;
            for (int i = 0; i < table->columnCount(); ++i) {
                hiddenColumns += table->isColumnHidden(i) ? 1 : 0;
            }
            frozen = table->item(1, 10)->toolTip() == QStringLiteral("Niewidoczna w tej rzutni");
            const auto now = table->item(1, 2)->icon().pixmap(16, 16).toImage();
            if (bulb.isNull()) {
                bulb = now;
            }
            changedLayer = now != bulb;
            if (change) {
                emit table->cellClicked(1, 10);
                emit table->cellClicked(1, 2);
            }
            for (auto* button : dialog->findChildren<QPushButton*>()) {
                if (button->text() == QStringLiteral("OK")) {
                    button->click();
                }
            }
        });
        submit("WARSTWA");
    };
    const auto at = canvas->rect().center();
    QMouseEvent open{QEvent::MouseButtonDblClick, QPointF{at}, QPointF{at}, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
    QCoreApplication::sendEvent(canvas, &open);
    REQUIRE(canvas->isInSheetView());
    inWindow(true);
    CHECK(hiddenColumns == 0);
    CHECK_FALSE(frozen);
    inWindow(false);
    CHECK(frozen);
    CHECK(changedLayer);
    submit("COFNIJ");
    inWindow(false);
    CHECK_FALSE(frozen);
    CHECK_FALSE(changedLayer); // both in one step
}

TEST_CASE("A layer that is not printed shows only on the screen", "[ui][layout][layers]") {
    Sheet s;
    const auto red = s.doc.addLayer("Pomocnicza", {255, 0, 0});
    auto line = s.doc.entities()[1];
    line.layerId = red;
    line.lineweight = model::Lineweight{211}; // several pixels
    s.doc.updateEntity(line);
    const auto on = s.view().toSheet({300.0, 250.0});
    const auto isPrinted = [&] {
        const auto paper = printed(s.doc, {s.doc.layouts().front(), std::nullopt}, 4.0);
        return isRed(paper.pixelColor(qRound(on.x * 4.0), qRound((s.doc.layouts().front().height - on.y) * 4.0)));
    };
    REQUIRE(isPrinted());
    auto layer = *s.doc.findLayer(red);
    layer.printed = false;
    s.doc.updateLayer(layer);
    CHECK_FALSE(isPrinted());
    CHECK(isRed(s.pixelAt(on)));
}

TEST_CASE("Clicking near the model on a sheet dimensions it", "[ui][layout][dimension]") {
    Sheet s;
    s.canvas.setOsnapEnabled(true);
    s.canvas.startDrawTool(pongocad::tools::ToolKind::DimLinear);
    const geo::Vec2 miss{0.5, 0.3};
    const auto left = s.view().toSheet({0.0, 0.0});
    const auto right = s.view().toSheet({1000.0, 0.0});
    for (const auto& at : {left + miss, right + miss, left - geo::Vec2{0.0, 8.0}}) {
        s.press(at, QEvent::MouseMove);
        s.press(at);
        s.press(at, QEvent::MouseButtonRelease);
    }
    const auto& last = s.doc.entities().back();
    REQUIRE(std::holds_alternative<geo::Dimension>(last.geometry));
    CHECK(last.space == s.space);
    CHECK(std::get<geo::Dimension>(last.geometry).measuredText() == "1000");
    CHECK(last.links);
}

TEST_CASE("Selected layouts are published and deleted together", "[ui][layout][tabs]") {
    MainWindow window;
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, QString::fromUtf8(command)));
    };
    run("_NEW");
    window.resize(1200, 700);
    window.show();
    for (int i = 0; i < 4; ++i) {
        window.findChild<QToolButton*>(QStringLiteral("addLayoutTab"))->click();
    }
    QCoreApplication::processEvents();
    const auto tab = [&](int i) { return window.findChild<QToolButton*>(QStringLiteral("layoutTab%1").arg(i)); };
    const auto click = [&](int i, Qt::KeyboardModifiers keys) {
        const QPointF at{5, 5};
        QMouseEvent down{QEvent::MouseButtonPress, at, tab(i)->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, keys};
        QMouseEvent up{QEvent::MouseButtonRelease, at, tab(i)->mapToGlobal(at), Qt::LeftButton, Qt::NoButton, keys};
        QCoreApplication::sendEvent(tab(i), &down);
        QCoreApplication::sendEvent(tab(i), &up);
    };
    const auto selected = [&] {
        QString out;
        for (int i = 1; tab(i) != nullptr && i <= 4; ++i) {
            out += tab(i)->isVisible() && tab(i)->styleSheet().contains(QStringLiteral("#2e436e")) ? QLatin1Char('x') : QLatin1Char('-');
        }
        return out;
    };
    const QTemporaryDir folder;
    const auto pages = [&] {
        const auto path = folder.filePath(QStringLiteral("a.pdf"));
        REQUIRE(window.publishLayouts(path));
        QFile file{path};
        REQUIRE(file.open(QIODevice::ReadOnly));
        return file.readAll().count("/Type /Page\n");
    };

    CHECK(selected() == QStringLiteral("----"));
    CHECK(pages() == 4);
    run("ZAZNACZUKŁADY");
    CHECK(selected() == QStringLiteral("xxxx"));
    click(1, Qt::ControlModifier);
    CHECK(selected() == QStringLiteral("-xxx"));
    CHECK(pages() == 3);
    click(1, Qt::NoModifier); // ends it and shows the layout
    CHECK(selected() == QStringLiteral("----"));
    click(3, Qt::ShiftModifier);
    CHECK(selected() == QStringLiteral("xxx-"));
    click(2, Qt::ControlModifier);
    CHECK(selected() == QStringLiteral("x-x-"));

    QMetaObject::invokeMethod(&window, "removeLayouts");
    QCoreApplication::processEvents();
    CHECK(pages() == 2);
    run("_U"); // one step
    QCoreApplication::processEvents();
    CHECK(pages() == 4);
    CHECK(selected() == QStringLiteral("----"));
}

TEST_CASE("Page setup of many layouts leaves alone what differs", "[ui][layout]") {
    model::Layout first;
    first.name = "A";
    auto second = first;
    second.name = "B";
    second.width = 210.0;
    second.height = 297.0;
    PageSetupDialog dialog{std::vector{first, second}, {}};
    const auto box = [&](const char* name) { return dialog.findChild<QCheckBox*>(QLatin1String{name}); };
    CHECK(dialog.findChild<QLineEdit*>(QStringLiteral("layoutName")) == nullptr);
    CHECK_FALSE(box("setPaper")->isChecked());
    CHECK(box("setMargin")->isChecked());
    CHECK(dialog.layouts() == std::vector{first, second});

    box("sheetMonochrome")->setChecked(true);
    dialog.findChild<QDoubleSpinBox*>(QStringLiteral("sheetMargin"))->setValue(5.0);
    auto after = dialog.layouts();
    CHECK(after[1].monochrome);
    CHECK(after[1].margin == 5.0);
    CHECK(after[1].width == 210.0);
    CHECK(after[1].name == "B");

    dialog.findChild<QComboBox*>(QStringLiteral("sheetPaper"))->setCurrentIndex(1); // A3, now for both
    CHECK(box("setPaper")->isChecked());
    CHECK(dialog.layouts()[1].width == 420.0);
    box("setMargin")->setChecked(false);
    CHECK(dialog.layouts()[1].margin == second.margin);
}

TEST_CASE("PAGESETUP changes the selected layouts in one step", "[ui][layout]") {
    MainWindow window;
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QCoreApplication::processEvents();
    };
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("a.pongo"));
    REQUIRE(pongocad::io::native::saveFile(model::Document{}, toPath(path)));
    REQUIRE(window.openDrawingFile(path));
    run("_LAYOUT");
    run("_LAYOUT");
    run("_SELECTLAYOUTS");
    QTimer::singleShot(0, &window, [] {
        auto* dialog = QApplication::activeModalWidget();
        REQUIRE(dialog != nullptr);
        dialog->findChild<QCheckBox*>(QStringLiteral("sheetMonochrome"))->setChecked(true);
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    });
    run("_PAGESETUP");
    const auto black = [&] {
        run("_QSAVE");
        const auto saved = pongocad::io::native::loadFile(toPath(path));
        REQUIRE(saved.has_value());
        return std::ranges::count(saved->layouts(), true, &model::Layout::monochrome);
    };
    CHECK(black() == 2);
    run("_U");
    CHECK(black() == 0);
}
