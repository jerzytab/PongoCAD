#include <microcad/core/geometry/Table.hpp>
#include <microcad/core/geometry/TableFormula.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Document.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <variant>

using namespace microcad::core;
using namespace microcad::core::geometry;
using namespace microcad::core::model;

namespace {

/// 3 columns of 20 and 3 rows of 5, hanging from the origin.
Table sample() {
    auto table = Table::make(3, 3, 20.0, 5.0);
    table.title = true;
    table.style.titleHeight = 2.5;
    table.cell(0, 0) = "Wykaz";
    table.cell(1, 0) = "Poz.";
    table.cell(2, 2) = "12";
    return table;
}

const Table& at(const EntityGeometry& g) {
    REQUIRE(std::holds_alternative<Table>(g));
    return std::get<Table>(g);
}

} // namespace

TEST_CASE("A table draws its lines and the cells with a text", "[geometry][table]") {
    auto table = sample();
    REQUIRE(table.isValid());
    auto parts = table.parts();
    CHECK(parts.lines.size() == 8); // 4 across, 4 down
    REQUIRE(parts.texts.size() == 3);
    CHECK(parts.texts[0].alignH == TextAlignH::Center);
    CHECK(areClose(parts.texts[0].position, {30, -2.5}));
    CHECK(areClose(parts.texts[1].position, Vec2{table.margin(), -7.5}));
    CHECK(areClose(parts.lines[6].start, {40, -5})); // not through the title
    CHECK(areClose(table.boundingBox().min, {0, -15}));
    CHECK(areClose(table.boundingBox().max, {60, 0}));

    table.align = TextAlignH::Right;
    CHECK(areClose(table.parts().texts[2].position, Vec2{60 - table.margin(), -12.5}));
    table.title = false;
    CHECK(table.parts().texts[0].alignH == TextAlignH::Right);

    table.cells.pop_back();
    CHECK_FALSE(table.isValid());
}

TEST_CASE("Long texts are broken and make their row higher", "[geometry][table]") {
    auto table = sample();
    table.cell(1, 1) = "Śruba z łbem walcowym M12";
    CHECK(table.rowHeight(1) > 5.0);
    CHECK(isClose(table.rowHeight(2), 5.0));
    const auto parts = table.parts();
    CHECK(parts.texts[2].lines().size() > 1);
    for (const auto& text : parts.texts) {
        CHECK(text.boundingBox().width() <= (text.content == "Wykaz" ? 60.0 : 20.0));
    }
    CHECK(isClose(table.height(), 10.0 + table.rowHeight(1)));
}

TEST_CASE("Rows and columns come and go with their cells", "[geometry][table]") {
    auto table = sample();
    table.insertColumn(1);
    table.insertRow(3);
    REQUIRE(table.isValid());
    CHECK(table.columns.size() == 4);
    CHECK(table.cell(2, 3) == "12");
    CHECK(table.cell(2, 1).empty());
    table.removeColumn(0);
    CHECK(table.cell(0, 0) == "Wykaz"); // the title is of the whole table
    CHECK(table.cell(1, 0).empty());
    table.removeRow(1);
    CHECK(table.cell(1, 2) == "12");
    REQUIRE(table.isValid());
    while (table.rows.size() > 1) {
        table.removeRow(0);
    }
    table.removeRow(0);
    CHECK(table.rows.size() == 1);
}

TEST_CASE("Tables are moved, turned, scaled and mirrored readable", "[model][table]") {
    const auto table = sample();
    CHECK(areClose(at(translateGeometry(table, {5, 5})).position, {5, 5}));
    const auto turned = at(rotateGeometry(table, {0, 0}, Angle::fromDegrees(90.0)));
    CHECK(areClose(turned.corners()[1], {15, 60}));
    const auto scaled = at(scaleGeometry(table, {0, 0}, 2.0));
    CHECK(isClose(scaled.width(), 120.0));
    CHECK(isClose(scaled.height(), 30.0));
    CHECK(isClose(scaled.textHeight(), 5.0));

    for (const auto& [a, b] : {std::pair{Vec2{0, 0}, Vec2{0, 1}}, std::pair{Vec2{0, 0}, Vec2{1, 0}}, std::pair{Vec2{0, 0}, Vec2{1, 1}}}) {
        const auto mirrored = at(mirrorGeometry(table, a, b));
        const auto expected = mirrorGeometry(Polyline::makeRectangle({0, -15}, {60, 0}), a, b);
        const auto box = std::get<Polyline>(expected).boundingBox();
        CHECK(areClose(mirrored.boundingBox().min, box.min));
        CHECK(areClose(mirrored.boundingBox().max, box.max));
        CHECK(isClose(readableAngle(mirrored.rotation).normalizedSymmetric().radians(),
                      mirrored.rotation.normalizedSymmetric().radians()));
    }
}

