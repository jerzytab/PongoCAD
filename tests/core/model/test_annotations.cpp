#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Annotations.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Document.hpp>

#include <catch2/catch_test_macros.hpp>

#include <memory>

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
namespace commands = microcad::core::commands;

namespace {

const geo::BoundingBox kAll{{-10'000.0, -10'000.0}, {10'000.0, 10'000.0}};

/// 2.5 mm high on paper.
geo::Text note(std::vector<double> scales, double shown) {
    geo::Text text;
    text.content = "Opis";
    text.height = 2.5 / shown;
    text.annotation.setScales(std::move(scales));
    text.annotation.shown = shown;
    return text;
}

const geo::Text& textAt(const model::Document& doc, std::size_t i) {
    return std::get<geo::Text>(doc.entities()[i].geometry);
}

void setScale(model::Document& doc, commands::UndoStack& undo, double scale, bool addScales = false) {
    undo.executeAndPush(std::make_unique<commands::SetAnnotationCommand>(model::AnnotationSettings{.scale = scale, .addScales = addScales}), doc);
}

} // namespace

TEST_CASE("A new annotation scale resizes the objects that have it", "[core][annotation]") {
    model::Document doc;
    commands::UndoStack undo;
    setScale(doc, undo, 0.02);
    doc.addEntity(note({0.02, 0.01}, 0.02));
    doc.addEntity(note({0.02}, 0.02));
    REQUIRE(geo::isClose(textAt(doc, 0).height, 125.0));

    setScale(doc, undo, 0.01);
    CHECK(geo::isClose(textAt(doc, 0).height, 250.0));
    CHECK(geo::isClose(textAt(doc, 1).height, 125.0)); // not one of its scales
    undo.undo(doc);
    CHECK(geo::isClose(textAt(doc, 0).height, 125.0));
    CHECK(geo::isSameScale(doc.annotation().scale, 0.02));

    setScale(doc, undo, 0.005, true);
    CHECK(textAt(doc, 1).annotation.has(0.005));
    CHECK(geo::isClose(textAt(doc, 1).height, 500.0));
    undo.undo(doc);
    CHECK_FALSE(textAt(doc, 1).annotation.has(0.005));
}

TEST_CASE("The model may hide objects without the current scale", "[core][annotation]") {
    model::Document doc;
    doc.setAnnotation({.scale = 0.02});
    doc.addEntity(note({0.02}, 0.02));
    doc.addEntity(note({0.01}, 0.01));
    doc.addEntity(geo::Circle{{0.0, 0.0}, 5.0});
    CHECK(doc.queryEntities(kAll).size() == 3);
    doc.setAnnotation({.scale = 0.02, .allVisible = false});
    CHECK(doc.queryEntities(kAll).size() == 2);
    doc.setAnnotation({.scale = 0.01, .allVisible = false});
    CHECK(doc.queryEntities(kAll).size() == 2);
}

TEST_CASE("A view of another scale shows annotations as large on paper", "[core][annotation]") {
    model::Document doc;
    doc.setAnnotation({.scale = 0.02});
    doc.addEntity(note({0.02, 0.01}, 0.02));
    doc.addEntity(note({0.02}, 0.02));
    geo::Dimension d;
    d.second = {1000.0, 0.0};
    d.linePoint = {0.0, 300.0};
    d.style.scale = 7.0; // has no say
    d.annotation = textAt(doc, 0).annotation;
    doc.addEntity(d);

    const auto seen = model::modelAtScale(doc, kAll, 0.01);
    REQUIRE(seen.objects.size() == 2);
    CHECK(geo::isClose(std::get<geo::Text>(seen.objects[0]->geometry).height * 0.01, 2.5));
    const auto& dimension = std::get<geo::Dimension>(seen.objects[1]->geometry);
    CHECK(geo::isClose(dimension.parts().text.height * 0.01, dimension.style.textHeight));
    CHECK(model::modelAtScale(doc, kAll, 0.02).objects.size() == 3);
    CHECK(model::modelAtScale(doc, kAll, 0.5).objects.empty());
}

TEST_CASE("An annotative block is kept as on paper", "[core][annotation][blocks]") {
    model::Document doc;
    commands::UndoStack undo;
    doc.setAnnotation({.scale = 0.02});
    const auto id = doc.addEntity(geo::Circle{{100.0, 0.0}, 200.0});
    auto made = commands::makeBlockCommand(
        doc, {.name = "Znak", .base = {100.0, 0.0}, .objects = {id}, .afterwards = commands::BlockRequest::Objects::Convert, .traits = {.description = {}, .annotative = true}}
    );
    REQUIRE(made.has_value());
    undo.executeAndPush(std::move(*made), doc);
    const auto block = doc.findBlock("Znak");
    REQUIRE(block);
    CHECK(geo::isClose(std::get<geo::Circle>(block->entities.front().geometry).radius, 4.0));
    const auto& insert = std::get<model::Insert>(doc.entities().front().geometry);
    CHECK(geo::isClose(insert.scaleX, 50.0));
    CHECK(insert.annotation.has(0.02));
    setScale(doc, undo, 0.01, true);
    CHECK(geo::isClose(std::get<model::Insert>(doc.entities().front().geometry).scaleX, 100.0));
}
