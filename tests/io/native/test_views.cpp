// Named views in .pongo files.

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace native = pongocad::io::native;

TEST_CASE("Named views are saved, but those of removed layouts are not", "[io][native][view]") {
    model::Document doc;
    const auto sheet = doc.makeLayout();
    doc.setLayouts({sheet});
    const model::NamedView hall{"Hala", {}, {{10, 20}, 400, 300, geo::Angle::fromDegrees(30.0)}};
    const model::NamedView title{"Tabelka", sheet.id, {{200, 30}, 150, 60, {}}};
    pongocad::core::commands::SetViewsCommand change{{hall, title, {"Stary", {99}, {{}, 1, 1, {}}}}};
    change.execute(doc);

    const auto path = std::filesystem::temp_directory_path() / "pongocad_test_views.pongo";
    REQUIRE(native::saveFile(doc, path));
    const auto read = native::loadFile(path);
    REQUIRE(read);
    CHECK(read->namedViews() == std::vector{hall, title});

    change.undo(doc);
    REQUIRE(native::saveFile(doc, path));
    std::ifstream in{path, std::ios::binary};
    const std::string text{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    CHECK_FALSE(text.contains("named_views")); // older versions can open it
    in.close();
    std::filesystem::remove(path);
}

TEST_CASE("Parts of the screen are saved, now and under names", "[io][native][view]") {
    model::Document doc;
    const auto before = doc.revision();
    const model::ScreenPart left{{{0, 0}, {0.4, 1}}, {{10, 20}, 400, 300, geo::Angle::fromDegrees(30.0)}};
    const model::ScreenPart right{{{0.4, 0}, {1, 1}}, {{1, 2}, 4, 3, {}}};
    doc.setScreenParts({left, right});
    CHECK(doc.revision() == before + 1);
    doc.setScreenParts({left, {right.frame, left.area}}); // looked around
    CHECK(doc.revision() == before + 1);
    pongocad::core::commands::SetNamedScreenPartsCommand change{{{"Całość i detal", {right, left}}, {"Jedna", {{{{0, 0}, {1, 1}}, right.area}}}}};
    change.execute(doc);

    const auto text = native::serialize(doc);
    const auto read = native::deserialize(text);
    REQUIRE(read);
    REQUIRE(model::haveSameFrames(read->screenParts(), doc.screenParts()));
    CHECK(read->screenParts()[1].area == left.area);
    REQUIRE(read->namedScreenParts().size() == 2);
    CHECK(read->namedScreenParts()[0].name == "Całość i detal");
    CHECK(read->namedScreenParts()[0].parts[0].area == right.area);
    CHECK(model::haveSameFrames(read->namedScreenParts()[0].parts, std::vector{right, left}));

    change.undo(doc);
    doc.setScreenParts({});
    CHECK_FALSE(native::serialize(doc).contains("screen_parts")); // older versions can open it
}

TEST_CASE("Parts of the screen have to fit together", "[io][native][view]") {
    const model::ViewArea area{{}, 1, 1, {}};
    const model::ScreenPart half{{{0, 0}, {0.5, 1}}, area};
    CHECK(model::areScreenParts(std::vector{half, {{{0.5, 0}, {1, 1}}, area}}));
    CHECK_FALSE(model::areScreenParts({}));
    CHECK_FALSE(model::areScreenParts(std::vector{half, {{{0.4, 0}, {1, 1}}, area}}));
    CHECK_FALSE(model::areScreenParts(std::vector<model::ScreenPart>{{{{0, 0}, {1.5, 1}}, area}}));
    CHECK_FALSE(model::areScreenParts(std::vector<model::ScreenPart>{{{{0, 0}, {1, 1}}, {}}}));
}

TEST_CASE("Hyperlinks are saved", "[io][native][hyperlink]") {
    model::Document doc;
    auto line = *doc.findEntity(doc.addEntity(geo::LineSegment{{0, 0}, {1, 1}}));
    line.hyperlink = std::make_shared<const model::Hyperlink>(model::Hyperlink{"https://example.com/ą?a=1&b=2", "Hala", "Opis"});
    doc.updateEntity(line);
    const auto path = std::filesystem::temp_directory_path() / "pongocad_test_links.pongo";
    REQUIRE(native::saveFile(doc, path));
    const auto read = native::loadFile(path);
    std::filesystem::remove(path);
    REQUIRE(read);
    REQUIRE(read->entities().front().hyperlink);
    CHECK(*read->entities().front().hyperlink == *line.hyperlink);
}
