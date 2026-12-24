// Renaming and removing text, dimension and table styles.

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/Block.hpp>

#include <catch2/catch_test_macros.hpp>

#include <memory>

namespace geo = microcad::core::geometry;
using namespace microcad::core::model;
using namespace microcad::core::commands;

namespace {

/// Each kind of style on objects of the drawing and inside a nested block.
struct Drawing {
    Document doc;
    UndoStack undo;
    EntityId text{}, dimension{}, leader{}, table{}, insert{};

    Drawing() {
        auto texts = doc.textStyles();
        texts.styles.push_back({.name = "Opis", .font = "Arial"});
        doc.setTextStyles(texts);
        auto dimensions = doc.dimensionStyles();
        dimensions.styles.push_back(dimensions.styles[0]);
        dimensions.styles[1].name = "Budowlany";
        dimensions.styles[1].textStyle = texts.styles[1];
        doc.setDimensionStyles(dimensions);
        auto leaders = doc.leaderStyles();
        leaders.styles.push_back(leaders.styles[0]);
        leaders.styles[1].name = "Uwagi";
        leaders.styles[1].textStyle = texts.styles[1];
        doc.setLeaderStyles(leaders);
        auto tables = doc.tableStyles();
        tables.styles.push_back(tables.styles[0]);
        tables.styles[1].name = "Wykaz";
        tables.styles[1].textStyle = texts.styles[1];
        doc.setTableStyles(tables);

        geo::Text t;
        t.content = "a";
        t.style = texts.styles[1];
        geo::Dimension d;
        d.second = {10, 0};
        d.style = dimensions.styles[1];
        geo::Leader l;
        l.points = {{0, 0}, {5, 5}};
        l.style = leaders.styles[1];
        auto grid = geo::Table::make(2, 2, 40, 20);
        grid.style = tables.styles[1];
        text = doc.addEntity(t);
        dimension = doc.addEntity(d);
        leader = doc.addEntity(l);
        table = doc.addEntity(grid);
        Entity inBlock[4];
        inBlock[0].geometry = t;
        inBlock[1].geometry = d;
        inBlock[2].geometry = l;
        inBlock[3].geometry = grid;
        Entity nested;
        nested.geometry = Insert{.block = makeBlock("Srodek", {}, {std::begin(inBlock), std::end(inBlock)})};
        insert = doc.addEntity(Insert{.block = makeBlock("Calosc", {}, {nested})});
    }

    template <typename G>
    [[nodiscard]] const G& get(EntityId id) const { return std::get<G>(doc.findEntity(id)->geometry); }
    template <typename G>
    [[nodiscard]] const G& inside(std::size_t index) const {
        const auto& middle = std::get<Insert>(get<Insert>(insert).block->entities.at(0).geometry);
        return std::get<G>(middle.block->entities.at(index).geometry);
    }
    /// Names of the style of every object, those in the block included.
    [[nodiscard]] bool has(const std::string& textName, const std::string& dimName, const std::string& tableName) const {
        return get<geo::Text>(text).style.name == textName && inside<geo::Text>(0).style.name == textName
            && get<geo::Dimension>(dimension).style.name == dimName && inside<geo::Dimension>(1).style.name == dimName
            && get<geo::Dimension>(dimension).style.textStyle.name == textName
            && inside<geo::Dimension>(1).style.textStyle.name == textName
            && get<geo::Leader>(leader).style.textStyle.name == textName
            && inside<geo::Leader>(2).style.textStyle.name == textName
            && get<geo::Table>(table).style.name == tableName && inside<geo::Table>(3).style.name == tableName
            && get<geo::Table>(table).style.textStyle.name == textName
            && inside<geo::Table>(3).style.textStyle.name == textName;
    }
};

} // namespace

