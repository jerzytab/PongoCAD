#include "fake_host.hpp"

#include <microcad/core/geometry/Table.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/tools/EntityProperties.hpp>
#include <microcad/tools/QuickSelect.hpp>

using namespace microcad::test;

TEST_CASE("TABELA places the table of the settings", "[tools][table]") {
    FakeHost host;
    CHECK(started(ToolKind::Table, host)->isFinished()); // nothing to place
    auto table = geo::Table::make(2, 2, 10.0, 5.0);
    table.cell(1, 1) = "x";
    host.toolSettings.table = std::make_shared<const geo::Table>(table);
    auto tool = started(ToolKind::Table, host);
    CHECK(tool->preview(host.doc, {}, {5, 5}).shapes.size() == 1);
    tool->onPoint(host, {3, 4});
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 1);
    const auto& placed = geometryOf<geo::Table>(host.doc.entities().back());
    CHECK(geo::areClose(placed.position, {3, 4}));
    CHECK(placed.cell(1, 1) == "x");
    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 0);
}

TEST_CASE("Properties of tables", "[tools][table][properties]") {
    FakeHost host;
    auto styles = host.doc.tableStyles();
    styles.styles.push_back(styles.styles[0]);
    styles.styles.back().name = "Wąski";
    host.doc.setTableStyles(styles);
    const std::vector ids{host.doc.addEntity(geo::Table::make(2, 3, 10.0, 5.0))};
    const auto now = [&] { return geometryOf<geo::Table>(*host.doc.findEntity(ids[0])); };
    const auto change = [&](const char* key, PropertyValue value) {
        INFO(key);
        auto command = makePropertyChange(host.doc, ids, key, value);
        REQUIRE(command != nullptr);
        host.execute(std::move(command));
        CHECK(makePropertyChange(host.doc, ids, key, value) == nullptr);
    };
    CHECK(describeSelection(host.doc, ids).title == "Tabela");
    change("table_style", std::string{"Wąski"});
    CHECK(now().style.name == "Wąski");
    change("header", true);
    change("title", true);
    CHECK(now().title);
    change("height", 3.5);
    CHECK(geo::isClose(now().textHeight(), 3.5));
    change("rotation", 90.0);
    change("position.x", 7.0);
    CHECK(geo::areClose(now().position, {7, 0}));
    CHECK(makePropertyChange(host.doc, ids, "height", -1.0) == nullptr);

    QuickSelectQuery query;
    query.type = QuickSelectType::Table;
    CHECK(quickSelect(host.doc, query, {}) == ids);
}
