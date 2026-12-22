#include "fake_host.hpp"

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/tools/EntityProperties.hpp>
#include <microcad/tools/QuickSelect.hpp>
#include <microcad/tools/ToolInput.hpp>

#include <algorithm>

using namespace microcad::test;

TEST_CASE("PUNKT places one point, PUNKTYWIELE until Enter", "[tools][draw]") {
    FakeHost host;
    auto one = started(ToolKind::Point, host);
    one->onPoint(host, {1.0, 2.0});
    CHECK(one->isFinished());
    CHECK(geo::areClose(geometryOf<geo::Point>(host.doc.entities()[0]).position, geo::Vec2{1.0, 2.0}));

    auto many = started(ToolKind::PointMultiple, host);
    many->onPoint(host, {3.0, 0.0});
    many->onPoint(host, {4.0, 0.0});
    CHECK_FALSE(many->isFinished());
    many->finish(host);
    CHECK(many->isFinished());
    CHECK(host.doc.entityCount() == 3);
}

TEST_CASE("ELIPSA by axis ends, by centre and with a longer second axis", "[tools][draw]") {
    FakeHost host;
    auto tool = started(ToolKind::Ellipse, host);
    tool->onPoint(host, {0.0, 0.0});
    tool->onPoint(host, {10.0, 0.0});
    REQUIRE(tool->onNumber(host, 3.0, {5.0, 5.0}));
    CHECK(tool->isFinished());
    const auto byAxis = geometryOf<geo::Ellipse>(host.doc.entities()[0]);
    CHECK(geo::areClose(byAxis.center, geo::Vec2{5.0, 0.0}));
    CHECK(geo::isClose(byAxis.majorRadius(), 5.0));
    CHECK(geo::isClose(byAxis.minorRadius(), 3.0));
    CHECK(byAxis.isFull());

    auto centred = started(ToolKind::Ellipse, host);
    REQUIRE(applyTypedInput(*centred, host, "S", {0.0, 0.0}));
    centred->onPoint(host, {0.0, 0.0});
    centred->onPoint(host, {4.0, 0.0});
    centred->onPoint(host, {0.0, 9.0});
    const auto tall = geometryOf<geo::Ellipse>(host.doc.entities()[1]);
    CHECK(geo::areClose(tall.center, geo::Vec2{0.0, 0.0}));
    CHECK(geo::isClose(tall.majorRadius(), 9.0));
    CHECK(geo::isClose(tall.minorRadius(), 4.0));
}

TEST_CASE("LUKELIPT keeps the part between the two angles", "[tools][draw]") {
    FakeHost host;
    auto tool = started(ToolKind::EllipseArc, host);
    tool->onPoint(host, {-10.0, 0.0});
    tool->onPoint(host, {10.0, 0.0});
    REQUIRE(tool->onNumber(host, 5.0, {0.0, 5.0}));
    CHECK_FALSE(tool->isFinished());
    REQUIRE(tool->onNumber(host, 0.0, {0.0, 0.0}));
    tool->onPoint(host, {0.0, 50.0});
    CHECK(tool->isFinished());
    const auto arc = geometryOf<geo::Ellipse>(host.doc.entities()[0]);
    CHECK(geo::areClose(arc.startPoint(), geo::Vec2{10.0, 0.0}));
    CHECK(geo::areClose(arc.endPoint(), geo::Vec2{0.0, 5.0}));
}

TEST_CASE("TEKST makes one object per line and remembers the height", "[tools][text]") {
    FakeHost host;
    auto tool = started(ToolKind::TextSingle, host);
    tool->onPoint(host, {10.0, 20.0});
    REQUIRE(tool->onNumber(host, 5.0, {}));
    CHECK_FALSE(tool->wantsText());
    tool->finish(host); // rotation <0>
    REQUIRE(tool->wantsText());
    tool->onText(host, "Pierwszy Wiersz");
    tool->onText(host, "drugi");
    tool->onText(host, "");
    CHECK(tool->isFinished());

    REQUIRE(host.doc.entityCount() == 2);
    const auto& first = geometryOf<geo::Text>(host.doc.entities()[0]);
    const auto& second = geometryOf<geo::Text>(host.doc.entities()[1]);
    CHECK(first.content == "Pierwszy Wiersz");
    CHECK(geo::isClose(first.height, 5.0));
    CHECK(geo::areClose(second.position, geo::Vec2{10.0, 20.0 - 25.0 / 3.0}));
    CHECK(geo::isClose(host.toolSettings.textHeight, 5.0));
}

