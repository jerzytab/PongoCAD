#include <opencad2d/core/commands/Command.hpp>
#include <opencad2d/core/geometry/Text.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/core/model/Document.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <memory>
#include <string>
#include <variant>

namespace geo = opencad2d::core::geometry;
namespace commands = opencad2d::core::commands;
using geo::Angle;
using geo::isClose;
using geo::Text;
using geo::TextStyle;
using opencad2d::core::model::Document;

namespace {

const Text& textAt(const Document& doc, std::size_t index) {
    return std::get<Text>(doc.entities()[index].geometry);
}

double frameWidth(const Text& text) {
    return text.corners()[0].distanceTo(text.corners()[1]);
}

} // namespace

TEST_CASE("Each measured font has its own widths", "[core][geometry][text]") {
    REQUIRE(geo::measuredFonts().size() > 10);
    CHECK(geo::measuredFonts().front() == "Arial");
    CHECK(isClose(geo::textAdvance("iW", "Courier New"), 1200.0 / 571.0));
    CHECK(isClose(geo::textAdvance("H", "isocpeur"), 516.0 / 645.0)); // case does not matter
    CHECK(geo::textAdvance("Opis", "Arial Narrow") < geo::textAdvance("Opis"));
    CHECK(isClose(geo::textAdvance("Opis", "Nieznany"), geo::textAdvance("Opis")));
    CHECK(isClose(geo::textAdvance("⌀\u00a0", "Verdana"), geo::textAdvance("Ø ", "Verdana")));
    for (const auto font : geo::measuredFonts()) {
        INFO(font);
        for (const char* one : {" ", "~", "ą", "…"}) {
            CHECK(geo::textAdvance(one, font) > 0.1);
        }
    }
}

TEST_CASE("Width factor and slant shape the text frame", "[core][geometry][text]") {
    Text text{{0.0, 0.0}, 10.0, Angle{}, "HHHH"};
    const double plain = frameWidth(text);
    text.style.widthFactor = 0.5;
    CHECK(isClose(frameWidth(text), 0.5 * plain));
    text.setWidthFactor(2.0); // its own
    CHECK(isClose(frameWidth(text), 2.0 * plain));
    text.setWidthFactor(0.5);
    CHECK_FALSE(text.widthFactor.has_value());

    text.style.oblique = Angle::fromDegrees(45.0);
    CHECK(isClose(frameWidth(text), 0.5 * plain + 10.0));
    CHECK(isClose(text.corners()[0].x, 0.0));
    text.setOblique(Angle::fromDegrees(-45.0));
    CHECK(isClose(text.corners()[0].x, -10.0));
}

TEST_CASE("Text style change restyles texts and dimensions and can be undone", "[model][text]") {
    Document doc;
    commands::UndoStack undo;
    doc.addEntity(Text{{0.0, 0.0}, 5.0, Angle{}, "HHHH"});
    Text own{{0.0, 50.0}, 5.0, Angle{}, "HHHH"};
    own.widthFactor = 0.8;
    doc.addEntity(own);
    geo::Dimension d;
    d.first = {0.0, 100.0};
    d.second = {40.0, 100.0};
    d.linePoint = {20.0, 110.0};
    doc.addEntity(d);

    auto table = doc.textStyles();
    table.styles[0].font = "ISOCPEUR";
    table.styles[0].widthFactor = 0.8;
    table.styles[0].fixedHeight = 7.0;
    undo.executeAndPush(std::make_unique<commands::SetTextStylesCommand>(table), doc);
    CHECK(textAt(doc, 0).style.font == "ISOCPEUR");
    CHECK(isClose(textAt(doc, 0).shownWidthFactor(), 0.8));
    CHECK(isClose(textAt(doc, 0).height, 5.0)); // a height once given stays
    CHECK(doc.currentDimensionStyle().textStyle == table.styles[0]);
    const auto parts = std::get<geo::Dimension>(doc.entities()[2].geometry).parts();
    CHECK(parts.text.style.font == "ISOCPEUR");
    CHECK(isClose(parts.text.height, 7.0));

    undo.undo(doc);
    CHECK(textAt(doc, 0).style == TextStyle{});
    CHECK(isClose(textAt(doc, 0).shownWidthFactor(), 1.0));
    CHECK(isClose(textAt(doc, 1).shownWidthFactor(), 0.8)); // its own all along
    CHECK(doc.currentDimensionStyle().textStyle == TextStyle{});
    CHECK(isClose(std::get<geo::Dimension>(doc.entities()[2].geometry).parts().text.height, 2.5));
}

TEST_CASE("A text brings its style along and the search sees the new frame", "[model][text]") {
    Document doc;
    Text text{{0.0, 0.0}, 5.0, Angle{}, "HHHH"};
    text.style.name = "Opis";
    text.style.widthFactor = 0.1;
    doc.addEntity(text);
    REQUIRE(doc.findTextStyle("OPIS") != nullptr);
    CHECK(doc.currentTextStyle().name == "Standard");
    CHECK(doc.queryEntities({{15.0, 1.0}, {16.0, 2.0}}).empty());

    auto table = doc.textStyles();
    table.styles[1].widthFactor = 1.0;
    doc.setTextStyles(table);
    CHECK(doc.queryEntities({{15.0, 1.0}, {16.0, 2.0}}).size() == 1);

    doc.setTextStyles({{}, 0}); // ignored
    CHECK(doc.textStyles().styles.size() == 2);
}