TEST_CASE("Objects keep a renamed style, in blocks too", "[styles]") {
    Drawing d;
    REQUIRE(d.has("Opis", "Budowlany", "Wykaz"));

    auto texts = d.doc.textStyles();
    texts.styles[1].name = "Notatki";
    texts.styles[1].widthFactor = 0.8;
    d.undo.executeAndPush(std::make_unique<SetTextStylesCommand>(texts, "STYL", StyleRenames{{"Opis", "Notatki"}}), d.doc);
    CHECK(d.has("Notatki", "Budowlany", "Wykaz"));
    CHECK(d.doc.textStyles() == texts); // the old one has not come back
    CHECK(d.doc.dimensionStyles().styles[1].textStyle == texts.styles[1]);

    auto dimensions = d.doc.dimensionStyles();
    dimensions.styles[1].name = "Plan";
    d.undo.executeAndPush(
        std::make_unique<SetDimensionStylesCommand>(dimensions, "STYLWYM", StyleRenames{{"Budowlany", "Plan"}}), d.doc
    );
    auto tables = d.doc.tableStyles();
    tables.styles[1].name = "Lista";
    d.undo.executeAndPush(
        std::make_unique<SetTableStylesCommand>(tables, "STYLTABELI", StyleRenames{{"Wykaz", "Lista"}}), d.doc
    );
    CHECK(d.has("Notatki", "Plan", "Lista"));
    CHECK(d.doc.dimensionStyles() == dimensions);
    CHECK(d.doc.tableStyles() == tables);

    d.undo.undo(d.doc);
    d.undo.undo(d.doc);
    d.undo.undo(d.doc);
    CHECK(d.has("Opis", "Budowlany", "Wykaz"));
    CHECK(d.doc.textStyles().styles.size() == 2);
    CHECK(d.doc.dimensionStyles().styles.size() == 2);
    CHECK(d.doc.tableStyles().styles.size() == 2);
    d.undo.redo(d.doc);
    d.undo.redo(d.doc);
    d.undo.redo(d.doc);
    CHECK(d.has("Notatki", "Plan", "Lista"));
}

TEST_CASE("Leaders keep a renamed style and follow its sizes, in blocks too", "[styles][leader]") {
    Drawing d;
    auto styles = d.doc.leaderStyles();
    styles.styles[1].name = "Opisy";
    styles.styles[1].textHeight = 7.0;
    d.undo.executeAndPush(
        std::make_unique<SetLeaderStylesCommand>(styles, "MLEADERSTYLE", StyleRenames{{"Uwagi", "Opisy"}}), d.doc
    );
    CHECK(d.get<geo::Leader>(d.leader).style == styles.styles[1]);
    CHECK(d.inside<geo::Leader>(2).style == styles.styles[1]);
    CHECK(d.doc.leaderStyles() == styles);
    d.undo.undo(d.doc);
    CHECK(d.get<geo::Leader>(d.leader).style.name == "Uwagi");
    CHECK(d.inside<geo::Leader>(2).style.textHeight == 2.5);
    CHECK(d.doc.leaderStyles().styles.size() == 2);
}

TEST_CASE("Two styles can swap their names", "[styles]") {
    Drawing d;
    auto dimensions = d.doc.dimensionStyles();
    std::swap(dimensions.styles[0].name, dimensions.styles[1].name);
    dimensions.styles[1].decimals = 5; // the one that was "Budowlany"
    d.undo.executeAndPush(
        std::make_unique<SetDimensionStylesCommand>(
            dimensions, "STYLWYM", StyleRenames{{"ISO-25", "Budowlany"}, {"Budowlany", "ISO-25"}}
        ),
        d.doc
    );
    CHECK(d.has("Opis", "ISO-25", "Wykaz"));
    CHECK(d.get<geo::Dimension>(d.dimension).style.decimals == 5);
    d.undo.undo(d.doc);
    CHECK(d.has("Opis", "Budowlany", "Wykaz"));
}

TEST_CASE("The drawing knows which styles are used", "[styles]") {
    Drawing d;
    CHECK(d.doc.isTextStyleUsed("opis"));
    CHECK(d.doc.isDimensionStyleUsed("BUDOWLANY"));
    CHECK(d.doc.isTableStyleUsed("wykaz"));
    CHECK_FALSE(d.doc.isDimensionStyleUsed("ISO-25"));
    CHECK_FALSE(d.doc.isTableStyleUsed("Standard"));
    CHECK(d.doc.isLeaderStyleUsed("uwagi"));
    CHECK_FALSE(d.doc.isLeaderStyleUsed("Standard"));

    for (const auto id : {d.text, d.dimension, d.leader, d.table, d.insert}) {
        d.doc.removeEntity(id);
    }
    CHECK(d.doc.isDimensionStyleUsed("Budowlany")); // still in the blocks
    d.doc.setBlocks({});
    CHECK_FALSE(d.doc.isDimensionStyleUsed("Budowlany"));
    CHECK_FALSE(d.doc.isTableStyleUsed("Wykaz"));
    CHECK(d.doc.isTextStyleUsed("Opis")); // by the styles
}