TEST_CASE("WTEKST opens a text in the frame of two corners", "[tools][text]") {
    FakeHost host;
    auto tool = started(ToolKind::TextMultiline, host);
    tool->onPoint(host, {10.0, 0.0});
    REQUIRE(applyTypedInput(*tool, host, "W", {}));
    CHECK_FALSE(tool->onNumber(host, 0.0, {}));
    REQUIRE(tool->onNumber(host, 5.0, {}));
    CHECK(geo::isClose(host.toolSettings.textHeight, 5.0));
    REQUIRE(applyTypedInput(*tool, host, "U", {}));
    CHECK_FALSE(applyTypedInput(*tool, host, "XX", {}));
    REQUIRE(applyTypedInput(*tool, host, "GP", {}));
    CHECK(tool->preview(host.doc, {}, {50.0, 20.0}).shapes.size() == 2);
    tool->onPoint(host, {50.0, 20.0});
    CHECK(tool->isFinished());
    CHECK(host.doc.entityCount() == 0); // only when something is typed
    REQUIRE(host.opened.size() == 1);
    const auto& text = host.opened.front();
    CHECK(geo::areClose(text.position, geo::Vec2{50.0, 20.0}));
    CHECK(text.alignH == geo::TextAlignH::Right);
    CHECK(text.alignV == geo::TextAlignV::Top);
    CHECK(geo::isClose(text.columnWidth, 40.0));
    CHECK(geo::isClose(text.height, 5.0));
}

TEST_CASE("WTEKST turned or of a given width", "[tools][text]") {
    FakeHost host;
    auto tool = started(ToolKind::TextMultiline, host);
    tool->onPoint(host, {0.0, 0.0});
    REQUIRE(applyTypedInput(*tool, host, "O", {}));
    REQUIRE(tool->onNumber(host, 90.0, {}));
    tool->onPoint(host, {5.0, 30.0}); // 30 along the text, 5 down from its top
    REQUIRE(host.opened.size() == 1);
    CHECK(geo::areClose(host.opened[0].position, geo::Vec2{0.0, 0.0}));
    CHECK(geo::isClose(host.opened[0].columnWidth, 30.0));

    tool = started(ToolKind::TextMultiline, host);
    tool->onPoint(host, {1.0, 2.0});
    REQUIRE(applyTypedInput(*tool, host, "E", {}));
    REQUIRE(tool->onNumber(host, 0.0, {}));
    REQUIRE(host.opened.size() == 2);
    CHECK(geo::areClose(host.opened[1].position, geo::Vec2{1.0, 2.0}));
    CHECK(geo::isClose(host.opened[1].columnWidth, 0.0));
}

TEST_CASE("Text left without content adds nothing", "[tools][text]") {
    FakeHost host;
    auto tool = started(ToolKind::TextSingle, host);
    tool->onPoint(host, {0.0, 0.0});
    CHECK_FALSE(tool->onNumber(host, 0.0, {}));
    tool->finish(host);
    tool->finish(host);
    tool->onText(host, "  ");
    CHECK(tool->isFinished());
    CHECK(host.doc.entityCount() == 0);
}

TEST_CASE("Text content, height and ellipse radii are editable properties", "[tools][properties]") {
    FakeHost host;
    const std::vector textId{host.doc.addEntity(geo::Text{{0.0, 0.0}, 2.5, geo::Angle{}, "a\nb"})};
    const auto sheet = describeSelection(host.doc, textId);
    CHECK(sheet.title == "Tekst");
    const auto row = std::ranges::find_if(sheet.rows, [](const auto& r) { return r.key == "content"; });
    REQUIRE(row != sheet.rows.end());
    CHECK(std::get<std::string>(*row->value) == "a\\Pb");

    host.execute(makePropertyChange(host.doc, textId, "content", std::string{"x\\Py"}));
    CHECK(geometryOf<geo::Text>(host.doc.entities()[0]).content == "x\ny");
    CHECK(makePropertyChange(host.doc, textId, "content", std::string{"x\\Py"}) == nullptr);
    CHECK(makePropertyChange(host.doc, textId, "content", std::string{" "}) == nullptr);
    CHECK(makePropertyChange(host.doc, textId, "height", -1.0) == nullptr);

    const std::vector ellipse{host.doc.addEntity(geo::Ellipse{{0.0, 0.0}, {5.0, 0.0}, 0.6, {}, {}})};
    CHECK(describeSelection(host.doc, ellipse).title == "Elipsa");
    host.execute(makePropertyChange(host.doc, ellipse, "minorRadius", 8.0));
    const auto changed = geometryOf<geo::Ellipse>(*host.doc.findEntity(ellipse.front()));
    CHECK(geo::isClose(changed.majorRadius(), 8.0));
    CHECK(geo::isClose(changed.minorRadius(), 5.0));

    QuickSelectQuery query;
    query.type = QuickSelectType::Text;
    CHECK(quickSelect(host.doc, query, {}) == textId);
}

