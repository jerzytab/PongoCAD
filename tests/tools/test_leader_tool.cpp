#include "fake_host.hpp"

#include <microcad/core/geometry/Leader.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/tools/EntityProperties.hpp>
#include <microcad/tools/QuickSelect.hpp>
#include <microcad/tools/ToolInput.hpp>

using namespace microcad::test;

TEST_CASE("WLODN takes points, then the lines of the text", "[tools][leader]") {
    FakeHost host;
    auto tool = started(ToolKind::Leader, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {0, 0}); // the same point again is refused
    tool->onPoint(host, {99, 99});
    REQUIRE(applyTypedInput(*tool, host, "C", {0, 0}));
    tool->onPoint(host, {10, 10});
    CHECK(tool->preview(host.doc, {}, {20, 20}).shapes.size() == 1);
    CHECK_FALSE(tool->wantsText());
    tool->finish(host);
    CHECK(tool->wantsText());
    tool->onText(host, "Stal S235");
    tool->onTextChanged("gr. 5");
    tool->finish(host);
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 1);
    const auto& leader = geometryOf<geo::Leader>(host.doc.entities().back());
    REQUIRE(leader.points.size() == 2);
    CHECK(geo::areClose(leader.points[1], {10, 10}));
    CHECK(leader.text == "Stal S235\ngr. 5");
    CHECK(leader.style == host.doc.currentDimensionStyle());
    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 0);
}

TEST_CASE("WLODN without a second point draws nothing, without a text only an arrow", "[tools][leader]") {
    FakeHost host;
    auto tool = started(ToolKind::Leader, host);
    tool->onPoint(host, {0, 0});
    tool->finish(host);
    CHECK(tool->isFinished());
    CHECK(host.doc.entityCount() == 0);

    tool = started(ToolKind::Leader, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {5, 0});
    tool->finish(host);
    tool->onText(host, "");
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 1);
    CHECK(geometryOf<geo::Leader>(host.doc.entities().back()).text.empty());
}

TEST_CASE("Properties change the text, style, angle and tip of a leader", "[tools][leader][properties]") {
    FakeHost host;
    auto styles = host.doc.dimensionStyles();
    styles.styles.push_back(styles.styles[0]);
    styles.styles.back().name = "Duży";
    styles.styles.back().scale = 4.0;
    host.doc.setDimensionStyles(styles);
    geo::Leader leader;
    leader.points = {{0, 0}, {10, 10}};
    leader.text = "a\nb";
    leader.style = host.doc.currentDimensionStyle();
    const std::vector ids{host.doc.addEntity(leader)};
    const auto now = [&] { return geometryOf<geo::Leader>(*host.doc.findEntity(ids[0])); };
    const auto change = [&](const char* key, PropertyValue value) {
        INFO(key);
        auto command = makePropertyChange(host.doc, ids, key, value);
        REQUIRE(command != nullptr);
        host.execute(std::move(command));
    };
    CHECK(describeSelection(host.doc, ids).title == "Linia odniesienia");
    change("content", std::string{"jeden\\Pdwa"});
    CHECK(now().text == "jeden\ndwa");
    change("dim_style", std::string{"Duży"});
    CHECK(now().style.scale == 4.0);
    change("rotation", 90.0);
    CHECK(geo::isClose(now().rotation.degrees(), 90.0));
    change("tip.x", -5.0);
    CHECK(geo::areClose(now().points[0], {-5, 0}));
    CHECK(makePropertyChange(host.doc, ids, "tip.x", -5.0) == nullptr);
    change("content", std::string{});
    CHECK(now().text.empty());

    host.doc.addEntity(geo::Circle{{0, 0}, 1});
    QuickSelectQuery query;
    query.type = QuickSelectType::Leader;
    CHECK(quickSelect(host.doc, query, {}) == ids);
}
