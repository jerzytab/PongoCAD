// Centre marks, gaps in dimensions and viewports keep what they follow in files.

#include <pongocad/core/model/Associations.hpp>
#include <pongocad/core/model/DimensionBreaks.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;

namespace {

std::ptrdiff_t held(const model::Document& doc, auto what) {
    return std::ranges::count_if(doc.entities(), [&](const auto& e) { return e.links && what(*e.links); });
}

void link(model::Document& doc, model::EntityId id) {
    doc.setLinks(id, model::linksOf(doc, *doc.findEntity(id)));
    REQUIRE(doc.findEntity(id)->links);
}

model::Document sample() {
    model::Document doc;
    doc.addEntity(geo::Circle{{100, 100}, 30});
    link(doc, doc.addEntity(geo::LineSegment{{97.5, 100}, {102.5, 100}}));
    link(doc, doc.addEntity(geo::LineSegment{{103.75, 100}, {132.5, 100}}));
    doc.addEntity(geo::LineSegment{{100, 97.5}, {100, 102.5}}); // looks the same, follows nothing

    doc.addEntity(geo::LineSegment{{30, 10}, {30, 30}});
    geo::Dimension d;
    d.first = {0, 0};
    d.second = {100, 0};
    d.linePoint = {50, 20};
    const auto broken = doc.addEntity(d);
    d.breaks = model::breaksFor(doc, *doc.findEntity(broken));
    REQUIRE(d.breaks.size() == 1);
    auto after = *doc.findEntity(broken);
    after.geometry = d;
    doc.updateEntity(after);
    link(doc, broken);

    const auto layout = doc.makeLayout();
    doc.setLayouts({layout});
    doc.setCurrentSpace(layout.id);
    geo::Polyline shape;
    shape.closed = true;
    shape.vertices = {{{100, 60}, 0.0}, {{200, 60}, 0.0}, {{200, 140}, 0.0}};
    doc.addEntity(shape);
    const auto view = model::SheetView{{100, 100}, 100, 80, {500, 200}, 0.5};
    link(doc, doc.addEntity(view.clippedTo({{100, 60}, {200, 60}, {200, 140}})));
    return doc;
}

} // namespace

TEST_CASE("Files keep what centre marks, gaps and viewports follow", "[io][links]") {
    auto doc = sample();
    const auto check = [&](const model::Document& read) {
        CHECK(held(read, [](const auto& links) { return links.centred.has_value(); }) == 2);
        CHECK(held(read, [](const auto& links) { return links.crossed.size() == 1; }) == 1);
        CHECK(held(read, [](const auto& links) { return links.frame.isValid(); }) == 1);
        CHECK(read.entityCount() == doc.entityCount());
    };
    const auto native = pongocad::io::native::deserialize(pongocad::io::native::serialize(doc));
    REQUIRE(native.has_value());
    check(*native);

    const auto path = std::filesystem::temp_directory_path() / "pongocad_followers.dxf";
    REQUIRE(pongocad::io::dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto dxf = pongocad::io::dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(dxf.has_value());
    check(dxf->document);
}
