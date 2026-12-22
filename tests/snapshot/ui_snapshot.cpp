// Developer tool: saves screenshots of the UI for visual review.
//   microcad_ui_snapshot <output-dir>
// Writes main_window.png, icons.png (every CadIconId at 16, 20 and 32 px) and
// icons_x4.png (every icon at 16 px, magnified 4x).

#include <microcad/ui/AboutDialog.hpp>
#include <microcad/ui/BlockManagerDialog.hpp>
#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/DocumentFile.hpp>
#include <microcad/ui/LayerCombo.hpp>
#include <microcad/ui/LayerStateDialog.hpp>
#include <microcad/ui/LayerWalkDialog.hpp>
#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/PropertiesPanel.hpp>
#include <microcad/ui/TextEditor.hpp>
#include <microcad/ui/TableDialog.hpp>
#include <microcad/ui/TableStyleDialog.hpp>
#include <microcad/ui/LayerManagerDialog.hpp>
#include <microcad/ui/DimensionStyleDialog.hpp>
#include <microcad/ui/GradientDialog.hpp>
#include <microcad/ui/HatchDialog.hpp>
#include <microcad/ui/InsertBlockDialog.hpp>
#include <microcad/ui/PageSetupDialog.hpp>
#include <microcad/ui/Plot.hpp>
#include <microcad/ui/PlotDialog.hpp>
#include <microcad/ui/LinetypeDialog.hpp>
#include <microcad/ui/UnitsDialog.hpp>
#include <microcad/ui/TextStyleDialog.hpp>
#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/EditGeometry.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/core/model/HatchBoundary.hpp>
#include <microcad/tools/EntityProperties.hpp>
#include <QAbstractItemView>
#include <QImage>
#include <QMenu>
#include <QDialog>
#include <QKeyEvent>
#include <QMouseEvent>
#include <microcad/ui/Theme.hpp>

#include <QTabBar>
#include <QToolButton>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QPainter>
#include <QPixmap>
#include <QThread>
#include <QTextEdit>
#include <QTimer>

#include <array>
#include <tuple>
#include <cstdio>

namespace {

using microcad::ui::CadIconId;
using microcad::ui::CadIcons;

void settle() {
    for (int i = 0; i < 20; ++i) {
        QApplication::processEvents();
        QThread::msleep(15);
    }
}

QPixmap iconSheet() {
    constexpr int kCount = static_cast<int>(CadIconId::ModExplode) + 1;
    constexpr int kColumns = 16;
    constexpr std::array<int, 3> kSizes{16, 20, 32};
    constexpr int kCell = 44;
    const int rows = (kCount + kColumns - 1) / kColumns;
    const int blockWidth = kColumns * kCell;

    QPixmap sheet{blockWidth * static_cast<int>(kSizes.size()) + 20, rows * kCell + 30};
    sheet.fill(QColor{0x2b, 0x2d, 0x30});
    QPainter p{&sheet};
    p.setPen(QColor{0x86, 0x8a, 0x91});
    QFont font = p.font();
    font.setPixelSize(9);
    p.setFont(font);

    for (std::size_t s = 0; s < kSizes.size(); ++s) {
        const int size = kSizes[s];
        const int x0 = static_cast<int>(s) * (blockWidth + 10);
        p.drawText(x0 + 4, 16, QStringLiteral("%1 px").arg(size));
        for (int i = 0; i < kCount; ++i) {
            const int cx = x0 + (i % kColumns) * kCell;
            const int cy = 24 + (i / kColumns) * kCell;
            const QPixmap icon = CadIcons::icon(static_cast<CadIconId>(i), size).pixmap(size, size);
            p.drawPixmap(cx + (kCell - size) / 2, cy + (kCell - 10 - size) / 2, icon);
            p.drawText(QRect{cx, cy + kCell - 12, kCell, 10}, Qt::AlignCenter, QString::number(i));
        }
    }
    return sheet;
}


// Every icon at its real 16 px size, magnified 4x with nearest-neighbour
// scaling, to judge pixel crispness.
QPixmap iconSheetZoomed() {
    constexpr int kCount = static_cast<int>(CadIconId::ModExplode) + 1;
    constexpr int kColumns = 16;
    constexpr int kCell = 76;
    const int rows = (kCount + kColumns - 1) / kColumns;

    QPixmap sheet{kColumns * kCell, rows * kCell};
    sheet.fill(QColor{0x2b, 0x2d, 0x30});
    QPainter p{&sheet};
    QFont font = p.font();
    font.setPixelSize(10);
    p.setFont(font);
    p.setPen(QColor{0x86, 0x8a, 0x91});
    for (int i = 0; i < kCount; ++i) {
        const QImage icon = CadIcons::icon(static_cast<CadIconId>(i), 16).pixmap(16, 16).toImage();
        const QImage big = icon.scaled(64, 64, Qt::IgnoreAspectRatio, Qt::FastTransformation);
        const int cx = (i % kColumns) * kCell;
        const int cy = (i / kColumns) * kCell;
        p.drawImage(cx + 6, cy + 2, big);
        p.drawText(QRect{cx, cy + 64, kCell, 12}, Qt::AlignCenter, QString::number(i));
    }
    return sheet;
}
} // namespace

