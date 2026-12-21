#include <opencad2d/core/geometry/Dashes.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>

using namespace opencad2d::core::geometry;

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
