#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <pongocad/io/pdf/PageDrawing.hpp>

#include <QByteArray>

#include <string>
#include <variant>
#include <vector>

namespace geo = pongocad::core::geometry;
using pongocad::io::pdf::PageDrawing;
using pongocad::io::pdf::readPageDrawing;

namespace {

std::string object(int number, const std::string& body) {
    return std::to_string(number) + " 0 obj\n" + body + "\nendobj\n";
}

std::string stream(const std::string& entries, const std::string& data) {
    return "<<" + entries + "/Length " + std::to_string(data.size()) + ">>\nstream\n" + data + "\nendstream";
}

std::string packed(const std::string& data) {
    return qCompress(QByteArray::fromStdString(data)).mid(4).toStdString(); // the first four are of Qt
}

/// One page of 200 by 100 points.
std::string withPage(const std::string& content, const std::string& ofPage = {}, const std::string& more = {}) {
    return "%PDF-1.7\n" + object(1, "<</Type/Catalog/Pages 2 0 R/OCProperties<</OCGs[8 0 R 9 0 R]/D<</OFF[9 0 R]>>>>>>")
        + object(2, "<</Type/Pages/Kids[3 0 R]/Count 1/MediaBox[0 0 200 100]>>")
        + object(3, "<</Type/Page/Parent 2 0 R/Contents 4 0 R" + ofPage + ">>") + object(4, stream("", content)) + more
        + "trailer<</Root 1 0 R>>\n";
}

PageDrawing drawn(const std::string& file) {
    const auto out = readPageDrawing(file, 1);
    REQUIRE(out);
    return *out;
}

void checkLine(const pongocad::io::pdf::PageShape& shape, const geo::Vec2& from, const geo::Vec2& to) {
    const auto* line = std::get_if<geo::LineSegment>(&shape);
    REQUIRE(line != nullptr);
    CHECK(geo::areClose(line->start, from, 1e-6));
    CHECK(geo::areClose(line->end, to, 1e-6));
}

const std::string kCircle = "60 50 m 60 55.523 55.523 60 50 60 c 44.477 60 40 55.523 40 50 c 40 44.477 44.477 40 50 40 c 55.523 40 60 44.477 60 50 c";

} // namespace

TEST_CASE("Lines of a page are read with their places", "[io][pdf]") {
    const auto page = drawn(withPage("10 20 m 30 20 l S q 2 0 0 2 100 0 cm 5 5 m 10 5 l S Q (S) Tj 0 0 m 10 10 l n 10 80 20 10 re f"));
    CHECK(page.width == 200.0);
    CHECK(page.height == 100.0);
    REQUIRE(page.shapes.size() == 6);
    checkLine(page.shapes[0], {10, 20}, {30, 20});
    checkLine(page.shapes[1], {110, 10}, {120, 10});
    checkLine(page.shapes[2], {10, 80}, {30, 80});
    checkLine(page.shapes[5], {10, 90}, {10, 80});
}

TEST_CASE("Curves of a page become circles and arcs again", "[io][pdf]") {
    SECTION("a circle") {
        const auto page = drawn(withPage(kCircle + " h S"));
        REQUIRE(page.shapes.size() == 1);
        const auto* circle = std::get_if<geo::Circle>(&page.shapes[0]);
        REQUIRE(circle != nullptr);
        CHECK(geo::areClose(circle->center, {50, 50}, 1e-2));
        CHECK(circle->radius == Catch::Approx(10.0).margin(1e-2));
    }
    SECTION("a clockwise arc") {
        const auto page = drawn(withPage("50 60 m 55.523 60 60 55.523 60 50 c S"));
        REQUIRE(page.shapes.size() == 1);
        const auto* arc = std::get_if<geo::Arc>(&page.shapes[0]);
        REQUIRE(arc != nullptr);
        CHECK(geo::areClose(arc->startPoint(), {60, 50}, 1e-2));
        CHECK(geo::areClose(arc->endPoint(), {50, 60}, 1e-2));
    }
    SECTION("another curve") {
        const auto page = drawn(withPage("10 10 m 20 60 30 0 60 50 c S"));
        REQUIRE(page.shapes.size() == 1);
        const auto* curve = std::get_if<geo::Spline>(&page.shapes[0]);
        REQUIRE(curve != nullptr);
        CHECK(curve->isValid());
        CHECK(geo::areClose(curve->endPoint(), {60, 50}));
    }
}

TEST_CASE("Only what is seen of a page has lines", "[io][pdf]") {
    SECTION("cut by a frame, and by the paper after it") {
        const auto page = drawn(withPage("q 20 0 40 100 re W n 0 50 m 100 50 l S 70 0 m 70 9 l S Q 0 50 m 300 50 l S"));
        REQUIRE(page.shapes.size() == 2);
        checkLine(page.shapes[0], {20, 50}, {60, 50});
        checkLine(page.shapes[1], {0, 50}, {200, 50});
    }
    SECTION("layers that are off") {
        const auto page = drawn(withPage(
            "/OC /A BDC 0 0 m 1 1 l S EMC /OC /B BDC /Span BMC 0 0 m 2 2 l S EMC EMC 0 0 m 3 3 l S",
            "/Resources<</Properties<</A 8 0 R/B 9 0 R>>>>", object(8, "<</Type/OCG>>") + object(9, "<</Type/OCG>>")
        ));
        REQUIRE(page.shapes.size() == 2);
        checkLine(page.shapes[1], {0, 0}, {3, 3});
    }
}

