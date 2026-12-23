// Linetypes and hatch patterns from the files of AutoCAD.

#include <microcad/io/patterns/PatternFile.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <initializer_list>
#include <string>

using namespace microcad::io::patterns;
namespace geo = microcad::core::geometry;

namespace {

/// A compiled file with one shape, "BOX", numbered 1, and what is given.
std::string shapeFile(std::initializer_list<int> code) {
    std::string entry{"BOX"};
    entry += '\0';
    for (const int byte : code) {
        entry += static_cast<char>(byte);
    }
    std::string out{"AutoCAD-86 shapes 1.0\r\n\x1a"};
    for (const int byte : {1, 0, 1, 0, 1, 0, 1, 0, static_cast<int>(entry.size()), 0}) {
        out += static_cast<char>(byte);
    }
    return out + entry + "EOF";
}

Shape shapeOf(std::initializer_list<int> code) {
    const auto shapes = readShapes(shapeFile(code));
    REQUIRE(shapes);
    return shapes->contains("BOX") ? shapes->at("BOX") : Shape{};
}

} // namespace

TEST_CASE("Shapes are drawn from their bytes", "[io][patterns]") {
    // Up 1, right 2, down 2, left 2, up 1.
    const auto box = shapeOf({0x14, 0x20, 0x2C, 0x28, 0x14, 0});
    REQUIRE(box.size() == 1);
    REQUIRE(box[0].size() == 6);
    CHECK(geo::areClose(box[0][2], {2, 1}));
    CHECK(geo::areClose(box[0].back(), {0, 0}));

    // A tick on both sides, the pen up between them.
    const auto ticks = shapeOf({0x14, 0x02, 0x1C, 0x01, 0x1C, 0});
    REQUIRE(ticks.size() == 2);
    CHECK(geo::areClose(ticks[1].front(), {0, 0}));
    CHECK(geo::areClose(ticks[1].back(), {0, -1}));

    // Half a circle over the line, clockwise from its left end.
    const auto half = shapeOf({0x0A, 2, 0xC4, 0});
    REQUIRE(half.size() == 1);
    CHECK(geo::areClose(half[0].back(), {4, 0}));
    CHECK(geo::areClose(half[0][half[0].size() / 2], {2, 2}));
    // The same with a bulge, to the right of the chord when positive.
    const auto bulge = shapeOf({0x0C, 4, 0, 0x81, 0});
    REQUIRE(bulge.size() == 1);
    CHECK(geo::areClose(bulge[0].back(), {4, 0}));
    CHECK(geo::areClose(bulge[0][bulge[0].size() / 2], {2, 2}));

    // Halved, two steps, then back to the kept place; the skipped one is for texts written down.
    const auto steps = shapeOf({0x03, 2, 0x05, 0x09, 2, 4, 2, 0xFC, 0, 0, 0x06, 0x0E, 0x10, 0x20, 0});
    REQUIRE(steps.size() == 2);
    CHECK(geo::areClose(steps[0][1], {1, 2}));
    CHECK(geo::areClose(steps[0][2], {2, 0}));
    CHECK(geo::areClose(steps[1].back(), {1, 0}));

    CHECK(shapeOf({0x07, 1, 0}).empty()); // itself
    CHECK(shapeOf({0x08, 1}).empty());    // breaks off
    CHECK_FALSE(readShapes("AutoCAD-86 unifont 1.0\r\n\x1a"));
    CHECK_FALSE(readShapes(shapeFile({0}).substr(0, 30)));
}

