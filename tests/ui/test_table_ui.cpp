#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/TableDialog.hpp>
#include <pongocad/ui/TableStyleDialog.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QResizeEvent>
#include <QTableWidget>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
using pongocad::ui::TableDialog;

TEST_CASE("The table window edits cells, rows, columns and sizes", "[ui][table]") {
    model::Document doc;
    auto table = geo::Table::make(2, 2, 10.0, 5.0);
    table.cell(1, 0) = "a\nb";
    TableDialog dialog{doc, table, TableDialog::Purpose::Edit};
    CHECK(dialog.table() == table); // opening changes nothing
    auto* grid = dialog.findChild<QTableWidget*>();
    CHECK(grid->item(1, 0)->text() == QStringLiteral("a\\Pb"));
    grid->item(1, 1)->setText(QStringLiteral("śruba\\PM12"));
    CHECK(dialog.table().cell(1, 1) == "śruba\nM12");

    grid->setCurrentCell(0, 0);
    dialog.findChild<QPushButton*>(QStringLiteral("tableAddColumn"))->click();
    CHECK(grid->columnCount() == 3);
    CHECK(grid->currentColumn() == 1);
    CHECK(dialog.table().cell(1, 2) == "śruba\nM12");
    dialog.findChild<QPushButton*>(QStringLiteral("tableAddRow"))->click();
    CHECK(dialog.table().rows.size() == 3);
    auto* width = dialog.findChild<QDoubleSpinBox*>(QStringLiteral("tableColumnWidth"));
    width->setValue(33.0);
    CHECK(dialog.table().columns[1] == 33.0);
    CHECK(dialog.table().columns[0] == 10.0);
    grid->setCurrentCell(1, 0);
    CHECK(width->value() == 10.0);
    dialog.findChild<QPushButton*>(QStringLiteral("tableRemoveRow"))->click();
    CHECK(dialog.table().cell(1, 2) == "śruba\nM12");
    width->setValue(12.0);
    dialog.findChild<QPushButton*>(QStringLiteral("tableSameSizes"))->click();
    CHECK(dialog.table().columns == std::vector{12.0, 12.0, 12.0});

    dialog.findChild<QCheckBox*>(QStringLiteral("tableTitle"))->setChecked(true);
    CHECK(grid->columnSpan(0, 0) == 3);
    dialog.findChild<QComboBox*>(QStringLiteral("tableAlign"))->setCurrentIndex(3);
    CHECK(dialog.table().align == geo::TextAlignH::Right);
    CHECK(dialog.table().isValid());
    CHECK(grid->horizontalHeaderItem(2)->text() == QStringLiteral("C"));
    dialog.findChild<QCheckBox*>(QStringLiteral("tableHeader"))->setChecked(true);
    CHECK(dialog.table().header);

    grid->setRangeSelected({1, 0, 1, 1}, true);
    dialog.findChild<QPushButton*>(QStringLiteral("tableMerge"))->click();
    CHECK(grid->columnSpan(1, 0) == 2);
    CHECK(dialog.table().merged.size() == 1);
    dialog.findChild<QPushButton*>(QStringLiteral("tableSplit"))->click();
    CHECK(grid->columnSpan(1, 0) == 1);
    grid->item(1, 0)->setText(QStringLiteral("=2*3,5"));
    CHECK(dialog.findChild<QLabel*>(QStringLiteral("tableResult"))->text().endsWith(QStringLiteral("A2: 7")));
}

TEST_CASE("Double-clicking a table asks to edit it", "[ui][table]") {
    {
        const pongocad::ui::MainWindow window;
        CHECK(window.isCommandAvailable(QStringLiteral("TABELA")));
        CHECK(window.isCommandAvailable(QStringLiteral("TABLEDIT")));
    }
    model::Document doc;
    pongocad::core::commands::UndoStack undo;
    const auto id = doc.addEntity(geo::Table::make(2, 2, 40.0, 30.0));
    pongocad::ui::CanvasWidget canvas;
    canvas.setDocumentAndUndoStack(&doc, &undo);
    canvas.resize(400, 300);
    QResizeEvent resize{QSize{400, 300}, QSize{}};
    QCoreApplication::sendEvent(&canvas, &resize);
    canvas.zoomExtents();
    std::vector<model::EntityId> asked;
    QObject::connect(&canvas, &pongocad::ui::CanvasWidget::tableEditRequested, &canvas, [&](model::EntityId which) {
        asked.push_back(which);
    });
    const QPointF at = canvas.worldToScreen({40, -10}); // the line between the columns
    QMouseEvent twice{QEvent::MouseButtonDblClick, at, at, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
    QCoreApplication::sendEvent(&canvas, &twice);
    CHECK(asked == std::vector{id});
}

TEST_CASE("The table style window edits and copies styles", "[ui][table][style]") {
    model::Document doc;
    pongocad::ui::TableStyleDialog dialog{doc};
    CHECK(dialog.styles() == doc.tableStyles()); // opening changes nothing
    CHECK_FALSE(dialog.addStyle(QStringLiteral("standard")));
    REQUIRE(dialog.addStyle(QStringLiteral("Wykaz")));
    dialog.findChild<QDoubleSpinBox*>(QStringLiteral("titleHeight"))->setValue(7.0);
    dialog.findChild<QComboBox*>(QStringLiteral("borders"))->setCurrentIndex(1);
    CHECK(dialog.styles().current == 1);
    CHECK(dialog.styles().styles[1].titleHeight == 7.0);
    CHECK(dialog.styles().styles[1].borders == geo::TableBorders::Frame);
    CHECK(dialog.styles().styles[0] == geo::TableStyle{});
    CHECK_FALSE(dialog.grab().isNull());

    const pongocad::ui::MainWindow window;
    CHECK(window.isCommandAvailable(QStringLiteral("STYLTABELI")));
}
