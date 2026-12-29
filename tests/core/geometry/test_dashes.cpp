#include <pongocad/core/geometry/Dashes.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>

using namespace pongocad::core::geometry;

namespace {
constexpr std::array kHidden{2.0, -1.0};
constexpr std::array kDot{0.0, -1.0};
constexpr std::array kCenter{4.0, -1.0, 1.0, -1.0};
} // namespace

TEST_CASE("An open dashed line starts and ends with equal dashes", "[geometry][dashes]") {
    const auto spans = dashSpans(10.0, kHidden, false, 0.0, 10.0);
    // 3 repeats of 3 units leave 1 unit: the end dashes are (1 + 2) / 2.
    REQUIRE(spans.size() == 4);
    CHECK(isClose(spans.front().from, 0.0));
    CHECK(isClose(spans.front().to, 1.5));
    CHECK(isClose(spans[1].from, 2.5));
    CHECK(isClose(spans[1].to, 4.5));
    CHECK(isClose(spans.back().from, 8.5));
    CHECK(isClose(spans.back().to, 10.0));
}

TEST_CASE("A line shorter than the pattern is solid", "[geometry][dashes]") {
    const auto spans = dashSpans(2.9, kHidden, false, 0.0, 2.9);
    REQUIRE(spans.size() == 1);
    CHECK(isClose(spans[0].to, 2.9));
    CHECK(dashSpans(10.0, {}, false, 0.0, 10.0).size() == 1);
    CHECK(dashSpans(0.0, kHidden, false, 0.0, 0.0).empty());
}

TEST_CASE("Dots have no length and stay inside the line", "[geometry][dashes]") {
    const auto spans = dashSpans(5.5, kDot, false, 0.0, 5.5);
    REQUIRE(spans.size() == 6);
    CHECK(isClose(spans.front().from, 0.25));
    CHECK(isClose(spans.back().from, 5.25));
    for (const auto& span : spans) {
        CHECK(isClose(span.from, span.to));
    }
}

TEST_CASE("A closed path holds whole patterns", "[geometry][dashes]") {
    const auto spans = dashSpans(15.0, kCenter, true, 0.0, 15.0);
    // 2 patterns of 7 stretched to 7.5 each, two dashes in each.
    REQUIRE(spans.size() == 4);
    CHECK(isClose(spans[2].from, 7.5));
    CHECK(isClose(spans[3].to, 15.0 - 7.5 / 7.0));
}

TEST_CASE("Only the visible part is split and it matches the whole", "[geometry][dashes]") {
    const auto all = dashSpans(100.0, kCenter, false, 0.0, 100.0);
    const auto part = dashSpans(100.0, kCenter, false, 40.0, 60.0);
    std::size_t matched = 0;
    for (const auto& span : all) {
        if (span.to >= 40.0 && span.from <= 60.0) {
            REQUIRE(matched < part.size());
            CHECK(isClose(part[matched].from, std::max(span.from, 40.0)));
            CHECK(isClose(part[matched].to, std::min(span.to, 60.0)));
            ++matched;
        }
    }
    CHECK(matched == part.size());
    // A line a million patterns long costs no more than its visible piece.
    CHECK(dashSpans(7e6, kCenter, false, 3e6, 3e6 + 20.0).size() < 10);
}

namespace {
/// A letter in the gap of the line.
const LinePattern kLettered{.dashes = {8.0, -2.0}, .marks = {{.at = 9.0, .text = "w", .height = 1.5}}};
} // namespace

TEST_CASE("A text of a linetype stands in the middle of its gap", "[geometry][dashes][marks]") {
    const std::array path{Vec2{0.0, 0.0}, Vec2{30.0, 0.0}};
    const auto marks = marksAlong(path, kLettered, 1.0);
    // 3 repeats; the end dashes are 4 long, so the gaps are 4-6, 14-16, 24-26.
    REQUIRE(marks.size() == 3);
    CHECK(areClose(marks[0].origin, {5.0, 0.0}));
    CHECK(areClose(marks[2].origin, {25.0, 0.0}));
    const auto text = marks[0].text();
    REQUIRE(text.has_value());
    CHECK(text->content == "w");
    CHECK(isClose(text->height, 1.5));
    CHECK(marks[0].strokes().empty());
    CHECK(marksAlong(std::array{Vec2{0.0, 0.0}, Vec2{9.0, 0.0}}, kLettered, 1.0).empty()); // solid

    // Twice as large, twice as rare.
    const auto larger = marksAlong(path, kLettered, 2.0);
    REQUIRE(larger.size() == 1);
    CHECK(isClose(larger[0].text()->height, 3.0));
}

TEST_CASE("Texts on a line are never upside down", "[geometry][dashes][marks]") {
    const auto turnOf = [](const Vec2& end) {
        const auto marks = marksAlong(std::array{Vec2{}, end}, kLettered, 1.0);
        REQUIRE(!marks.empty());
        return marks.front().text()->rotation.degrees();
    };
    CHECK(isClose(turnOf({-20.0, 0.0}), 0.0, 1e-6));
    CHECK(isClose(turnOf({0.0, 20.0}), 90.0, 1e-6));
    CHECK(isClose(turnOf({0.0, -20.0}), 90.0, 1e-6));
    CHECK(isClose(turnOf({-20.0, -20.0}), 45.0, 1e-6));
    CHECK(isClose(turnOf({20.0, -20.0}), 315.0, 1e-6));
}

