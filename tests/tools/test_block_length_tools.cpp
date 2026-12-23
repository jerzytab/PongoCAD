#include "fake_host.hpp"

#include <microcad/core/model/Block.hpp>
#include <microcad/tools/EntityProperties.hpp>

#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <array>
#include <cmath>

using namespace microcad::test;
using Catch::Approx;
using model::Insert;

namespace {

model::BlockPtr shelf() {
    model::Entity board;
    board.geometry = geo::LineSegment{{0, 0}, {100, 0}};
    board.layerId = model::LayerId{1};
    model::BlockLength width{"Width", {0, 0}, {100, 0}};
    width.most = 300;
    width.stretches = {{{{90, -5}, {110, 5}}, 1.0, false}};
    model::BlockTraits traits;
    traits.lengths = {width};
    return model::makeBlock("Shelf", {}, {board}, traits);
}

} // namespace

TEST_CASE("BPARAMETER adds a length to the block being edited", "[tools][block][lengths]") {
    FakeHost host;
    CHECK(started(ToolKind::BlockLength, host)->isFinished()); // no block is edited
    CHECK(started(ToolKind::BlockStretch, host)->isFinished());

    host.doc.setBlockLengths(model::BlockLengths{});
    CHECK(started(ToolKind::BlockStretch, host)->isFinished()); // nothing to stretch by
    auto tool = started(ToolKind::BlockLength, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {0, 0}); // no length
    CHECK_FALSE(tool->wantsText());
    CHECK(tool->onNumber(host, 80, {500, 0}));
    REQUIRE(tool->wantsText());
    tool->finish(host);
    CHECK(tool->isFinished());
    REQUIRE(host.doc.blockLengths()->size() == 1);
    const auto first = host.doc.blockLengths()->front();
    CHECK(first.end.distanceTo({80, 0}) < 1e-9);
    CHECK(first.name.ends_with(" 1"));

    tool = started(ToolKind::BlockLength, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {0, 40});
    tool->onText(host, first.name); // taken
    CHECK_FALSE(tool->isFinished());
    tool->onText(host, " Height ");
    CHECK(tool->isFinished());
    CHECK(host.doc.blockLengths()->back().name == "Height");
}

TEST_CASE("BACTION tells what a length moves", "[tools][block][lengths]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0, 0}, {100, 0}});
    host.doc.setBlockLengths(model::BlockLengths{{"Width", {0, 0}, {100, 0}}, {"Height", {0, 0}, {0, 50}}});
    auto tool = started(ToolKind::BlockStretch, host);
    tool->onPoint(host, {60, 3}); // the width is nearer
    tool->onPoint(host, {200, 200});
    tool->onPoint(host, {210, 210}); // nothing there
    CHECK_FALSE(tool->onNumber(host, 1, {}));
    tool->onPoint(host, {90, -5});
    tool->onPoint(host, {110, 5});
    CHECK(tool->onNumber(host, 0.5, {}));
    CHECK(tool->isFinished());
    const auto& lengths = *host.doc.blockLengths();
    CHECK(lengths[1].stretches.empty());
    REQUIRE(lengths[0].stretches.size() == 1);
    CHECK(lengths[0].stretches[0].factor == Approx(0.5));
    CHECK(lengths[0].stretches[0].frame.min.distanceTo({90, -5}) < 1e-9);
    CHECK_FALSE(lengths[0].stretches[0].atStart);
    host.undo.undo(host.doc);
    CHECK(host.doc.blockLengths()->front().stretches.empty());
}

TEST_CASE("Properties show and change the lengths of inserts", "[tools][block][lengths][properties]") {
    FakeHost host;
    REQUIRE(host.doc.defineBlock(shelf()));
    const auto block = host.doc.findBlock("Shelf");
    const std::array ids{
        host.doc.addEntity(Insert{block, {}, 1, 1, {}}), host.doc.addEntity(Insert{block, {0, 50}, 1, 1, {}})
    };
    const auto shown = [&](std::span<const model::EntityId> of) {
        const auto sheet = microcad::tools::describeSelection(host.doc, of);
        const auto row = std::ranges::find(sheet.rows, "length:Width", &microcad::tools::PropertyRow::key);
        REQUIRE(row != sheet.rows.end());
        return row->value ? std::get<double>(*row->value) : -1.0;
    };
    CHECK(shown(ids) == Approx(100));
    host.execute(makePropertyChange(host.doc, std::array{ids[0]}, "length:Width", 160.0));
    CHECK(shown(std::array{ids[0]}) == Approx(160));
    CHECK(shown(ids) == Approx(-1)); // they differ
    CHECK(host.doc.findEntity(ids[0])->boundingBox().width() == Approx(160));
    CHECK(host.doc.findEntity(ids[1])->boundingBox().width() == Approx(100));

    CHECK(makePropertyChange(host.doc, std::array{ids[0]}, "length:Width", 160.0) == nullptr);
    CHECK(makePropertyChange(host.doc, ids, "length:Width", -5.0) == nullptr);
    CHECK(makePropertyChange(host.doc, ids, "length:Depth", 5.0) == nullptr);
    host.execute(makePropertyChange(host.doc, ids, "length:Width", 900.0));
    CHECK(shown(ids) == Approx(300)); // as much as the block allows
}
