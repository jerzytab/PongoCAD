#include <microcad/core/geometry/Table.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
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
    CHECK(isClose(scaled.textHeight, 5.0));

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
    table.style = doc.currentTextStyle();
    const auto id = doc.addEntity(table);
    auto styles = doc.textStyles();
    styles.styles[0].widthFactor = 0.5;
    doc.setTextStyles(styles);
    CHECK(isClose(at(doc.findEntity(id)->geometry).style.widthFactor, 0.5));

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