TEST_CASE("Marks run around corners and keep to their side", "[geometry][dashes][marks]") {
    const LinePattern ticks{.dashes = {10.0}, .marks = {{.at = 5.0, .offset = -1.0, .strokes = {{{0.0, 0.0}, {0.0, -2.0}}}}}};
    const std::array path{Vec2{0.0, 0.0}, Vec2{12.0, 0.0}, Vec2{12.0, 18.0}};
    const auto marks = marksAlong(path, ticks, 1.0);
    REQUIRE(marks.size() == 4); // half a dash at each end, so also on the ends
    CHECK(areClose(marks[0].origin, {0.0, -1.0}));
    CHECK(areClose(marks[2].origin, {13.0, 8.0})); // to the right, going up
    const auto stroke = marks[2].strokes().front();
    CHECK(areClose(stroke[0], {13.0, 8.0}));
    CHECK(areClose(stroke[1], {15.0, 8.0}));
    // Only what is seen, but in the same places.
    const auto seen = marksAlong(path, ticks, 1.0, BoundingBox{{10.0, 13.0}, {14.0, 20.0}});
    REQUIRE(seen.size() == 1);
    CHECK(areClose(seen[0].origin, marks[3].origin));
}

TEST_CASE("Dashes go on to the ends of a line with marks", "[geometry][dashes][marks]") {
    // As a designed pipe: dashes, and a word in the last gap.
    const LinePattern pipe{.dashes = {3.0, -1.0, 3.0, -4.0}, .marks = {{.at = 9.0, .text = "w", .height = 1.5}}};
    const auto spans = dashSpans(30.0, pipe, 1.0, false, 0.0, 30.0);
    REQUIRE(spans.size() == 7);
    CHECK(isClose(spans[0].from, 0.0)); // the gap of a word that does not fit
    CHECK(isClose(spans[0].to, 2.5));
    CHECK(isClose(spans[1].from, 2.5));
    CHECK(isClose(spans[2].from, 6.5));
    CHECK(isClose(spans[6].from, 28.5));
    CHECK(isClose(spans[6].to, 30.0));
    const auto words = marksAlong(std::array{Vec2{}, Vec2{30.0, 0.0}}, pipe, 1.0);
    REQUIRE(words.size() == 2);
    CHECK(isClose(words[0].origin.x, 11.5));
    CHECK(isClose(words[1].origin.x, 22.5));

    // Too short for the word, but still dashed.
    const auto few = dashSpans(10.0, pipe, 1.0, false, 0.0, 10.0);
    REQUIRE(few.size() == 3);
    CHECK(isClose(few[0].to, 3.0));
    CHECK(isClose(few[2].to, 10.0));
}

TEST_CASE("Marks fit a closed path and may start on its corner once", "[geometry][dashes][marks]") {
    const LinePattern posts{.dashes = {3.0}, .marks = {{.at = 0.0, .strokes = {{{0.0, 0.0}, {0.0, 1.0}}}}}};
    const std::array square{Vec2{0.0, 0.0}, Vec2{5.0, 0.0}, Vec2{5.0, 5.0}, Vec2{0.0, 5.0}, Vec2{0.0, 0.0}};
    const auto marks = marksAlong(square, posts, 1.0);
    REQUIRE(marks.size() == 6); // 20 / 3
    CHECK(areClose(marks[0].origin, {0.0, 0.0}));
    CHECK(areClose(marks[3].origin, {5.0, 5.0}, 1e-6));
}

TEST_CASE("Marks counted from both ends look to the middle", "[geometry][dashes][marks]") {
    const LinePattern arrows{.dashes = {20.0}, .marks = {{.at = 10.0, .strokes = {{{-1.0, 1.0}, {0.0, 0.0}}}}}, .fromEnds = true};
    const auto marks = marksAlong(std::array{Vec2{0.0, 0.0}, Vec2{100.0, 0.0}}, arrows, 1.0);
    REQUIRE(marks.size() == 4); // 10, 30 and 70, 90; those in the middle would meet at 50
    CHECK(areClose(marks[0].origin, {10.0, 0.0}));
    CHECK(areClose(marks[1].origin, {30.0, 0.0}));
    CHECK(areClose(marks[2].origin, {70.0, 0.0}));
    CHECK(isClose(marks[1].direction.degrees(), 0.0));
    CHECK(isClose(std::abs(marks[2].direction.degrees()), 180.0));
    CHECK(marksAlong(std::array{Vec2{0.0, 0.0}, Vec2{25.0, 0.0}}, arrows, 1.0).size() == 2);
    CHECK(marksAlong(std::array{Vec2{0.0, 0.0}, Vec2{15.0, 0.0}}, arrows, 1.0).empty());
}

TEST_CASE("One-sided symbols do not stick out of the line", "[geometry][dashes][marks]") {
    // A zigzag of two shapes, one drawn ahead of its place, one back.
    const LinePattern zigzag{
        .dashes = {0.01, -9.99},
        .marks = {
            {.at = 0.01, .strokes = {{{0.0, 0.0}, {2.5, 2.5}, {5.0, 0.0}}}},
            {.at = 0.01, .strokes = {{{0.0, 0.0}, {-2.5, -2.5}, {-5.0, 0.0}}}},
        }
    };
    const auto drawn = marksAlong(std::array{Vec2{0.0, 0.0}, Vec2{42.0, 0.0}}, zigzag, 1.0);
    REQUIRE(drawn.size() == 8);
    for (const auto& mark : drawn) {
        for (const auto& stroke : mark.strokes()) {
            for (const auto& p : stroke) {
                CHECK(p.x > -1e-6);
                CHECK(p.x < 42.0 + 1e-6);
            }
        }
    }
}
