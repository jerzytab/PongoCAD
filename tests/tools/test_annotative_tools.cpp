#include "fake_host.hpp"

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Annotations.hpp>
#include <microcad/tools/EntityProperties.hpp>
#include <microcad/tools/ToolInput.hpp>

#include <algorithm>

using namespace microcad::test;

namespace {

/// 1:50 with annotative styles.
void annotate(FakeHost& host) {
    host.doc.setAnnotation({.scale = 0.02});
    auto texts = host.doc.textStyles();
    texts.styles.front().annotative = true;
    host.doc.setTextStyles(texts);
    auto dimensions = host.doc.dimensionStyles();
    dimensions.styles.front().annotative = true;
    host.doc.setDimensionStyles(dimensions);
}

const PropertyRow* rowOf(const PropertySheet& sheet, std::string_view key) {
    const auto it = std::ranges::find(sheet.rows, key, &PropertyRow::key);
    return it != sheet.rows.end() ? &*it : nullptr;
}

} // namespace

TEST_CASE("A new annotative text has its height on paper", "[tools][annotation]") {
    FakeHost host;
    annotate(host);
    auto tool = started(ToolKind::TextSingle, host);
    tool->onPoint(host, {10.0, 20.0});
    REQUIRE(tool->onNumber(host, 5.0, {}));
    tool->finish(host);
    tool->onText(host, "Opis");
    tool->onText(host, "");
    REQUIRE(host.doc.entityCount() == 1);
    const auto& text = std::get<geo::Text>(host.doc.entities().front().geometry);
    CHECK(geo::isClose(text.height, 250.0));
    CHECK(text.annotation.has(0.02));
    CHECK(geo::isClose(host.toolSettings.textHeight, 5.0));
}

TEST_CASE("A new annotative dimension is sized for the scale", "[tools][annotation]") {
    FakeHost host;
    annotate(host);
    auto tool = started(ToolKind::DimLinear, host);
    tool->onPoint(host, {0.0, 0.0});
    tool->onPoint(host, {1000.0, 0.0});
    tool->onPoint(host, {500.0, 400.0});
    REQUIRE(host.doc.entityCount() == 1);
    const auto& d = std::get<geo::Dimension>(host.doc.entities().front().geometry);
    CHECK(geo::isClose(d.parts().text.height, d.style.textHeight * 50.0));
}

TEST_CASE("Properties make a text annotative and change its scales", "[tools][annotation][properties]") {
    FakeHost host;
    host.doc.setAnnotation({.scale = 0.02});
    geo::Text text;
    text.content = "Opis";
    text.height = 125.0;
    const std::vector ids{host.doc.addEntity(text)};
    const auto change = [&](std::string_view key, const PropertyValue& value) {
        auto command = makePropertyChange(host.doc, ids, key, value);
        REQUIRE(command != nullptr);
        host.execute(std::move(command));
    };
    const auto now = [&]() -> const geo::Text& { return std::get<geo::Text>(host.doc.entities().front().geometry); };

    CHECK(rowOf(describeSelection(host.doc, ids), "annotation_scales") == nullptr);
    change("annotative", true);
    CHECK(geo::isClose(now().height, 125.0));
    const auto sheet = describeSelection(host.doc, ids);
    REQUIRE(rowOf(sheet, "paper_height") != nullptr);
    CHECK(geo::isClose(std::get<double>(*rowOf(sheet, "paper_height")->value), 2.5));
    CHECK(std::get<std::string>(*rowOf(sheet, "annotation_scales")->value) == "1:50");

    change("annotation_scales", std::string{"1:50; 1:100"});
    CHECK(now().annotation.scales.size() == 2);
    CHECK(makePropertyChange(host.doc, ids, "annotation_scales", std::string{"abc"}) == nullptr);
    change("paper_height", 5.0);
    CHECK(geo::isClose(now().height, 250.0));
    change("annotative", false);
    CHECK_FALSE(now().annotation.isOn());
    CHECK(geo::isClose(now().height, 250.0));
}
