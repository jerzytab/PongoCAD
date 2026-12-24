// Named views in .mcad files.

#include <microcad/core/commands/Command.hpp>
#include <microcad/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
namespace native = microcad::io::native;

TEST_CASE("Named views are saved, but those of removed layouts are not", "[io][native][view]") {
    model::Document doc;
    const auto sheet = doc.makeLayout();
    doc.setLayouts({sheet});
    const model::NamedView hall{"Hala", {}, {{10, 20}, 400, 300, geo::Angle::fromDegrees(30.0)}};
    const model::NamedView title{"Tabelka", sheet.id, {{200, 30}, 150, 60, {}}};
    microcad::core::commands::SetViewsCommand change{{hall, title, {"Stary", {99}, {{}, 1, 1, {}}}}};
    change.execute(doc);

    const auto path = std::filesystem::temp_directory_path() / "microcad_test_views.mcad";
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

TEST_CASE("Hyperlinks are saved", "[io][native][hyperlink]") {
    model::Document doc;
    auto line = *doc.findEntity(doc.addEntity(geo::LineSegment{{0, 0}, {1, 1}}));
    line.hyperlink = std::make_shared<const model::Hyperlink>(model::Hyperlink{"https://example.com/ą?a=1&b=2", "Hala", "Opis"});
    doc.updateEntity(line);
    const auto path = std::filesystem::temp_directory_path() / "microcad_test_links.mcad";
    REQUIRE(native::saveFile(doc, path));
    const auto read = native::loadFile(path);
    std::filesystem::remove(path);
    REQUIRE(read);
    REQUIRE(read->entities().front().hyperlink);
    CHECK(*read->entities().front().hyperlink == *line.hyperlink);
}