int main(int argc, char* argv[]) {
    QApplication app{argc, argv};
    QApplication::setOrganizationName(QStringLiteral("MicroCAD-tests")); // not the settings of the user
    microcad::ui::Theme::apply(app);
    const QDir out{argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral(".")};
    QDir{}.mkpath(out.absolutePath());

    microcad::ui::MainWindow window;
    window.resize(1600, 960);
    window.show();
    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, QStringLiteral("NOWY")));
    settle();
    const bool okWindow = window.grab().save(out.filePath(QStringLiteral("main_window.png")));
    // The start page, through its tab like a user would.
    bool okStart = false;
    if (auto* tabs = window.findChild<QTabBar*>(QStringLiteral("drawingTabs"))) {
        tabs->setCurrentIndex(0);
        settle();
        okStart = window.grab().save(out.filePath(QStringLiteral("start_page.png")));
    }
    const bool okIcons = iconSheet().save(out.filePath(QStringLiteral("icons.png")))
        && iconSheetZoomed().save(out.filePath(QStringLiteral("icons_x4.png")));

    // Stage 6: the WŁAŚCIWOŚCI palette for a circle, and OTRACK on a canvas.
    namespace geo = microcad::core::geometry;
    microcad::core::model::Document doc;
    microcad::core::commands::UndoStack undo;
    const auto circle = doc.addEntity(geo::Circle{{60.0, 40.0}, 15.0});
    doc.addEntity(geo::LineSegment{{0.0, 0.0}, {40.0, 20.0}});
    microcad::ui::PropertiesPanel panel;
    panel.resize(300, 420);
    panel.show();
    const std::vector ids{circle};
    panel.showSheet(doc, microcad::tools::describeSelection(doc, ids));
    settle();
    const bool okPanel = panel.grab().save(out.filePath(QStringLiteral("properties.png")));

    microcad::ui::CanvasWidget canvas;
    canvas.setDocumentAndUndoStack(&doc, &undo);
    canvas.resize(800, 500);
    canvas.show();
    settle();
    canvas.zoomExtents();
    canvas.startDrawTool(microcad::tools::ToolKind::Line);
    canvas.acquireTrackingPoint({40.0, 20.0});
    canvas.acquireTrackingPoint({60.0, 40.0});
    const QPointF target = canvas.worldToScreen({80.0, 40.0}) + QPointF{2.0, 3.0};
    QMouseEvent move{QEvent::MouseMove, target, canvas.mapToGlobal(target), Qt::NoButton, Qt::NoButton, Qt::NoModifier};
    QApplication::sendEvent(&canvas, &move);
    settle();
    const bool okTracking = canvas.grab().save(out.filePath(QStringLiteral("tracking.png")));


    // Stage 7: every annotation object, one of them selected, and a text
    // being typed.
    microcad::core::model::Document sheetDoc;
    microcad::core::commands::UndoStack sheetUndo;
    using geo::Text;
    sheetDoc.addEntity(geo::LineSegment{{0.0, 0.0}, {120.0, 0.0}});
    sheetDoc.addEntity(geo::Ellipse{{30.0, 40.0}, geo::Vec2{22.0, 0.0}.rotated(geo::Angle::fromDegrees(20.0)), 0.5, {}, {}});
    sheetDoc.addEntity(geo::Ellipse{
        {85.0, 40.0}, {20.0, 0.0}, 0.6, geo::Angle::fromDegrees(-30.0), geo::Angle::fromDegrees(200.0)
    });
    sheetDoc.addEntity(geo::Point{{30.0, 40.0}});
    sheetDoc.addEntity(geo::Point{{85.0, 40.0}});
    sheetDoc.addEntity(Text{{0.0, 3.0}, 5.0, geo::Angle{}, "Zażółć gęślą jaźń Ø20 ±0,1"});
    sheetDoc.addEntity(Text{{125.0, 0.0}, 5.0, geo::Angle::fromDegrees(90.0), "pionowo 60"});
    const auto notes = sheetDoc.addEntity(Text{
        {60.0, -8.0}, 4.0, geo::Angle{}, "UWAGI:\nFazować krawędzie 1x45°\nWyśrodkowane",
        geo::TextAlignH::Center, geo::TextAlignV::Top
    });
    microcad::ui::CanvasWidget sheet;
    sheet.setDocumentAndUndoStack(&sheetDoc, &sheetUndo);
    sheet.resize(1000, 640);
    sheet.show();
    settle();
    sheet.zoomExtents();
    sheet.setSelection(std::array{notes});
    settle();
    const bool okSheet = sheet.grab().save(out.filePath(QStringLiteral("annotation.png")));
    sheet.clearSelection();
    sheet.startDrawTool(microcad::tools::ToolKind::TextMultiline);
    for (const char* input : {"0,75", "80,60"}) {
        sheet.submitToolInput(QString::fromUtf8(input));
    }
    sheet.textEditor()->edit()->insertPlainText(QStringLiteral("Pierwszy wiersz\ndrugi"));
    settle();
    const bool okTyping = sheet.grab().save(out.filePath(QStringLiteral("typing.png")));
    std::printf("annotation.png: %s\ntyping.png: %s\n", okSheet ? "ok" : "FAILED", okTyping ? "ok" : "FAILED");

    // Stage 7b: linetypes and lineweights on lines, a circle, an arc, an
    // ellipse and a polyline; plus the layer manager and linetype dialogs.
    microcad::core::model::Document styleDoc;
    microcad::core::commands::UndoStack styleUndo;
    using microcad::core::model::Lineweight;
    double y = 0.0;
    for (const auto& linetype : styleDoc.linetypes()) {
        styleDoc.addEntity(geo::LineSegment{{0.0, y}, {150.0, y}}, {}, {}, linetype.id);
        styleDoc.addEntity(Text{{155.0, y - 2.0}, 4.0, geo::Angle{}, linetype.name});
        y += 10.0;
    }
    y = 0.0;
    for (const int weight : {25, 35, 50, 70, 100, 211}) {
        styleDoc.addEntity(geo::LineSegment{{210.0, y}, {290.0, y}}, {}, {}, {}, Lineweight{weight});
        y += 10.0;
    }
    const auto hiddenType = styleDoc.findLinetypeByName("HIDDEN")->id;
    const auto centerType = styleDoc.findLinetypeByName("CENTER2")->id;
    styleDoc.addEntity(geo::Circle{{40.0, -45.0}, 30.0}, {}, {}, hiddenType);
    styleDoc.addEntity(geo::LineSegment{{5.0, -45.0}, {75.0, -45.0}}, {}, microcad::core::model::ColorRgb{255, 75, 75}, centerType);
    styleDoc.addEntity(geo::LineSegment{{40.0, -80.0}, {40.0, -10.0}}, {}, microcad::core::model::ColorRgb{255, 75, 75}, centerType);
    styleDoc.addEntity(geo::Ellipse{{130.0, -45.0}, {40.0, 0.0}, 0.5, {}, {}}, {}, {}, hiddenType, Lineweight{50});
    const auto box = styleDoc.addEntity(
        geo::Polyline::makeRectangle({190.0, -70.0}, {280.0, -20.0}), {}, {}, hiddenType, Lineweight{35}
    );
    microcad::ui::CanvasWidget styles;
    styles.setDocumentAndUndoStack(&styleDoc, &styleUndo);
    styles.resize(1200, 640);
    styles.show();
    settle();
    styles.zoomExtents();
    styles.setSelection(std::array{box});
    settle();
    const bool okStyles = styles.grab().save(out.filePath(QStringLiteral("linestyles.png")));
    auto helper = styleDoc.layers().back();
    helper.printed = false;
    styleDoc.updateLayer(helper);
    microcad::ui::LayerManagerDialog layerDialog{styleDoc, {}};
    layerDialog.show();
    microcad::ui::LinetypeDialog linetypeDialog{styleDoc};
    linetypeDialog.show();
    panel.showSheet(styleDoc, microcad::tools::describeSelection(styleDoc, std::array{box}));
    settle();
    const bool okDialogs = layerDialog.grab().save(out.filePath(QStringLiteral("layers.png")))
        && linetypeDialog.grab().save(out.filePath(QStringLiteral("linetypes.png")))
        && panel.grab().save(out.filePath(QStringLiteral("properties_line.png")));
    std::printf("linestyles.png: %s\ndialogs: %s\n", okStyles ? "ok" : "FAILED", okDialogs ? "ok" : "FAILED");
    // JEDN set up as geodesists use it: grads, clockwise, from the North, metres.
    const microcad::core::model::DrawingUnits geodetic{
        .angle = microcad::core::model::AngleFormat::Grads, .anglePrecision = 0, .clockwise = true,
        .zeroDirection = 90.0, .insertUnit = 6
    };
    microcad::ui::UnitsDialog unitsDialog{geodetic};
    unitsDialog.show();
    microcad::ui::ZeroDirectionDialog directionDialog{geodetic};
    directionDialog.show();
    settle();
    const bool okUnits = unitsDialog.grab().save(out.filePath(QStringLiteral("units.png")))
        && directionDialog.grab().save(out.filePath(QStringLiteral("units_direction.png")));
    std::printf("units: %s\n", okUnits ? "ok" : "FAILED");

    // Stage 7c: a plate with every kind of dimension, tight ones included.
    microcad::core::model::Document dimDoc;
    microcad::core::commands::UndoStack dimUndo;
    using geo::Dimension;
    using geo::DimensionKind;
    dimDoc.addEntity(geo::Polyline{{{{0, 0}, 0}, {{120, 0}, 0}, {{120, 40}, 0}, {{90, 70}, 0}, {{0, 70}, 0}}, true});
    dimDoc.addEntity(geo::Circle{{30, 40}, 12.5});
    dimDoc.addEntity(geo::Circle{{75, 25}, 5.0});
    dimDoc.addEntity(geo::Arc{{75, 45}, 14.0, geo::Angle{}, geo::Angle::fromDegrees(180.0)});
    const auto dims = dimDoc.addLayer("Wymiary opisowe", microcad::core::model::ColorRgb{0, 210, 255});
    const auto addDim = [&](DimensionKind kind, geo::Vec2 a, geo::Vec2 b, geo::Vec2 at, double degrees = 0.0) {
        Dimension d;
        d.kind = kind;
        d.first = a;
        d.second = b;
        d.rotation = geo::Angle::fromDegrees(degrees);
        d.placeLine(at);
        return dimDoc.addEntity(d, dims);
    };
    addDim(DimensionKind::Linear, {0, 0}, {30, 0}, {0, -12});
    addDim(DimensionKind::Linear, {30, 0}, {36, 0}, {0, -12});
    addDim(DimensionKind::Linear, {36, 0}, {120, 0}, {0, -12});
    addDim(DimensionKind::Linear, {0, 0}, {120, 0}, {0, -22});
    addDim(DimensionKind::Linear, {0, 0}, {0, 70}, {-12, 0}, 90.0);
    addDim(DimensionKind::Linear, {120, 0}, {120, 2}, {132, 0}, 90.0);
    const auto slanted = addDim(DimensionKind::Aligned, {120, 40}, {90, 70}, {113, 65});
    addDim(DimensionKind::Diameter, {17.5, 40}, {42.5, 40}, {33, 43});
    addDim(DimensionKind::Diameter, {70, 25}, {80, 25}, {90, 33});
    addDim(DimensionKind::Radius, {75, 45}, {89, 45}, {70, 50});
    addDim(DimensionKind::Radius, {75, 45}, {89, 45}, {60, 62});
    auto corner = *Dimension::betweenLines({{120, 0}, {120, 40}}, {{120, 40}, {90, 70}}, {105, 40});
    dimDoc.addEntity(corner, dims);
    corner = *Dimension::betweenLines({{0, 0}, {30, 0}}, {{0, 0}, {30, 40}}, {15, 5});
    dimDoc.addEntity(corner, dims);
    auto ticks = dimDoc.dimensionStyles().styles[0];
    ticks.name = "Budowlany";
    ticks.arrow = geo::DimensionArrow::Oblique;
    Dimension tick;
    tick.first = {0, 70};
    tick.second = {90, 70};
    tick.linePoint = {0, 82};
    tick.text = "<> H7";
    tick.style = ticks;
    dimDoc.addEntity(tick, dims);
    microcad::ui::CanvasWidget plate;
    plate.setDocumentAndUndoStack(&dimDoc, &dimUndo);
    plate.resize(1300, 900);
    plate.show();
    settle();
    plate.zoomExtents();
    plate.setSelection(std::array{slanted});
    settle();
    microcad::ui::DimensionStyleDialog dimDialog{dimDoc};
    dimDialog.show();
    panel.showSheet(dimDoc, microcad::tools::describeSelection(dimDoc, std::array{slanted}));
    settle();
    const bool okDims = plate.grab().save(out.filePath(QStringLiteral("dimensions.png")))
        && dimDialog.grab().save(out.filePath(QStringLiteral("dimension_style.png")))
        && panel.grab().save(out.filePath(QStringLiteral("properties_dimension.png")));
    std::printf("dimensions: %s\n", okDims ? "ok" : "FAILED");

    // Leaders: to both sides, with a bend, turned, and one being typed.
    microcad::core::model::Document leaderDoc;
    microcad::core::commands::UndoStack leaderUndo;
    leaderDoc.addEntity(geo::Polyline::makeRectangle({0, 0}, {70, 40}));
    leaderDoc.addEntity(geo::Circle{{20, 20}, 6});
    geo::Leader note;
    note.style = leaderDoc.currentDimensionStyle();
    note.points = {{24.24, 24.24}, {38, 52}};
    note.text = "Otwór Ø12\nfazować 1x45°";
    const auto picked = leaderDoc.addEntity(note);
    note.points = {{0, 10}, {-10, 22}, {-18, 22}};
    note.text = "Krawędź\nzaokrąglić R2";
    leaderDoc.addEntity(note);
    note.points = {{70, 30}, {82, 34}};
    note.text = "Spoina";
    note.rotation = geo::Angle::fromDegrees(90.0);
    leaderDoc.addEntity(note);
    microcad::ui::CanvasWidget leaderView;
    leaderView.setDocumentAndUndoStack(&leaderDoc, &leaderUndo);
    leaderView.resize(1100, 700);
    leaderView.show();
    settle();
    leaderView.zoomExtents();
    leaderView.setSelection(std::array{picked});
    panel.showSheet(leaderDoc, microcad::tools::describeSelection(leaderDoc, std::array{picked}));
    settle();
    const bool okLeaders = leaderView.grab().save(out.filePath(QStringLiteral("leaders.png")))
        && panel.grab().save(out.filePath(QStringLiteral("properties_leader.png")));
    std::printf("leaders: %s\n", okLeaders ? "ok" : "FAILED");

    // Tables: a list of parts, turned one, and the window with its cells.
    microcad::core::model::Document tableDoc;
    microcad::core::commands::UndoStack tableUndo;
    auto list = geo::Table::make(4, 6, 20, 6);
    list.columns = {14, 52, 16, 28};
    list.title = true;
    list.header = true;
    list.style = tableDoc.currentTableStyle();
    const std::vector<std::string> words{"Wykaz części", "", "", "", "Poz.", "Nazwa", "Szt.", "Cena",
        "1", "Śruba z łbem sześciokątnym M12×50 ISO 4014", "8", "4,2", "2", "Podkładka", "16", "0,35", "3", "Blacha\nłącząca", "2", "12,8",
        "Razem", "", "=SUMA(C3:C5)", "=C3*D3+C4*D4+C5*D5"};
    list.cells = words;
    list.merge({5, 0, 1, 2});
    const auto pickedTable = tableDoc.addEntity(list);
    auto side = geo::Table::make(2, 3, 18, 7);
    side.position = {125, -45};
    side.rotation = geo::Angle::fromDegrees(90.0);
    side.align = geo::TextAlignH::Center;
    side.style = list.style;
    side.cells = {"Skala", "1:10", "Data", "2026", "Arkusz", "1"};
    tableDoc.addEntity(side);
    microcad::ui::CanvasWidget tableView;
    tableView.setDocumentAndUndoStack(&tableDoc, &tableUndo);
    tableView.resize(1100, 600);
    tableView.show();
    settle();
    tableView.zoomExtents();
    tableView.setSelection(std::array{pickedTable});
    panel.showSheet(tableDoc, microcad::tools::describeSelection(tableDoc, std::array{pickedTable}));
    microcad::ui::TableDialog tableDialog{tableDoc, list, microcad::ui::TableDialog::Purpose::Edit};
    tableDialog.show();
    microcad::ui::TableStyleDialog tableStyles{tableDoc};
    tableStyles.show();
    settle();
    const bool okTables = tableView.grab().save(out.filePath(QStringLiteral("tables.png")))
        && tableDialog.grab().save(out.filePath(QStringLiteral("table_dialog.png")))
        && tableStyles.grab().save(out.filePath(QStringLiteral("table_styles.png")))
        && panel.grab().save(out.filePath(QStringLiteral("properties_table.png")));
    std::printf("tables: %s\n", okTables ? "ok" : "FAILED");

    // Stage 7d: a section with materials, islands, a text and a dimension.
    microcad::core::model::Document hatchDoc;
    microcad::core::commands::UndoStack hatchUndo;
    hatchDoc.addEntity(geo::Polyline{{{{0, 0}, 0}, {{140, 0}, 0}, {{140, 60}, 0.4}, {{100, 80}, 0}, {{0, 80}, 0}}, true});
    hatchDoc.addEntity(geo::Circle{{35, 40}, 18});
    hatchDoc.addEntity(geo::Circle{{35, 40}, 9});
    hatchDoc.addEntity(geo::Ellipse{{95, 30}, {25, 8}, 0.5, {}, {}});
    hatchDoc.addEntity(geo::LineSegment{{70, -10}, {70, 90}});
    hatchDoc.addEntity(Text{{76, 62}, 6, geo::Angle{}, "Stal S235"});
    const auto hatchLayer = hatchDoc.findLayerByName("Kreskowanie")->id;
    const auto hatchAt = [&](geo::Vec2 at, const char* pattern, double scale, double degrees = 0.0) {
        geo::Hatch h;
        h.loops = microcad::core::model::HatchBoundary{hatchDoc}.around(at).value();
        h.pattern = *geo::findHatchPattern(pattern);
        h.scale = scale;
        h.rotation = geo::Angle::fromDegrees(degrees);
        return hatchDoc.addEntity(h, hatchLayer);
    };
    hatchAt({5, 5}, "ANSI31", 1.0);
    hatchAt({75, 5}, "ANSI31", 1.0, 90.0);
    hatchAt({50, 40}, "ANSI37", 0.7);
    const auto chosenHatch = hatchAt({95, 30}, "HONEY", 0.6);
    double left = 150.0;
    double bottom = 0.0;
    for (const auto& pattern : geo::hatchPatterns()) {
        geo::Hatch h;
        h.loops = {geo::Polyline::makeRectangle({left, bottom}, {left + 36, bottom + 20})};
        h.pattern = pattern;
        hatchDoc.addEntity(h, hatchLayer);
        hatchDoc.addEntity(h.loops[0]);
        left += 40.0;
        if (left > 300.0) {
            left = 150.0;
            bottom += 24.0;
        }
    }
    microcad::ui::CanvasWidget section;
    section.setDocumentAndUndoStack(&hatchDoc, &hatchUndo);
    section.resize(1500, 560);
    section.show();
    settle();
    section.zoomExtents();
    section.setSelection(std::array{chosenHatch});
    settle();
    microcad::ui::HatchDialog hatchDialog{microcad::tools::ToolSettings{}};
    hatchDialog.show();
    panel.showSheet(hatchDoc, microcad::tools::describeSelection(hatchDoc, std::array{chosenHatch}));
    settle();
    const bool okHatches = section.grab().save(out.filePath(QStringLiteral("hatches.png")))
        && hatchDialog.grab().save(out.filePath(QStringLiteral("hatch_dialog.png")))
        && panel.grab().save(out.filePath(QStringLiteral("properties_hatch.png")));
    std::printf("hatches: %s\n", okHatches ? "ok" : "FAILED");

    // Stage 7e: splines through points, by control points, closed, cut and hatched.
    microcad::core::model::Document splineDoc;
    microcad::core::commands::UndoStack splineUndo;
    const auto fit = [](std::vector<geo::Vec2> points, bool closed) {
        return geo::Spline::throughPoints(points, closed).value();
    };
    // A shaft end with a wavy break line, hatched up to it.
    const auto wave = fit({{90, -6}, {84, 8}, {94, 22}, {86, 36}, {92, 50}}, false);
    splineDoc.addEntity(wave);
    splineDoc.addEntity(geo::LineSegment{{0, 0}, geo::intersectLineSpline({0, 0}, {1, 0}, wave).at(0)});
    splineDoc.addEntity(geo::LineSegment{{0, 44}, geo::intersectLineSpline({0, 44}, {1, 44}, wave).at(0)});
    splineDoc.addEntity(geo::LineSegment{{0, 0}, {0, 44}});
    const auto ringPoints = std::vector<geo::Vec2>{{20, 22}, {34, 34}, {52, 28}, {60, 16}, {40, 12}};
    splineDoc.addEntity(fit(ringPoints, true));
    geo::Hatch material;
    material.loops = microcad::core::model::HatchBoundary{splineDoc}.around({5, 5}).value();
    material.pattern = *geo::findHatchPattern("ANSI31");
    splineDoc.addEntity(material, splineDoc.findLayerByName("Kreskowanie")->id);
    const std::vector<geo::Vec2> shape{{110, 5}, {125, 45}, {145, -5}, {160, 40}, {185, 20}};
    const auto throughId = splineDoc.addEntity(fit(shape, false));
    splineDoc.addEntity(geo::Spline::fromControls(shape, false).value(), splineDoc.findLayerByName("Osie")->id);
    microcad::ui::CanvasWidget curves;
    curves.setDocumentAndUndoStack(&splineDoc, &splineUndo);
    curves.resize(1500, 560);
    curves.show();
    settle();
    curves.zoomExtents();
    curves.setSelection(std::array{throughId});
    settle();
    const bool okSplines = curves.grab().save(out.filePath(QStringLiteral("splines.png")));
    std::printf("splines: %s\n", okSplines ? "ok" : "FAILED");

    // Stage 7f: text styles, one row per measured font, in the frames of the model.
    microcad::core::model::Document styleTextDoc;
    microcad::core::commands::UndoStack styleTextUndo;
    double rowY = 0.0;
    const auto addStyled = [&](geo::Vec2 at, const geo::TextStyle& style, const std::string& content) {
        Text text{at, 5.0, geo::Angle{}, content};
        text.style = style;
        styleTextDoc.addEntity(geo::Polyline{
            {{text.corners()[0], 0}, {text.corners()[1], 0}, {text.corners()[2], 0}, {text.corners()[3], 0}}, true
        }, styleTextDoc.findLayerByName("Osie")->id);
        return styleTextDoc.addEntity(text);
    };
    for (const auto font : geo::measuredFonts()) {
        addStyled({0, rowY}, {std::string{font}, std::string{font}, 0.0, 1.0, {}},
                  std::string{font} + ": Zażółć gęślą jaźń Ø20 ±0,1");
        rowY -= 10.0;
    }
    addStyled({180, 0}, {"Wąski", "Arial", 0.0, 0.7, {}}, "Szerokość 0,7");
    addStyled({180, -12}, {"Pochylony", "ISOCPEUR", 0.0, 1.0, geo::Angle::fromDegrees(15.0)}, "ISO pochylone 15°");
    addStyled({180, -24}, {"W lewo", "Arial", 0.0, 1.3, geo::Angle::fromDegrees(-20.0)}, "Szerokie w lewo");
    const auto twoLines = addStyled({180, -36}, {"Pochylony", {}, 0.0, 1.0, {}}, "Dwa wiersze\nw stylu Pochylony");
    addStyled({180, -60}, {"Brak", "Czcionka, której nie ma", 0.0, 1.0, {}}, "Brak czcionki: litery Arial");
    Dimension isoDim;
    isoDim.first = {180, -90};
    isoDim.second = {240, -90};
    isoDim.linePoint = {180, -80};
    isoDim.style.name = "ISO pochylony";
    isoDim.style.textStyle.name = "Pochylony";
    isoDim.style.textHeight = 5.0;
    isoDim.style.arrowSize = 4.0;
    styleTextDoc.addEntity(isoDim);
    microcad::ui::CanvasWidget letters;
    letters.setDocumentAndUndoStack(&styleTextDoc, &styleTextUndo);
    letters.resize(1500, 900);
    letters.show();
    settle();
    letters.zoomExtents();
    letters.setSelection(std::array{twoLines});
    auto shownStyles = styleTextDoc.textStyles();
    shownStyles.current = static_cast<std::size_t>(styleTextDoc.findTextStyle("Pochylony") - styleTextDoc.textStyles().styles.data());
    styleTextDoc.setTextStyles(shownStyles);
    microcad::ui::TextStyleDialog textDialog{styleTextDoc};
    textDialog.show();
    panel.showSheet(styleTextDoc, microcad::tools::describeSelection(styleTextDoc, std::array{twoLines}));
    settle();
    const bool okTextStyles = letters.grab().save(out.filePath(QStringLiteral("text_styles.png")))
        && textDialog.grab().save(out.filePath(QStringLiteral("text_style_dialog.png")))
        && panel.grab().save(out.filePath(QStringLiteral("properties_text.png")));
    std::printf("text styles: %s\n", okTextStyles ? "ok" : "FAILED");

    // Stage 8a: a floor plan and a flange, all of it from blocks.
    namespace model = microcad::core::model;
    model::Document blockDoc;
    microcad::core::commands::UndoStack blockUndo;
    const auto part = [](model::EntityGeometry geometry, model::LayerId layer = model::LayerId{1},
                         model::ColorRgb color = model::ColorRgb::fromByLayer()) {
        model::Entity entity;
        entity.geometry = std::move(geometry);
        entity.layerId = layer;
        entity.color = color;
        return entity;
    };
    const auto doors = blockDoc.addLayer("Drzwi", model::ColorRgb{255, 180, 60});
    const auto furniture = blockDoc.addLayer("Meble", model::ColorRgb{120, 200, 255});
    const auto axes = blockDoc.findLayerByName("Osie")->id;
    Dimension doorDim;
    doorDim.first = {0, 0};
    doorDim.second = {90, 0};
    doorDim.linePoint = {45, -25};
    auto planStyles = blockDoc.dimensionStyles();
    planStyles.styles[0].scale = 4.0;
    blockDoc.setDimensionStyles(planStyles);
    blockDoc.defineBlock(model::makeBlock("Drzwi 90", {}, {
        part(geo::LineSegment{{0, 0}, {0, 90}}),
        part(geo::Arc{{0, 0}, 90, {}, geo::Angle::fromDegrees(90)}),
        part(doorDim, blockDoc.findLayerByName("Wymiary")->id),
    }));
    blockDoc.defineBlock(model::makeBlock("Krzesło", {}, {
        part(geo::Polyline{{{{-22, -20}, 0}, {{22, -20}, 0}, {{22, 20}, 0.5}, {{-22, 20}, 0}}, true}),
    }));
    geo::Hatch tableTop;
    tableTop.pattern = *geo::findHatchPattern("ANSI31");
    tableTop.scale = 5.0;
    tableTop.loops = {geo::Polyline{{{{60, 0}, 1.0}, {{-60, 0}, 1.0}}, true}};
    std::vector<model::Entity> set{part(geo::Circle{{0, 0}, 60}), part(tableTop, blockDoc.findLayerByName("Kreskowanie")->id)};
    for (int i = 0; i < 6; ++i) {
        const auto angle = geo::Angle::fromDegrees(60.0 * i);
        set.push_back(part(model::Insert{
            blockDoc.findBlock("Krzesło"), geo::Vec2::fromPolar(88, angle), 1, 1, angle - geo::Angle::fromDegrees(90)
        }, model::LayerId{1}, model::ColorRgb::fromByBlock()));
    }
    set.push_back(part(Text{{0, 0}, 14, {}, "Stół", geo::TextAlignH::Center, geo::TextAlignV::Middle}));
    blockDoc.defineBlock(model::makeBlock("Stół z krzesłami", {}, set));
    std::vector<model::Entity> flange{part(geo::Circle{{0, 0}, 50}), part(geo::Circle{{0, 0}, 20})};
    for (int i = 0; i < 8; ++i) {
        flange.push_back(part(geo::Circle{geo::Vec2::fromPolar(36, geo::Angle::fromDegrees(45.0 * i)), 5}));
    }
    flange.push_back(part(geo::LineSegment{{-58, 0}, {58, 0}}, axes));
    flange.push_back(part(geo::LineSegment{{0, -58}, {0, 58}}, axes));
    blockDoc.defineBlock(model::makeBlock("Kołnierz DN50", {}, flange));
    const auto put = [&](const char* name, geo::Vec2 at, double sx, double sy, double degrees, model::LayerId layer,
                         std::optional<model::ColorRgb> color = std::nullopt) {
        return blockDoc.addEntity(
            model::Insert{blockDoc.findBlock(name), at, sx, sy, geo::Angle::fromDegrees(degrees)}, layer, color
        );
    };
    blockDoc.addEntity(geo::Polyline{{{{90, 0}, 0}, {{700, 0}, 0}, {{700, 400}, 0}, {{0, 400}, 0}, {{0, 0}, 0}}, false});
    put("Drzwi 90", {0, 0}, 1, 1, 0, doors);
    put("Drzwi 90", {700, 300}, 1, -1, 180, doors);
    put("Stół z krzesłami", {200, 250}, 1, 1, 0, furniture);
    put("Stół z krzesłami", {470, 220}, 1.5, 0.8, 0, furniture, model::ColorRgb{255, 120, 160});
    put("Kołnierz DN50", {850, 330}, 1.6, 1.6, 0, model::LayerId{1});
    put("Kołnierz DN50", {850, 120}, 1.6, 0.6, 20, model::LayerId{1});
    const auto chosenInsert = put("Drzwi 90", {240, 0}, 0.7, 0.7, 0, doors);
    microcad::ui::CanvasWidget plan;
    plan.setDocumentAndUndoStack(&blockDoc, &blockUndo);
    plan.resize(1500, 800);
    plan.show();
    settle();
    plan.zoomExtents();
    plan.setSelection(std::array{chosenInsert});
    settle();
    microcad::tools::ToolSettings insertSettings;
    insertSettings.insertBlock = "Stół z krzesłami";
    microcad::ui::InsertBlockDialog insertDialog{
        blockDoc.blocks(), insertSettings,
        [&](const model::BlockPtr& block, const QSize& size) { return plan.blockPreview(block, size, 1.0); }
    };
    insertDialog.show();
    panel.showSheet(blockDoc, microcad::tools::describeSelection(blockDoc, std::array{chosenInsert}));
    settle();
    const bool okBlocks = plan.grab().save(out.filePath(QStringLiteral("blocks.png")))
        && insertDialog.grab().save(out.filePath(QStringLiteral("insert_dialog.png")))
        && panel.grab().save(out.filePath(QStringLiteral("properties_block.png")));
    std::printf("blocks: %s\n", okBlocks ? "ok" : "FAILED");

    // Block attributes: two labelled rooms and a third waiting for its number.
    model::Document labelDoc;
    microcad::core::commands::UndoStack labelUndo;
    const auto attribute = [&](const char* tag, const char* prompt, const char* value, geo::Vec2 at, double height) {
        geo::Text text{at, height, {}, tag, geo::TextAlignH::Center, geo::TextAlignV::Middle};
        text.attribute = geo::AttributeDefinition{prompt, value, false};
        return text;
    };
    labelDoc.defineBlock(model::makeBlock("Pokój", {}, {
        part(geo::Circle{{0, 12}, 10}), part(attribute("NUMER", "Numer pomieszczenia", "", {0, 12}, 6)),
        part(attribute("FUNKCJA", "Funkcja", "Biuro", {0, -6}, 5)), part(attribute("POLE", "Powierzchnia", "", {0, -15}, 4)),
    }));
    const auto labelBlock = labelDoc.findBlock("Pokój");
    labelDoc.addEntity(geo::Polyline::makeRectangle({0, 0}, {240, 80}));
    for (const double x : {80.0, 160.0}) {
        labelDoc.addEntity(geo::LineSegment{{x, 0}, {x, 80}});
    }
    const auto roomLabel = labelDoc.addEntity(model::Insert{
        labelBlock, {40, 40}, 1, 1, {}, {{"NUMER", "1.01"}, {"FUNKCJA", "Kuchnia"}, {"POLE", "12,4 m²"}}
    });
    labelDoc.addEntity(model::Insert{labelBlock, {120, 40}, 1, 1, {}, {{"NUMER", "1.02"}, {"POLE", "18,0 m²"}}});
    double definitionX = 270; // what DEFATR draws, before BLOK
    for (const auto* definition : model::attributesOf(*labelBlock)) {
        auto text = *definition;
        text.position += geo::Vec2{definitionX, 40};
        labelDoc.addEntity(text);
    }
    microcad::ui::CanvasWidget labels;
    labels.setDocumentAndUndoStack(&labelDoc, &labelUndo);
    labels.resize(1200, 420);
    labels.show();
    settle();
    labels.zoomExtents();
    labels.toolSettings().insertBlock = "Pokój";
    labels.startDrawTool(microcad::tools::ToolKind::InsertBlock);
    labels.submitToolInput(QStringLiteral("200,40"));
    for (const QChar c : QStringLiteral("1.03")) {
        QKeyEvent key{QEvent::KeyPress, 0, Qt::NoModifier, QString{c}};
        QCoreApplication::sendEvent(&labels, &key);
    }
    panel.showSheet(labelDoc, microcad::tools::describeSelection(labelDoc, std::array{roomLabel}));
    settle();
    const bool okLabels = labels.grab().save(out.filePath(QStringLiteral("attributes.png")))
        && panel.grab().save(out.filePath(QStringLiteral("properties_attributes.png")));
    std::printf("attributes: %s\n", okLabels ? "ok" : "FAILED");

    // Stage 8b: the same plan on an A3 sheet with a detail, a title and a dimension.
    auto planLayout = blockDoc.makeLayout();
    planLayout.name = "Rzut parteru";
    planLayout.width = 420.0;
    planLayout.height = 297.0;
    blockUndo.executeAndPush(microcad::core::commands::addLayout(blockDoc, planLayout), blockDoc);
    plan.showSpace(planLayout.id);
    {
        const auto whole = blockDoc.entities().back();
        auto frame = whole;
        auto& view = std::get<model::SheetView>(frame.geometry);
        view.center = {150.0, 170.0};
        view.width = 260.0;
        view.height = 220.0;
        view = view.showing(blockDoc.computeExtents(model::SpaceId::model()));
        blockUndo.executeAndPush(
            std::make_unique<microcad::core::commands::ModifyEntitiesCommand>(
                std::vector{whole}, std::vector{frame}, "Rzutnia"
            ),
            blockDoc
        );
        blockDoc.addEntity(model::SheetView{{350.0, 200.0}, 110.0, 110.0, {850.0, 330.0}, 0.5});
        blockDoc.addEntity(geo::Polyline::makeRectangle({10.0, 10.0}, {410.0, 287.0}));
        blockDoc.addEntity(geo::Text{{20.0, 25.0}, 8.0, {}, "Rzut parteru  1:10   ·   MicroCAD"});
        blockDoc.addEntity(geo::Text{{298.0, 135.0}, 5.0, {}, "Kołnierz DN50  1:2"});
        // Measured through the view of the whole plan.
        const auto seen = std::get<model::SheetView>(frame.geometry);
        const auto box = blockDoc.computeExtents(model::SpaceId::model());
        geo::Dimension wide;
        wide.first = seen.toSheet(box.min);
        wide.second = seen.toSheet({box.max.x, box.min.y});
        wide.linePoint = wide.first - geo::Vec2{0.0, 12.0};
        wide.viewFactor = 1.0 / seen.scale;
        blockDoc.addEntity(wide);
    }
    plan.clearSelection();
    settle();
    bool okLayouts = plan.grab().save(out.filePath(QStringLiteral("layout.png")));
    plan.enterSheetView(blockDoc.entities()[blockDoc.entityCount() - 5].id);
    settle();
    okLayouts = plan.grab().save(out.filePath(QStringLiteral("layout_view.png"))) && okLayouts;
    plan.leaveSheetView();
    microcad::ui::PlotDialog plotDialog{blockDoc, planLayout, false, true};
    plotDialog.show();
    microcad::ui::PlotDialog modelPlot{blockDoc, model::Layout{}, true, true};
    modelPlot.show();
    microcad::ui::PageSetupDialog pageSetup{planLayout, {}};
    pageSetup.show();
    settle();
    okLayouts = plotDialog.grab().save(out.filePath(QStringLiteral("plot_layout.png"))) && okLayouts;
    okLayouts = modelPlot.grab().save(out.filePath(QStringLiteral("plot_model.png"))) && okLayouts;
    okLayouts = pageSetup.grab().save(out.filePath(QStringLiteral("page_setup.png"))) && okLayouts;
    okLayouts = microcad::ui::writePdf(
        out.filePath(QStringLiteral("layout.pdf")), blockDoc, {planLayout, std::nullopt}
    ).has_value() && okLayouts;
    microcad::ui::MainWindow layoutWindow;
    layoutWindow.resize(1500, 850);
    layoutWindow.show();
    QMetaObject::invokeMethod(&layoutWindow, "onCommandSubmitted", Q_ARG(QString, QStringLiteral("NOWY")));
    settle();
    for (int i = 0; i < 2; ++i) {
        layoutWindow.findChild<QToolButton*>(QStringLiteral("addLayoutTab"))->click();
    }
    settle();
    okLayouts = layoutWindow.grab().save(out.filePath(QStringLiteral("layout_window.png"))) && okLayouts;
    microcad::ui::AboutDialog about;
    about.show();
    settle();
    okLayouts = about.grab().save(out.filePath(QStringLiteral("about.png"))) && okLayouts;

    // The dimensions and the axes frozen in the detail only, and the list then.
    {
        auto detail = blockDoc.entities()[blockDoc.entityCount() - 5];
        const auto pipes = blockDoc.addLayer("Rury", {0xe0, 0x50, 0x50});
        blockDoc.setCurrentSpace(model::SpaceId::model());
        blockDoc.addEntity(geo::LineSegment{{700.0, 330.0}, {1000.0, 330.0}}, pipes);
        blockDoc.addEntity(geo::Circle{{850.0, 330.0}, 60.0}, pipes);
        blockDoc.setCurrentSpace(planLayout.id);
        std::get<model::SheetView>(detail.geometry).frozenLayers = {pipes};
        blockDoc.updateEntity(detail);
        plan.syncWithDocument();
        settle();
        okLayouts = plan.grab().save(out.filePath(QStringLiteral("layout_frozen.png"))) && okLayouts;
        microcad::ui::LayerCombo combo;
        combo.setFixedWidth(272);
        combo.setLayers(blockDoc.layers(), blockDoc.activeLayerId(), std::vector{pipes});
        combo.showPopup();
        settle();
        okLayouts = combo.view()->parentWidget()->grab().save(out.filePath(QStringLiteral("layer_list_view.png"))) && okLayouts;
        combo.hidePopup();
    }
    std::printf("layouts: %s\n", okLayouts ? "ok" : "FAILED");

    // Changing objects: previews of SZYK (around a point, in a grid) and ROZCIĄGNIJ.
    bool okChange = true;
    {
        model::Document doc;
        microcad::core::commands::UndoStack undo;
        geo::Polyline slot = geo::Polyline::makeRectangle({60.0, -6.0}, {90.0, 6.0});
        const auto slotId = doc.addEntity(slot);
        doc.addEntity(geo::Circle{{0.0, 0.0}, 100.0});
        doc.addEntity(geo::Circle{{0.0, 0.0}, 30.0});
        microcad::ui::CanvasWidget view;
        view.setDocumentAndUndoStack(&doc, &undo);
        view.resize(900, 600);
        view.show();
        settle();
        view.zoomExtents();
        const auto hover = [&](const geo::Vec2& world) {
            const QPointF at = view.worldToScreen(world);
            QMouseEvent move{QEvent::MouseMove, at, view.mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier};
            QApplication::sendEvent(&view, &move);
            settle();
        };
        const auto type = [&](std::initializer_list<const char*> lines) {
            for (const char* line : lines) {
                view.submitToolInput(QString::fromUtf8(line));
            }
        };
        view.setSelection(std::array{slotId});
        view.startDrawTool(microcad::tools::ToolKind::Array);
        type({"K", "0,0", "8"});
        settle();
        okChange = view.grab().save(out.filePath(QStringLiteral("array_polar.png"))) && okChange;
        view.cancelActiveTool();
        view.startDrawTool(microcad::tools::ToolKind::Array);
        type({"P", "3", "4"});
        hover({95.0, 14.0});
        okChange = view.grab().save(out.filePath(QStringLiteral("array_grid.png"))) && okChange;
        view.cancelActiveTool();
        view.clearSelection();
        view.startDrawTool(microcad::tools::ToolKind::Stretch);
        type({"75,-15", "110,15", "90,0"});
        hover({130.0, 20.0});
        okChange = view.grab().save(out.filePath(QStringLiteral("stretch.png"))) && okChange;
    }
    std::printf("change tools: %s\n", okChange ? "ok" : "FAILED");

    // Gradients: the five shapes centred and off centre, one around an island,
    // one selected; the dialog and the palette.
    bool okGradient = true;
    {
        model::Document doc;
        microcad::core::commands::UndoStack undo;
        const auto add = [&](std::vector<geo::Polyline> loops, geo::HatchGradient gradient, double degrees) {
            geo::Hatch h;
            h.loops = std::move(loops);
            h.gradient = gradient;
            h.rotation = geo::Angle::fromDegrees(degrees);
            doc.addEntity(h.loops[0]);
            return doc.addEntity(h);
        };
        for (int i = 0; i < 5; ++i) {
            for (const bool centered : {true, false}) {
                const geo::Vec2 at{30.0 * i, centered ? 30.0 : 0.0};
                add({geo::Polyline::makeRectangle(at, at + geo::Vec2{26.0, 26.0})},
                    {static_cast<geo::GradientShape>(i), {0, 102, 204}, {255, 255, 255}, centered}, 0.0);
            }
        }
        const auto ring = add(
            {geo::Polyline::makeRectangle({0.0, 62.0}, {70.0, 90.0}), *model::boundaryCurve(geo::Circle{{35.0, 76.0}, 9.0})},
            {geo::GradientShape::Linear, {190, 40, 30}, {250, 210, 60}, true}, 30.0
        );
        const auto chosen = add(
            {*model::boundaryCurve(geo::Ellipse{{110.0, 76.0}, {34.0, 0.0}, 0.4})},
            {geo::GradientShape::Cylinder, {60, 70, 80}, {225, 230, 235}, true}, 90.0
        );
        microcad::ui::CanvasWidget view;
        view.setDocumentAndUndoStack(&doc, &undo);
        view.resize(1000, 640);
        view.show();
        view.zoomExtents();
        settle();
        okGradient = view.grab().save(out.filePath(QStringLiteral("gradients.png")));
        const QPointF inside = view.worldToScreen({95.0, 78.0});
        for (const auto kind : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent click{kind, inside, inside, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
            QApplication::sendEvent(&view, &click);
        }
        okGradient = okGradient && std::ranges::equal(view.selectedEntityIds(), std::array{chosen});
        settle();
        okGradient = view.grab().save(out.filePath(QStringLiteral("gradient_selected.png"))) && okGradient;
        microcad::ui::GradientDialog dialog{microcad::tools::ToolSettings{}};
        dialog.show();
        panel.showSheet(doc, microcad::tools::describeSelection(doc, std::array{ring}));
        settle();
        okGradient = dialog.grab().save(out.filePath(QStringLiteral("gradient_dialog.png")))
            && panel.grab().save(out.filePath(QStringLiteral("properties_gradient.png"))) && okGradient;
    }
    std::printf("gradients: %s\n", okGradient ? "ok" : "FAILED");

    // ODSUNIĘCIE of polylines with arcs, both ways and more than once.
    bool okOffset = true;
    {
        namespace geo = microcad::core::geometry;
        model::Document doc;
        microcad::core::commands::UndoStack undo;
        microcad::ui::CanvasWidget view;
        view.setDocumentAndUndoStack(&doc, &undo);
        view.resize(1000, 640);
        view.show();
        settle();
        const geo::Polyline slot{{{{0, 0}, 0.0}, {{40, 0}, 1.0}, {{40, 20}, 0.0}, {{0, 20}, 1.0}}, true};
        const geo::Polyline bone{
            {{{90, 0}, 0.0}, {{110, 0}, -0.5}, {{130, 0}, 0.0}, {{150, 0}, 0.0}, {{150, 24}, 0.0}, {{130, 24}, -0.5},
             {{110, 24}, 0.0}, {{90, 24}, 0.0}},
            true
        };
        const geo::Polyline wire{{{{0, -50}, 0.0}, {{40, -50}, 0.5}, {{60, -30}, 0.0}, {{100, -30}, -0.4}, {{120, -50}, 0.0}, {{150, -50}, 0.0}}, false};
        for (const auto& [line, inside, outside] :
             {std::tuple{slot, geo::Vec2{20, 10}, geo::Vec2{20, -30}}, std::tuple{bone, geo::Vec2{95, 5}, geo::Vec2{85, 10}},
              std::tuple{wire, geo::Vec2{5, -40}, geo::Vec2{5, -60}}}) {
            doc.addEntity(line);
            for (const double distance : {3.0, 6.0}) {
                for (const auto& side : {inside, outside}) {
                    auto made = model::offsetObject(line, distance, side);
                    okOffset = okOffset && !made.empty();
                    for (auto& part : made) {
                        doc.addEntity(std::move(part));
                    }
                }
            }
        }
        view.syncWithDocument();
        view.zoomExtents();
        settle();
        okOffset = view.grab().save(out.filePath(QStringLiteral("polyline_offset.png"))) && okOffset;
    }
    std::printf("offset: %s\n", okOffset ? "ok" : "FAILED");

    // Construction lines: solid, dashed, a ray and one trimmed, with the tool at work.
    bool okEndless = true;
    {
        namespace geo = microcad::core::geometry;
        using microcad::tools::ToolKind;
        model::Document doc;
        microcad::core::commands::UndoStack undo;
        microcad::ui::CanvasWidget view;
        view.setDocumentAndUndoStack(&doc, &undo);
        view.resize(1000, 640);
        view.show();
        doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {120, 70}));
        doc.addEntity(geo::Circle{{60, 35}, 20});
        view.syncWithDocument();
        view.zoomExtents();
        settle();
        const auto axes = model::LayerId{3};
        doc.addEntity(geo::ConstructionLine{{60, 35}, {1, 0}, false}, axes);
        doc.addEntity(geo::ConstructionLine{{60, 35}, {0, 1}, false}, axes);
        doc.addEntity(geo::ConstructionLine{{120, 70}, {0.8, 0.6}, true});
        const auto cut = doc.addEntity(geo::ConstructionLine{{0, 0}, {0.6, 0.8}, false});
        view.syncWithDocument();
        view.zoomExtents(); // as before
        settle();
        const auto move = [&](geo::Vec2 world, bool press) {
            const QPointF at = view.worldToScreen(world);
            QMouseEvent hover{QEvent::MouseMove, at, at, Qt::NoButton, Qt::NoButton, Qt::NoModifier};
            QApplication::sendEvent(&view, &hover);
            for (const auto kind : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                if (press) {
                    QMouseEvent event{kind, at, at, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
                    QApplication::sendEvent(&view, &event);
                }
            }
        };
        view.startDrawTool(ToolKind::Trim);
        move({-9.0, -12.0}, true);
        view.cancelActiveTool();
        okEndless = std::get<geo::ConstructionLine>(doc.findEntity(cut)->geometry).ray;
        view.startDrawTool(ToolKind::ConstructionLine);
        view.submitToolInput(QStringLiteral("0,70"));
        move({37.0, 20.0}, false);
        settle();
        okEndless = view.grab().save(out.filePath(QStringLiteral("construction_lines.png"))) && okEndless;
    }
    std::printf("construction lines: %s\n", okEndless ? "ok" : "FAILED");

    // Measuring: points along a curve, LISTA on the command line and the area of a shape being pointed out.
    bool okMeasure = true;
    {
        namespace geo = microcad::core::geometry;
        using microcad::tools::ToolKind;
        model::Document drawing;
        drawing.addEntity(geo::Ellipse{.center = {30, 30}, .majorAxis = {30, 0}, .ratio = 0.6});
        const auto wave = geo::Spline::throughPoints(
            std::vector<geo::Vec2>{{70, 10}, {90, 45}, {115, 15}, {140, 50}}, false
        );
        drawing.addEntity(*wave);
        const QString file = out.filePath(QStringLiteral("measure.mcad"));
        okMeasure = microcad::ui::saveDrawing(drawing, microcad::ui::toPath(file)).has_value();
        microcad::ui::MainWindow window;
        window.resize(1280, 800);
        window.show();
        okMeasure = window.openDrawingFile(file) && okMeasure;
        auto* canvas = window.findChild<microcad::ui::CanvasWidget*>();
        settle();
        canvas->zoomExtents();
        const auto move = [&](geo::Vec2 world, bool press) {
            const QPointF at = canvas->worldToScreen(world);
            QMouseEvent hover{QEvent::MouseMove, at, at, Qt::NoButton, Qt::NoButton, Qt::NoModifier};
            QApplication::sendEvent(canvas, &hover);
            for (const auto kind : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                if (press) {
                    QMouseEvent event{kind, at, at, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
                    QApplication::sendEvent(canvas, &event);
                }
            }
        };
        for (const auto& [kind, at, value] : {
                 std::tuple{ToolKind::Divide, geo::Vec2{60, 30}, "12"}, std::tuple{ToolKind::Measure, geo::Vec2{70, 10}, "10"}
             }) {
            canvas->startDrawTool(kind);
            move(at, true);
            okMeasure = canvas->submitToolInput(QString::fromLatin1(value)) && okMeasure;
        }
        move({60, 30}, true);
        canvas->startDrawTool(ToolKind::List);
        canvas->clearSelection();
        canvas->startDrawTool(ToolKind::Area);
        for (const char* corner : {"95,42", "125,42", "125,62"}) {
            okMeasure = canvas->submitToolInput(QString::fromLatin1(corner)) && okMeasure;
        }
        move({100, 62}, false);
        settle();
        okMeasure = window.grab().save(out.filePath(QStringLiteral("measure.png"))) && okMeasure;
        auto* listing = window.findChild<QDialog*>(QStringLiteral("listing"));
        okMeasure = listing != nullptr && listing->grab().save(out.filePath(QStringLiteral("listing.png"))) && okMeasure;
        canvas->cancelActiveTool();
        canvas->selectAll();
        canvas->eraseSelection();
        for (const std::vector<const char*>& steps : std::vector<std::vector<const char*>>{
                 {"0,60", "0,75", "10,90.6", "20,106.2", "32,116"}, {"0,75", "60,75"}, {"10,90.6", "60,90.6"},
                 {"20,106.2", "60,106.2"}, {"60,60", "60,118"}}) {
            canvas->startDrawTool(ToolKind::Polyline);
            for (const char* step : steps) {
                okMeasure = canvas->submitToolInput(QString::fromLatin1(step)) && okMeasure;
            }
            canvas->finishActiveTool();
        }
        canvas->zoomExtents();
        canvas->startDrawTool(ToolKind::MeasureGeometry);
        okMeasure = canvas->submitToolInput(QStringLiteral("s")) && okMeasure;
        move({28, 85}, false);
        settle();
        okMeasure = window.grab().save(out.filePath(QStringLiteral("measure_quick.png"))) && okMeasure;
        QFile::remove(file);
    }
    std::printf("measure: %s\n", okMeasure ? "ok" : "FAILED");

    // OBWIEDNIA: the area under the cursor, one taken as polylines before.
    bool okBoundary = true;
    {
        namespace geo = microcad::core::geometry;
        model::Document doc;
        microcad::core::commands::UndoStack undo;
        microcad::ui::CanvasWidget view;
        view.setDocumentAndUndoStack(&doc, &undo);
        view.resize(1000, 640);
        view.show();
        const auto thin = model::LayerId{3};
        doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {120, 70}), thin);
        doc.addEntity(geo::Circle{{30, 35}, 12}, thin);
        doc.addEntity(geo::LineSegment{{60, -8}, {60, 78}}, thin);
        doc.addEntity(geo::Circle{{120, 35}, 25}, thin);
        view.syncWithDocument();
        view.zoomExtents();
        settle();
        view.startDrawTool(microcad::tools::ToolKind::Boundary);
        const auto move = [&](geo::Vec2 world, bool press) {
            const QPointF at = view.worldToScreen(world);
            QMouseEvent hover{QEvent::MouseMove, at, at, Qt::NoButton, Qt::NoButton, Qt::NoModifier};
            QApplication::sendEvent(&view, &hover);
            for (const auto kind : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                if (press) {
                    QMouseEvent event{kind, at, at, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
                    QApplication::sendEvent(&view, &event);
                }
            }
        };
        move({10.0, 10.0}, true);
        okBoundary = doc.entityCount() == 6;
        move({80.0, 35.0}, false);
        settle();
        okBoundary = view.grab().save(out.filePath(QStringLiteral("boundary.png"))) && okBoundary;
    }
    std::printf("boundary: %s\n", okBoundary ? "ok" : "FAILED");

    // The same three objects twice; on the right the hatch and then the
    // thick line are brought to the front.
    bool okOrder = true;
    {
        namespace geo = microcad::core::geometry;
        using microcad::tools::ToolKind;
        microcad::core::model::Document doc;
        microcad::core::commands::UndoStack undo;
        microcad::ui::CanvasWidget view;
        view.resize(1000, 480);
        view.setDocumentAndUndoStack(&doc, &undo);
        view.show();
        const auto blue = microcad::core::model::ColorRgb{0x35, 0x74, 0xf0};
        const microcad::core::model::LayerId layer{1};
        std::vector<microcad::core::model::EntityId> last;
        for (const double x : {0.0, 60.0}) {
            last.clear();
            geo::Hatch fill;
            fill.loops.push_back(geo::Polyline::makeRectangle({x + 10, 10}, {x + 40, 30}));
            const microcad::core::model::Lineweight thick{211};
            last.push_back(doc.addEntity(geo::LineSegment{{x, 20}, {x + 50, 20}}, layer, microcad::core::model::ColorRgb{0xf0, 0xa0, 0x30}, {}, thick));
            last.push_back(doc.addEntity(geo::Circle{{x + 25, 20}, 14}, layer, microcad::core::model::ColorRgb{0xff, 0xff, 0xff}, {}, thick));
            last.push_back(doc.addEntity(fill, layer, blue));
        }
        view.syncWithDocument();
        view.zoomExtents();
        for (const std::size_t i : {std::size_t{2}, std::size_t{0}}) {
            view.setSelection(std::vector{last[i]});
            view.startDrawTool(ToolKind::BringToFront);
        }
        okOrder = undo.canUndo() && view.activeDrawTool() == ToolKind::None;
        settle();
        okOrder = view.grab().save(out.filePath(QStringLiteral("draworder.png"))) && okOrder;
    }
    std::printf("draw order: %s\n", okOrder ? "ok" : "FAILED");

    // The layer menu, and a plan with the layers of the walls and the door
    // isolated.
    bool okLayers = true;
    {
        namespace geo = microcad::core::geometry;
        using microcad::tools::ToolKind;
        microcad::core::model::Document doc;
        microcad::core::commands::UndoStack undo;
        microcad::ui::CanvasWidget view;
        view.resize(900, 480);
        view.setDocumentAndUndoStack(&doc, &undo);
        view.show();
        const auto walls = doc.addLayer("Ściany", {0x35, 0x74, 0xf0});
        const auto doors = doc.addLayer("Drzwi", {0xf0, 0xa0, 0x30});
        const auto axes = doc.addLayer("Osie", {0xe0, 0x50, 0x50});
        std::vector<microcad::core::model::EntityId> picked;
        picked.push_back(doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {80, 40}), walls));
        doc.addEntity(geo::Polyline::makeRectangle({3, 3}, {77, 37}), walls);
        picked.push_back(doc.addEntity(geo::LineSegment{{30, 3}, {30, 13}}, doors));
        doc.addEntity(geo::LineSegment{{-10, 20}, {90, 20}}, axes);
        doc.addEntity(geo::LineSegment{{40, -10}, {40, 50}}, axes);
        view.syncWithDocument();
        view.zoomExtents();
        settle();
        const auto before = view.grab();
        view.setSelection(picked);
        view.startDrawTool(ToolKind::LayerIsolate);
        okLayers = undo.canUndo() && !doc.findLayer(axes)->visible && doc.findLayer(doors)->visible;
        settle();
        const auto after = view.grab();
        QImage both{before.width(), before.height() * 2 + 10, QImage::Format_RGB32};
        both.fill(Qt::white);
        both.setDevicePixelRatio(before.devicePixelRatio()); // else thin lines get lost
        {
            QPainter painter{&both};
            painter.drawPixmap(0, 0, before);
            painter.drawPixmap(QPointF{0.0, (before.height() + 10) / before.devicePixelRatio()}, after);
        }
        okLayers = both.save(out.filePath(QStringLiteral("layer_isolate.png"))) && okLayers;
        view.clearSelection();
        microcad::ui::LayerWalkDialog walk{doc, [&](const auto& layers) { view.walkLayers(layers); }};
        walk.show();
        settle();
        okLayers = walk.grab().save(out.filePath(QStringLiteral("layer_walk.png"))) && okLayers;
        view.walkLayers(std::nullopt);
        auto lockedAxes = *doc.findLayer(axes);
        lockedAxes.locked = true;
        lockedAxes.visible = true;
        lockedAxes.frozen = false;
        doc.updateLayer(lockedAxes);
        view.syncWithDocument();
        settle();
        okLayers = view.grab().save(out.filePath(QStringLiteral("layer_locked.png"))) && okLayers;
        auto plain = microcad::core::model::captureLayerState(doc, "Tylko ściany", "Bez osi i drzwi");
        for (auto& layer : plain.layers) {
            layer.visible = layer.id == walls;
        }
        doc.setLayerStates({microcad::core::model::captureLayerState(doc, "Do wydruku", "Wszystkie warstwy"), plain});
        microcad::ui::LayerStateDialog states{doc};
        states.show();
        settle();
        okLayers = states.grab().save(out.filePath(QStringLiteral("layer_states.png"))) && okLayers;

        microcad::ui::MainWindow window;
        QMenu* menu = nullptr;
        for (auto* candidate : window.findChildren<QMenu*>()) {
            if (candidate->title().contains(QStringLiteral("obróbki warstwy"))) {
                menu = candidate;
            }
        }
        okLayers = menu != nullptr && menu->grab().save(out.filePath(QStringLiteral("layer_menu.png"))) && okLayers;
        // The open list of layers in the toolbar.
        microcad::core::model::Document many;
        int number = 0;
        for (const char* name : {"Drzewo", "Latarnia", "Maszt oświetleniowy", "Plac zabaw", "Profil terenu",
                                 "Punkty wysokościowe", "Siatka triangulacyjna", "Warstwica ciągła"}) {
            const auto id = many.addLayer(name, {static_cast<std::uint8_t>(number * 30), 0xa0, 0x50});
            auto layer = *many.findLayer(id);
            layer.visible = number % 3 != 0;
            layer.frozen = number % 4 == 1;
            layer.locked = number % 5 == 2;
            many.updateLayer(layer);
            ++number;
        }
        microcad::ui::LayerCombo combo;
        combo.setFixedWidth(250);
        combo.setLayers(many.layers(), many.activeLayerId());
        combo.show();
        combo.showPopup();
        settle();
        const auto closed = combo.grab();
        const auto list = combo.view()->parentWidget()->grab();
        QPixmap together{std::max(closed.width(), list.width()), closed.height() + list.height()};
        together.fill(Qt::black);
        {
            auto top = closed;
            auto below = list;
            top.setDevicePixelRatio(1.0);
            below.setDevicePixelRatio(1.0);
            QPainter painter{&together};
            painter.drawPixmap(0, 0, top);
            painter.drawPixmap(0, top.height(), below);
        }
        combo.hidePopup();
        okLayers = together.save(out.filePath(QStringLiteral("layer_list.png"))) && okLayers;
    }
    std::printf("layers: %s\n", okLayers ? "ok" : "FAILED");

    // Regions: a flange made with the tools from circles and rectangles, its
    // hatch and the palette.
    bool okRegions = true;
    {
        using microcad::tools::ToolKind;
        model::Document doc;
        microcad::core::commands::UndoStack undo;
        microcad::ui::CanvasWidget view;
        view.setDocumentAndUndoStack(&doc, &undo);
        view.resize(1000, 640);
        view.show();
        doc.addEntity(geo::Circle{{0.0, 0.0}, 30.0});
        doc.addEntity(geo::Polyline::makeRectangle({-50.0, -12.0}, {50.0, 12.0}));
        view.selectAll();
        view.startDrawTool(ToolKind::UniteRegions);
        for (const geo::Circle& hole : {geo::Circle{{0.0, 0.0}, 14.0}, geo::Circle{{-40.0, 0.0}, 5.0}, geo::Circle{{40.0, 0.0}, 5.0}}) {
            doc.addEntity(hole);
        }
        view.syncWithDocument();
        view.zoomExtents();
        settle();
        const auto click = [&](geo::Vec2 world) {
            const QPointF at = view.worldToScreen(world);
            for (const auto kind : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                QMouseEvent event{kind, at, at, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
                QApplication::sendEvent(&view, &event);
            }
        };
        click({-50.0, 5.0});
        view.startDrawTool(ToolKind::SubtractRegions);
        click({0.0, 14.0});
        click({-40.0, 5.0});
        click({40.0, 5.0});
        settle();
        okRegions = view.grab().save(out.filePath(QStringLiteral("region_picking.png")));
        QKeyEvent enter{QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier};
        view.handleDynamicKeyPress(&enter);
        okRegions = okRegions && doc.entityCount() == 1;
        const auto plate = doc.entities().front().id;
        view.startDrawTool(ToolKind::Hatch);
        view.submitToolInput(QStringLiteral("0,20"));
        view.cancelActiveTool();
        click({-50.0, 5.0});
        settle();
        okRegions = view.grab().save(out.filePath(QStringLiteral("regions.png"))) && okRegions;
        panel.showSheet(doc, microcad::tools::describeSelection(doc, std::array{plate}));
        settle();
        okRegions = panel.grab().save(out.filePath(QStringLiteral("properties_region.png"))) && okRegions;
    }
    std::printf("regions: %s\n", okRegions ? "ok" : "FAILED");

    // Dimensions and hatches that follow: the same tools, then ROZCIĄGNIJ of
    // the right half of the plan and an edit of the window opening.
    bool okLinked = true;
    {
        model::Document doc;
        microcad::core::commands::UndoStack undo;
        doc.addEntity(geo::Polyline::makeRectangle({0.0, 0.0}, {100.0, 60.0}));
        doc.addEntity(geo::LineSegment{{40.0, 0.0}, {40.0, 60.0}});
        doc.addEntity(geo::Ellipse{{20.0, 30.0}, {12.0, 0.0}, 0.6});
        doc.addEntity(geo::Circle{{75.0, 30.0}, 12.0});
        microcad::ui::CanvasWidget view;
        view.setDocumentAndUndoStack(&doc, &undo);
        view.resize(900, 600);
        view.show();
        settle();
        const auto type = [&](std::initializer_list<const char*> lines) {
            for (const char* line : lines) {
                view.submitToolInput(QString::fromUtf8(line));
            }
        };
        using microcad::tools::ToolKind;
        view.startDrawTool(ToolKind::Hatch);
        type({"5,5"});
        view.cancelActiveTool();
        view.startDrawTool(ToolKind::DimLinear);
        type({"0,60", "40,60", "40,72"});
        view.startDrawTool(ToolKind::DimLinear);
        type({"0,60", "100,60", "100,84"});
        view.startDrawTool(ToolKind::DimLinear);
        type({"40,0", "75,30", "75,-12"});
        view.startDrawTool(ToolKind::DimDiameter);
        view.zoomExtents();
        settle();
        type({"87,30", "100,45"});
        okLinked = view.grab().save(out.filePath(QStringLiteral("linked_before.png")));
        view.startDrawTool(ToolKind::Stretch);
        type({"30,-5", "110,62", "0,0"});
        view.zoomExtents();
        settle();
        const QPointF at = view.worldToScreen({30.0, 0.0});
        QMouseEvent move{QEvent::MouseMove, at, view.mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier};
        QApplication::sendEvent(&view, &move);
        settle();
        okLinked = view.grab().save(out.filePath(QStringLiteral("linked_drag.png"))) && okLinked;
        type({"30,0"});
        view.zoomExtents();
        settle();
        okLinked = view.grab().save(out.filePath(QStringLiteral("linked_after.png"))) && okLinked;
    }
    std::printf("linked: %s\n", okLinked ? "ok" : "FAILED");

    // Revision clouds of each kind, and a chamfer between a line and an arc.
    bool okCloud = true;
    {
        model::Document doc;
        microcad::core::commands::UndoStack undo;
        doc.addEntity(geo::Polyline::makeRectangle({20.0, 20.0}, {70.0, 45.0}));
        doc.addEntity(geo::Circle{{120.0, 32.0}, 16.0});
        doc.addEntity(geo::Ellipse{{120.0, 90.0}, {28.0, 0.0}, 0.55});
        doc.addEntity(geo::LineSegment{{10.0, 75.0}, {40.0, 75.0}});
        doc.addEntity(geo::Arc{{40.0, 95.0}, 20.0, microcad::core::geometry::Angle::fromDegrees(-90.0),
                               microcad::core::geometry::Angle::fromDegrees(90.0)});
        doc.addEntity(geo::LineSegment{{10.0, 115.0}, {66.0, 115.0}});
        microcad::ui::CanvasWidget view;
        view.setDocumentAndUndoStack(&doc, &undo);
        view.resize(1000, 700);
        view.show();
        settle();
        view.zoomExtents();
        settle();
        const auto type = [&](std::initializer_list<const char*> lines) {
            for (const char* line : lines) {
                view.submitToolInput(QString::fromUtf8(line));
            }
        };
        using microcad::tools::ToolKind;
        view.startDrawTool(ToolKind::RevisionCloud);
        type({"10,10", "80,55"});
        view.startDrawTool(ToolKind::RevisionCloud);
        type({"O", "148,90"});
        view.startDrawTool(ToolKind::Chamfer);
        type({"O", "8", "8", "12,115", "60,95"});
        view.startDrawTool(ToolKind::RevisionCloud);
        type({"W", "D", "8", "95,10", "150,8", "145,58"});
        const QPointF at = view.worldToScreen({100.0, 60.0});
        QMouseEvent move{QEvent::MouseMove, at, view.mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier};
        QApplication::sendEvent(&view, &move);
        settle();
        okCloud = view.grab().save(out.filePath(QStringLiteral("revision_cloud.png")));
    }
    std::printf("revision cloud: %s\n", okCloud ? "ok" : "FAILED");

    // The block manager and a block opened in the main window.
    bool okEditor = true;
    {
        microcad::ui::BlockManagerDialog manager{
            blockDoc,
            [&](const model::BlockPtr& block, const QSize& size) { return plan.blockPreview(block, size, 1.0); },
            [](std::unique_ptr<microcad::core::commands::Command>) {}
        };
        manager.show();
        settle();
        okEditor = manager.grab().save(out.filePath(QStringLiteral("block_manager.png")));

        const QString file = out.filePath(QStringLiteral("block_editor.mcad"));
        okEditor = microcad::ui::saveDrawing(blockDoc, microcad::ui::toPath(file)).has_value() && okEditor;
        microcad::ui::MainWindow window;
        window.resize(1280, 800);
        window.show();
        okEditor = window.openDrawingFile(file) && okEditor;
        auto* canvas = window.findChild<microcad::ui::CanvasWidget*>();
        emit canvas->blockEditRequested(QString::fromStdString(blockDoc.blocks().front()->name));
        settle();
        okEditor = window.grab().save(out.filePath(QStringLiteral("block_editor.png"))) && okEditor;
        QFile::remove(file);
    }
    std::printf("block editor: %s\n", okEditor ? "ok" : "FAILED");

    std::printf("main_window.png: %s\nstart_page.png: %s\nicons.png: %s\nproperties.png: %s\ntracking.png: %s\n",
                okWindow ? "ok" : "FAILED", okStart ? "ok" : "FAILED", okIcons ? "ok" : "FAILED",
                okPanel ? "ok" : "FAILED", okTracking ? "ok" : "FAILED");
    return okWindow && okStart && okIcons && okPanel && okTracking && okSheet && okTyping && okStyles && okDialogs && okUnits && okDims && okHatches && okGradient && okOffset && okEndless && okBoundary && okOrder && okLayers && okMeasure && okRegions && okSplines && okTextStyles && okBlocks && okLayouts && okChange && okLinked && okCloud && okEditor ? 0 : 1;
}