TEST_CASE("Tables are picked, resized by grips and exploded", "[model][table]") {
    const auto table = sample();
    const EntityGeometry geometry = table;
    CHECK(doesGeometryCrossOrInsideBox(geometry, {{19, -9}, {21, -8}}));
    CHECK_FALSE(doesGeometryCrossOrInsideBox(geometry, {{25, -14}, {35, -11}})); // an empty cell
    CHECK(isGeometryInsideWindow(geometry, {{-1, -16}, {61, 1}}));

    REQUIRE(table.gripPoints().size() == 7);
    const auto wider = table.withGripMoved(1, {25, 3});
    CHECK(isClose(wider.columns[0], 25.0));
    CHECK(isClose(wider.columns[1], 20.0));
    CHECK(isClose(table.withGripMoved(6, {0, -18}).rows[2], 8.0));
    CHECK(table.withGripMoved(1, {-50, 0}).isValid());
    CHECK(areClose(table.withGripMoved(0, {1, 2}).position, {1, 2}));

    CHECK(explodeGeometry(geometry).size() == 11);
}

TEST_CASE("A table follows its text style and is drawn in blocks", "[model][table]") {
    Document doc;
    auto table = sample();
    table.style = doc.currentTableStyle();
    const auto id = doc.addEntity(table);
    auto styles = doc.textStyles();
    styles.styles[0].widthFactor = 0.5;
    doc.setTextStyles(styles);
    CHECK(isClose(at(doc.findEntity(id)->geometry).style.textStyle.widthFactor, 0.5));

    Insert insert;
    insert.block = makeBlock("Tabliczka", {0, 0}, doc.entities());
    insert.scaleX = insert.scaleY = 2.0;
    const auto even = doc.addEntity(insert);
    REQUIRE(partsOf(*doc.findEntity(even)).size() == 1);
    CHECK(isClose(at(partsOf(*doc.findEntity(even))[0].geometry).width(), 120.0));
    insert.scaleY = 1.0;
    insert.rotation = Angle::fromDegrees(30.0);
    const auto uneven = doc.addEntity(insert);
    CHECK(partsOf(*doc.findEntity(uneven)).size() == 11);
}

TEST_CASE("Formulas are worked out from cells and ranges", "[geometry][table][formula]") {
    auto table = Table::make(3, 6, 20.0, 5.0);
    table.cells = {"Szt.", "Cena", "Razem", "2", "1,5", "=A2*B2", "3", "2.25", "=a3*b3", "", "tekst", "4",
                   "", "", "", "", "", ""};
    const auto result = [&](const char* formula) {
        table.cell(5, 0) = formula;
        return table.shownCells()[15];
    };
    CHECK(result("=C2") == "3");
    CHECK(result("=SUMA(C2:C4)") == "13,75");
    CHECK(result("=sum(C2:C4; 1; 2)") == "16,75");
    CHECK(result("=ŚREDNIA(A2:A4)") == "2,5"); // empty cells do not count
    CHECK(result("=średnia(A2:A4)") == "2,5");
    CHECK(result("=LICZBA(A1:C4)") == "7");
    CHECK(result("=MAX(B4:A1)-MIN(A2,A3)") == "1");
    CHECK(result("=-2^2+(1+2)*3") == "5");
    CHECK(result("=2^3^2 / 512") == "1");
    CHECK(result("=1/3") == "0,33");
    CHECK(result("=A4+1") == "1");
    CHECK(result("=0-0,001") == "0");
    for (const auto* wrong : {"=B4+1", "=1/0", "=A6", "=Z9", "=SUMA(", "=1 2", "=NIC(1)", "=ŚREDNIA(A4:A5)", "=#ADR!"}) {
        INFO(wrong);
        CHECK(result(wrong) == "#BŁĄD!");
    }
    CHECK(result("=") == "=");
    CHECK(result(("=" + std::string(5000, '(')).c_str()) == "#BŁĄD!"); // and no overflow
    table.style.decimalSeparator = '.';
    table.style.decimals = 3;
    CHECK(result("=1/3") == "0.333");

    // Two cells that need each other, and one that needs them.
    table.cell(4, 0) = "=B5";
    table.cell(4, 1) = "=A5";
    CHECK(result("=A5") == "#BŁĄD!");
}