TEST_CASE("Forms are drawn where they are placed", "[io][pdf]") {
    const auto page = drawn(withPage(
        "q 1 0 0 1 100 0 cm /F Do Q /F Do", "/Resources<</XObject<</F 5 0 R>>>>",
        object(5, stream("/Subtype/Form/Matrix[2 0 0 2 0 0]/BBox[0 0 10 10]/Resources<</XObject<</F 5 0 R>>>>", "1 1 m 20 1 l S"))
    ));
    REQUIRE(page.shapes.size() == 2);
    checkLine(page.shapes[0], {102, 2}, {120, 2});
    checkLine(page.shapes[1], {2, 2}, {20, 2});
    // Not one that draws itself.
    const auto circular = drawn(withPage("/F Do", "/Resources<</XObject<</F 5 0 R>>>>", object(5, stream("/Subtype/Form", "/F Do /F Do 0 0 m 9 9 l S"))));
    CHECK(circular.shapes.size() == 1);
}

TEST_CASE("A turned page is read as it is seen", "[io][pdf]") {
    const std::string line = "20 20 m 30 20 l S";
    const auto right = drawn(withPage(line, "/Rotate 90/CropBox[10 10 110 60]"));
    CHECK(right.width == 50.0);
    CHECK(right.height == 100.0);
    checkLine(right.shapes.at(0), {10, 90}, {10, 80});
    checkLine(drawn(withPage(line, "/Rotate 180")).shapes.at(0), {180, 80}, {170, 80});
    checkLine(drawn(withPage(line, "/Rotate -90")).shapes.at(0), {80, 20}, {80, 30});
}

TEST_CASE("Packed files of new versions are read", "[io][pdf]") {
    std::string content;
    for (int i = 0; i < 20'000; ++i) { // long enough for all kinds of codes
        content += std::to_string(i * 7919 % 200) + " 0 m " + std::to_string(i % 200) + " 100 l S\n";
    }
    const std::string first = "<</Type/Catalog/Pages 2 0 R>>";
    const std::string second = "<</Type/Pages/Kids[3 0 R]/Count 1>>";
    const std::string third = "<</Type/Page/Contents[4 0 R 5 0 R]/MediaBox 6 0 R>>";
    std::string table = "1 0 2 " + std::to_string(first.size()) + " 3 " + std::to_string(first.size() + second.size()) + " ";
    const std::string file = "%PDF-1.7\n" + object(7, stream("/Type/ObjStm/N 3/Filter/FlateDecode/First " + std::to_string(table.size()), packed(table + first + second + third)))
        + object(4, stream("/Filter/FlateDecode", packed(content))) + object(5, stream("/Filter[/ASCIIHexDecode]", "3020302 06D203920392 06C2053>"))
        + object(6, "[0 0 200 100]") + object(8, stream("/Type/XRef/Root 1 0 R", "x"));
    const auto page = drawn(file);
    REQUIRE(page.shapes.size() == 20'001);
    checkLine(page.shapes[19'999], {19'999 * 7919 % 200, 0}, {199, 100});
    checkLine(page.shapes[20'000], {0, 0}, {9, 9});

    SECTION("the beginning of a damaged one, too") {
        auto damaged = file;
        const auto at = damaged.find("endstream", damaged.find("4 0 obj"));
        damaged.erase(at - 500, 500);
        const auto part = readPageDrawing(damaged, 1);
        REQUIRE(part);
        CHECK(part->shapes.size() > 10'000);
    }
}

TEST_CASE("What is not a page has no lines", "[io][pdf]") {
    const auto file = withPage("0 0 m 9 9 l S");
    CHECK_FALSE(readPageDrawing(file, 2));
    CHECK_FALSE(readPageDrawing(file, 0));
    CHECK_FALSE(readPageDrawing("", 1));
    CHECK_FALSE(readPageDrawing("It is no PDF. 1 0 obj", 1));
    CHECK_FALSE(readPageDrawing(file + "trailer<</Root 1 0 R/Encrypt 9 0 R>>", 1));
    for (std::size_t length = 0; length < file.size(); length += 7) {
        static_cast<void>(readPageDrawing(file.substr(0, length), 1));
    }
    CHECK_FALSE(readPageDrawing("%PDF-1.4 " + std::string(200'000, '['), 1));
    CHECK_FALSE(readPageDrawing("%PDF-1.4 1 0 obj " + std::string(200'000, '['), 1));
}