TEST_CASE("ZAOKRAGL refuses text and ellipses", "[tools][edit]") {
    FakeHost host;
    host.doc.addEntity(geo::Text{{0.0, 0.0}, 5.0, geo::Angle{}, "HHH"});
    auto tool = started(ToolKind::Fillet, host);
    tool->onPoint(host, {2.0, 2.0});
    tool->onPoint(host, {2.0, 2.0});
    CHECK(host.doc.entityCount() == 1);
    CHECK_FALSE(host.undo.canUndo());
}

TEST_CASE("New texts take the current style; its fixed height is not asked for", "[tools][text]") {
    FakeHost host;
    auto table = host.doc.textStyles();
    table.styles.push_back({"Opis", "ISOCPEUR", 7.0, 0.8, {}});
    table.current = 1;
    host.doc.setTextStyles(table);

    auto tool = started(ToolKind::TextMultiline, host);
    tool->onPoint(host, {0.0, 0.0});
    tool->onPoint(host, {10.0, -5.0});
    REQUIRE(host.opened.size() == 1);
    CHECK(host.opened[0].style.name == "Opis");
    CHECK(geo::isClose(host.opened[0].height, 7.0));
    auto single = started(ToolKind::TextSingle, host);
    single->onPoint(host, {0.0, 0.0});
    CHECK_FALSE(single->wantsText()); // the angle is still asked for
    single->finish(host);
    single->onText(host, "Opis");
    single->finish(host);
    REQUIRE(host.doc.entityCount() == 1);
    for (const auto& entity : host.doc.entities()) {
        const auto& text = geometryOf<geo::Text>(entity);
        CHECK(text.style.name == "Opis");
        CHECK(geo::isClose(text.height, 7.0));
    }
    CHECK(geo::isClose(host.toolSettings.textHeight, 2.5)); // the remembered height is left alone
}

TEST_CASE("Text style, width factor and slant are editable properties", "[tools][properties][text]") {
    FakeHost host;
    auto table = host.doc.textStyles();
    table.styles.push_back({"Opis", "ISOCPEUR", 0.0, 0.8, geo::Angle::fromDegrees(10.0)});
    host.doc.setTextStyles(table);
    const std::vector id{host.doc.addEntity(geo::Text{{0.0, 0.0}, 2.5, geo::Angle{}, "a"})};
    const auto text = [&]() -> const geo::Text& { return geometryOf<geo::Text>(host.doc.entities()[0]); };

    host.execute(makePropertyChange(host.doc, id, "width_factor", 1.5));
    CHECK(geo::isClose(text().shownWidthFactor(), 1.5));
    CHECK(makePropertyChange(host.doc, id, "width_factor", 0.0) == nullptr);
    CHECK(makePropertyChange(host.doc, id, "oblique", 86.0) == nullptr);
    CHECK(makePropertyChange(host.doc, id, "text_style", std::string{"nie ma"}) == nullptr);

    host.execute(makePropertyChange(host.doc, id, "text_style", std::string{"Opis"}));
    CHECK(text().style.font == "ISOCPEUR");
    CHECK(geo::isClose(text().shownWidthFactor(), 0.8));
    const auto sheet = describeSelection(host.doc, id);
    const auto row = std::ranges::find_if(sheet.rows, [](const auto& r) { return r.key == "text_style"; });
    REQUIRE(row != sheet.rows.end());
    CHECK(std::get<std::string>(*row->value) == "Opis");
}
