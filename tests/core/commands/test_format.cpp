// What the Format menu keeps in the drawing: names, points, scales and leader styles.

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/commands/Renames.hpp>
#include <pongocad/core/geometry/Annotation.hpp>
#include <pongocad/core/model/Block.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>

namespace geo = pongocad::core::geometry;
using namespace pongocad::core::model;
using namespace pongocad::core::commands;

namespace {

void renamed(Document& doc, UndoStack& undo, NamedKind kind, const char* from, const char* to) {
    INFO(from);
    auto change = rename(doc, kind, from, to);
    REQUIRE(change.has_value());
    REQUIRE(*change != nullptr);
    undo.executeAndPush(std::move(*change), doc);
    const auto names = renamableNames(doc, kind);
    CHECK(std::ranges::contains(names, to));
    CHECK_FALSE(std::ranges::contains(names, from));
}

} // namespace

TEST_CASE("Everything with a name is renamed, and undone", "[rename]") {
    Document doc;
    UndoStack undo;
    const auto layer = doc.addLayer("Sciany", ColorRgb{255, 0, 0});
    const auto onLayer = doc.addEntity(geo::Circle{{0, 0}, 1}, layer);
    Entity part;
    part.geometry = geo::Circle{{0, 0}, 1};
    const auto insert = doc.addEntity(Insert{.block = makeBlock("Okno", {}, {part})});
    doc.setLayouts({doc.makeLayout()});
    const auto sheet = doc.layouts().front().name;
    doc.setNamedViews({{.name = "Detal"}});
    doc.setNamedScreenParts({{.name = "Dwie", .parts = {{}}}});

    renamed(doc, undo, NamedKind::Layers, "Sciany", "Mury");
    CHECK(doc.findLayer(doc.findEntity(onLayer)->layerId)->name == "Mury");
    renamed(doc, undo, NamedKind::Blocks, "Okno", "Okno 120");
    CHECK(std::get<Insert>(doc.findEntity(insert)->geometry).block->name == "Okno 120");
    renamed(doc, undo, NamedKind::Layouts, sheet.c_str(), "Rzut");
    renamed(doc, undo, NamedKind::Views, "Detal", "Naroznik");
    renamed(doc, undo, NamedKind::ScreenParts, "Dwie", "Obok");
    renamed(doc, undo, NamedKind::DimensionStyles, "ISO-25", "Budowlany");
    renamed(doc, undo, NamedKind::LeaderStyles, "Standard", "Opisy");
    while (undo.canUndo()) {
        undo.undo(doc);
    }
    CHECK(doc.findLayer(layer)->name == "Sciany");
    CHECK(doc.findBlock("Okno"));
    CHECK(doc.layouts().front().name == sheet);
    CHECK(doc.namedViews().front().name == "Detal");
    CHECK(doc.currentLeaderStyle().name == "Standard");
}

TEST_CASE("Links follow a renamed layout", "[rename][hyperlink]") {
    Document doc;
    UndoStack undo;
    doc.setLayouts({doc.makeLayout()});
    const auto sheet = doc.layouts().front().name;
    auto entity = *doc.findEntity(doc.addEntity(geo::Circle{{0, 0}, 1}));
    const auto before = entity;
    entity.hyperlink = std::make_shared<Hyperlink>(Hyperlink{.address = {}, .place = sheet, .description = {}});
    undo.executeAndPush(std::make_unique<ModifyEntitiesCommand>(std::vector{before}, std::vector{entity}, "HYPERLINK"), doc);
    renamed(doc, undo, NamedKind::Layouts, sheet.c_str(), "Rzut");
    CHECK(doc.findEntity(entity.id)->hyperlink->place == "Rzut");
    undo.undo(doc);
    CHECK(doc.findEntity(entity.id)->hyperlink->place == sheet);
}

TEST_CASE("Names that cannot be given are refused", "[rename]") {
    Document doc;
    doc.addLayer("Sciany", ColorRgb{255, 0, 0});
    doc.addLayer("Okna", ColorRgb{255, 0, 0});
    CHECK(rename(doc, NamedKind::Layers, "Sciany", "OKNA").error() == NameProblem::Taken);
    CHECK(rename(doc, NamedKind::Layers, "Sciany", "").error() == NameProblem::Invalid);
    CHECK(rename(doc, NamedKind::Layers, "Sciany", "a/b").error() == NameProblem::Invalid);
    CHECK(rename(doc, NamedKind::Layers, "Nie ma", "a").error() == NameProblem::Unknown);
    CHECK(*rename(doc, NamedKind::Layers, "Sciany", "Sciany") == nullptr);
    CHECK(*rename(doc, NamedKind::Layers, "Sciany", "SCIANY") != nullptr); // only the case

    const auto first = doc.findLayer(LayerId{1})->name;
    CHECK_FALSE(std::ranges::contains(renamableNames(doc, NamedKind::Layers), first));
    CHECK(rename(doc, NamedKind::Layers, first, "Inna").error() == NameProblem::Unknown);
    CHECK(renamableNames(doc, NamedKind::TextStyles).empty()); // Standard has to stay
}

TEST_CASE("The look of points and the list of scales are undone", "[format]") {
    Document doc;
    UndoStack undo;
    const auto usual = doc.scales();
    const PointStyle circled{PointStyle::kCircle + PointStyle::kPlus, 5.0};
    CHECK(circled.inCircle());
    CHECK_FALSE(circled.inSquare());
    CHECK(circled.mark() == PointStyle::kPlus);
    undo.executeAndPush(std::make_unique<SetPointStyleCommand>(circled), doc);
    undo.executeAndPush(std::make_unique<SetScalesCommand>(std::vector{0.01, 1.0 / 75.0, 1.0, 0.01}), doc);
    CHECK(doc.pointStyle() == circled);
    REQUIRE(doc.scales().size() == 3); // each once, from the largest
    CHECK(geo::isSameScale(doc.scales()[1], 1.0 / 75.0));
    doc.setScales({});
    CHECK(doc.scales().size() == 3);
    undo.undo(doc);
    undo.undo(doc);
    CHECK(doc.scales() == usual);
    CHECK(doc.pointStyle() == PointStyle{});
}
