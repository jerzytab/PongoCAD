#include <microcad/core/commands/Command.hpp>
#include <microcad/core/commands/LineText.hpp>
#include <microcad/core/geometry/Text.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

using namespace microcad::core;
namespace geo = microcad::core::geometry;
using commands::SetLineTextCommand;

namespace {

double widthOf(const char* text) {
    geo::Text sample;
    sample.height = 1.5;
    return sample.lineWidth(text);
}

model::LinetypeId pipe(model::Document& doc) {
    return doc.defineLinetype("BDOT w", "", geo::LinePattern{.dashes = {46.0, -4.0}, .marks = {{.at = 48.0, .text = "w", .height = 1.5}}});
}

} // namespace

TEST_CASE("A line gets a text of its own", "[commands][linetext]") {
    model::Document doc;
    commands::UndoStack undo;
    const auto water = pipe(doc);
    const auto count = doc.linetypes().size();
    const auto a = doc.addEntity(geo::LineSegment{{0, 0}, {200, 0}}, std::nullopt, std::nullopt, water);
    const auto b = doc.addEntity(geo::LineSegment{{0, 9}, {200, 9}}, std::nullopt, std::nullopt, water);
    const auto plain = doc.addEntity(geo::LineSegment{{0, 18}, {200, 18}});
    undo.executeAndPush(std::make_unique<SetLineTextCommand>(std::vector{a, plain}, "w100"), doc);

    const auto& changed = doc.resolveEntityLinetype(*doc.findEntity(a));
    CHECK(changed.name == "BDOT w100");
    CHECK(commands::lineTextOf(changed) == "w100");
    // The gap grew by as much as the text, on both sides of it.
    const double gap = 4.0 + widthOf("w100") - widthOf("w");
    CHECK(geo::isClose(changed.pattern.dashes[0], 46.0));
    CHECK(geo::isClose(changed.pattern.dashes[1], -gap));
    CHECK(geo::isClose(changed.pattern.marks[0].at, 46.0 + gap / 2.0));
    CHECK(doc.findEntity(b)->linetype == water);
    CHECK(doc.findEntity(plain)->linetype.isByLayer());

    // The same text means the same linetype, and the old one comes back.
    undo.executeAndPush(std::make_unique<SetLineTextCommand>(std::vector{b}, "w100"), doc);
    CHECK(doc.findEntity(b)->linetype == doc.findEntity(a)->linetype);
    undo.executeAndPush(std::make_unique<SetLineTextCommand>(std::vector{b}, "w"), doc);
    CHECK(doc.findEntity(b)->linetype == water);
    CHECK(doc.linetypes().size() == count + 1);
    undo.undo(doc);
    undo.undo(doc);
    undo.undo(doc);
    CHECK(doc.findEntity(a)->linetype == water);
    undo.redo(doc);
    CHECK(doc.findEntity(a)->linetype != water);
}

TEST_CASE("Names of linetypes with texts stay valid and apart", "[commands][linetext]") {
    model::Document doc;
    const auto water = *doc.findLinetype(pipe(doc));
    const auto oval = commands::withLineText(doc, water, "k800/1200");
    CHECK(oval.name == "BDOT k800_1200");
    CHECK(commands::withLineText(doc, oval, "ks300").name == "BDOT ks300");
    doc.defineLinetype("BDOT w200", "", {1.0, -1.0});
    CHECK(commands::withLineText(doc, water, "w200").name == "BDOT w200 (2)");

    // In a longer pattern what follows the text moves with it.
    const double room = widthOf("w proj.") + 1.0;
    const model::Linetype designed{{}, "WODA projektowana", "", geo::LinePattern{
        .dashes = {3.0, -room, 3.0, -1.0},
        .marks = {{.at = 3.0 + room / 2.0, .text = "w proj.", .height = 1.5}, {.at = 4.0 + room, .strokes = {{{0, 0}, {0, 1}}}}},
    }};
    const auto longer = commands::withLineText(doc, designed, "w100 proj.");
    const double growth = widthOf("w100 proj.") - widthOf("w proj.");
    CHECK(longer.name == "WODA projektowana w100 proj.");
    CHECK(geo::isClose(longer.pattern.marks[1].at, 4.0 + room + growth));
    // Only a whole word of the name gives way.
    const model::Linetype fence{{}, "PLOTx", "", geo::LinePattern{.dashes = {9.0, -3.0}, .marks = {{.at = 10.5, .text = "x", .height = 1.5}}}};
    CHECK(commands::withLineText(doc, fence, "y").name == "PLOTx y");
    CHECK(commands::isValidLineText("eNN 3x120"));
    CHECK_FALSE(commands::isValidLineText("  "));
    CHECK_FALSE(commands::isValidLineText("a\nb"));
    CHECK_FALSE(commands::isValidLineText(std::string(101, 'x')));
}