TEST_CASE("Linetypes are read with their texts and shapes", "[io][patterns]") {
    const auto shapes = readShapes(shapeFile({0x14, 0x20, 0x2C, 0x28, 0x14, 0}));
    const auto find = [&](const std::string& file, const std::string& name) -> const Shape* {
        return file == "ltypeshp.shx" && shapes->contains(name) ? &shapes->at(name) : nullptr;
    };
    const auto file = readLinetypes(
        "\xEF\xBB\xBF;; remark\r\n"
        "*DASHDOT,Dash dot __ . __, with a comma\r\n"
        "A,.5,-.25,0,-.25 ; and a remark\r\n"
        "\r\n"
        "*GAS,Gas ----GAS----\r\n"
        "A,12.7,-5.08,[\"GAS\",STANDARD,S=2.54,U=0.0,X=-2.54,Y=-1.27],-6.35\r\n"
        "*FENCE,Fence\n"
        "a, 6, -2, [box,ltypeshp.shx,x=-2,s=2,r=90], -2, 10\n"
        "*TRACK,Track\n"
        "A,3,[T,other.shx,S=6],3\n"
        "*SEMI,Text with signs\n"
        "A,1,[\"a;b,c\",STANDARD,S=1],-1\n"
        "*BAD,Broken\n"
        "A,1,x\n"
        "*EMPTY\n"
        "*dashdot,Again\n"
        "A,1,-1\n",
        find
    );
    CHECK(file.broken == std::vector<std::string>{"BAD", "EMPTY"});
    REQUIRE(file.linetypes.size() == 5);
    CHECK(file.linetypes[0].linetype.name == "dashdot"); // the later one
    CHECK(file.linetypes[0].linetype.pattern.dashes == std::vector<double>{1, -1});

    const auto& gas = file.linetypes[1].linetype.pattern;
    CHECK(gas.dashes == std::vector<double>{12.7, -5.08, -6.35});
    REQUIRE(gas.marks.size() == 1);
    CHECK(gas.marks[0].text == "GAS");
    CHECK(gas.marks[0].height == 2.54);
    CHECK(geo::isClose(gas.marks[0].offset, 0.0)); // on the line
    CHECK(gas.marks[0].at > 15.24);
    CHECK(gas.marks[0].at < 24.0);

    const auto& fence = file.linetypes[2];
    CHECK(fence.missing.empty());
    REQUIRE(fence.linetype.pattern.marks.size() == 1);
    CHECK(geo::isClose(fence.linetype.pattern.marks[0].at, 6.0));
    CHECK(geo::areClose(fence.linetype.pattern.marks[0].strokes[0][2], {-2, 4})); // twice as large and turned
    CHECK(file.linetypes[3].missing == "other.shx");
    CHECK(file.linetypes[3].linetype.pattern.dashes.size() == 2);
    CHECK(file.linetypes[4].linetype.pattern.marks[0].text == "a;b,c");

    auto inches = gas;
    scale(inches, 2.0);
    CHECK(inches.dashes[0] == 25.4);
    CHECK(inches.marks[0].height == 5.08);
}

TEST_CASE("Hatch patterns are read and written", "[io][patterns]") {
    const auto file = readHatchPatterns(
        ";; remark\n"
        "*SOLID, Filled\n45, 0,0, 0,.125\n"
        "*ANSI33, Brass, copper\n"
        "45, 0, 0, 0, 6.35 \n"
        "45, 4.49013, 0, 0, 6.35, 3.175, -1.5875,\n"
        "*BAD\n45, 0, 0, 0\n"
        "*NOTHING, No lines\n"
        "*DOTS,Dots\n0,0,0,.79375,1.5875,0,-1.5875\n"
    );
    CHECK(file.broken == std::vector<std::string>{"BAD", "NOTHING"});
    REQUIRE(file.patterns.size() == 2);
    CHECK(file.patterns[0].description == "Brass, copper");
    REQUIRE(file.patterns[0].lines.size() == 2);
    CHECK(file.patterns[0].lines[1].dashes == std::vector<double>{3.175, -1.5875});
    CHECK(geo::isClose(file.patterns[0].lines[1].base.x, 4.49013));
    CHECK(geo::isClose(file.patterns[0].lines[1].offset.y, 6.35));

    const auto again = readHatchPatterns(writeHatchPatterns(file.patterns));
    CHECK(again.broken.empty());
    REQUIRE(again.patterns.size() == 2);
    CHECK(again.patterns[1].description == "Dots");
    CHECK(again.patterns[1].lines[0].dashes == file.patterns[1].lines[0].dashes);
    CHECK(geo::isClose(again.patterns[0].lines[1].angle.degrees(), 45.0));
}