TEST_CASE("Formulas follow rows and columns that move", "[geometry][table][formula]") {
    auto table = Table::make(2, 5, 20.0, 5.0);
    table.cells = {"1", "", "2", "", "3", "", "4", "", "=SUMA(A1:A4)", "=A2+A3"};
    table.insertRow(2);
    CHECK(table.cell(5, 0) == "=SUMA(A1:A5)");
    CHECK(table.cell(5, 1) == "=A2+A4");
    table.insertColumn(0);
    CHECK(table.cell(5, 1) == "=SUMA(B1:B5)");
    table.removeRow(0);
    CHECK(table.cell(4, 1) == "=SUMA(B1:B4)");
    table.removeRow(3);
    CHECK(table.cell(3, 1) == "=SUMA(B1:B3)");
    CHECK(table.shownCells()[3 * 3 + 1] == "5");
    table.removeRow(0);
    CHECK(table.cell(2, 2) == "=#ADR!+B2");
    CHECK(columnName(0) + columnName(25) + columnName(26) + columnName(701) + columnName(702) == "AZAAZZAAA");
    CHECK(withMovedReferences("=SUMA(A2:A2)", true, 1, false) == "=SUMA(#ADR!:#ADR!)");
}

TEST_CASE("Cells are merged and split", "[geometry][table][merge]") {
    auto table = sample();
    table.cell(1, 1) = "obok";
    table.merge({0, 0, 2, 2}); // the title stays out of it
    REQUIRE(table.isValid());
    REQUIRE(table.merged == std::vector{CellBlock{1, 0, 1, 2}});
    CHECK(table.cell(1, 0) == "Poz.\nobok");
    table.merge({1, 1, 2, 1}); // takes in the one it touches
    REQUIRE(table.merged == std::vector{CellBlock{1, 0, 2, 2}});
    REQUIRE(table.isValid());

    const auto parts = table.parts();
    REQUIRE(parts.texts.size() == 3);
    CHECK(areClose(parts.texts[1].position, {table.margin(), -10.0}));
    CHECK(parts.lines.size() == 7);
    for (const auto& line : parts.lines) { // none through the merged cells
        CHECK(((line.start + line.end) * 0.5).distanceTo({20, -10}) > 4.0);
    }
    CHECK(areClose(table.boundingBox().max, {60, 0}));

    table.insertRow(2);
    CHECK(table.merged[0] == CellBlock{1, 0, 3, 2});
    table.insertColumn(0);
    CHECK(table.merged[0] == CellBlock{1, 1, 3, 2});
    table.removeRow(1);
    CHECK(table.cell(1, 1) == "Poz.\nobok");
    table.removeColumn(1);
    CHECK(table.merged[0] == CellBlock{1, 1, 2, 1});
    CHECK(table.cell(1, 1) == "Poz.\nobok");
    REQUIRE(table.isValid());
    table.split(2, 1);
    CHECK(table.merged.empty());

    table.cell(1, 1).clear();
    table.merge({1, 0, 2, 1});
    table.cell(1, 0) = "bardzo długi tekst który nie mieści się w dwóch wierszach tej tabeli bo jest za długi";
    CHECK(isClose(table.rowHeight(1), 5.0));
    CHECK(table.rowHeight(2) > 10.0); // the last row grows
    table.merged.push_back({2, 0, 1, 2});
    CHECK_FALSE(table.isValid());
}

TEST_CASE("Table styles set heights, lines and the look of results", "[model][table][style]") {
    Document doc;
    commands::UndoStack undo;
    auto table = sample();
    table.header = true;
    table.scale = 2.0;
    table.style = doc.currentTableStyle();
    const auto id = doc.addEntity(table);
    const auto now = [&] { return at(doc.findEntity(id)->geometry); };
    CHECK(isClose(now().parts().texts[0].height, 7.0));
    CHECK(now().parts().texts[1].alignH == TextAlignH::Center);

    auto styles = doc.tableStyles();
    styles.styles[0].titleHeight = 5.0;
    styles.styles[0].borders = TableBorders::Frame;
    styles.styles[0].align = TextAlignH::Right;
    undo.executeAndPush(std::make_unique<commands::SetTableStylesCommand>(styles), doc);
    CHECK(isClose(now().parts().texts[0].height, 10.0));
    CHECK(now().parts().lines.size() == 6); // the frame, under the title and the header
    CHECK(now().parts().texts[2].alignH == TextAlignH::Right);
    styles.styles[0].borders = TableBorders::None;
    undo.executeAndPush(std::make_unique<commands::SetTableStylesCommand>(styles), doc);
    CHECK(now().parts().lines.empty());
    undo.undo(doc);
    undo.undo(doc);
    CHECK(now().style == TableStyle{});

    table.style.name = "Obca";
    table.cells.assign(table.cells.size(), "");
    table.style.borders = TableBorders::None;
    const auto hidden = doc.addEntity(table);
    CHECK(doc.findTableStyle("obca") != nullptr);
    const auto& empty = at(doc.findEntity(hidden)->geometry);
    CHECK(empty.boundingBox().isValid()); // still there to be picked
    CHECK(isClose(empty.distanceToPoint({0, -3}), 0.0));
}
