#include <catch2/catch_test_macros.hpp>

#include <opencad2d/core/geometry/BoundingBox.hpp>
#include <opencad2d/core/geometry/Vec2.hpp>
#include <opencad2d/core/index/SpatialIndex.hpp>

#include <algorithm>
#include <limits>
#include <map>
#include <random>
#include <stdexcept>
#include <vector>

namespace {

using opencad2d::core::geometry::BoundingBox;
using opencad2d::core::geometry::Vec2;
using opencad2d::core::index::SpatialIndex;
using Keys = std::vector<SpatialIndex::Key>;

BoundingBox box(double x0, double y0, double x1, double y1) {
    return BoundingBox{Vec2{x0, y0}, Vec2{x1, y1}};
}

} // namespace

TEST_CASE("SpatialIndex rejects invalid cell sizes", "[core][index]") {
    CHECK_THROWS_AS(SpatialIndex{0.0}, std::invalid_argument);
    CHECK_THROWS_AS(SpatialIndex{-1.0}, std::invalid_argument);
    CHECK_THROWS_AS(SpatialIndex{std::numeric_limits<double>::infinity()}, std::invalid_argument);
}

TEST_CASE("SpatialIndex insert, query, move and remove", "[core][index]") {
    SpatialIndex index{10.0};
    CHECK(index.query(box(0, 0, 100, 100)).empty());

    index.insert(1, box(0, 0, 5, 5));
    index.insert(2, box(50, 50, 55, 55));
    index.insert(3, box(4, 4, 60, 6)); // spans several cells
    CHECK(index.size() == 3);

    CHECK(index.query(box(1, 1, 2, 2)) == Keys{1});
    CHECK(index.query(box(3, 3, 5, 5)) == Keys{1, 3});
    CHECK(index.query(box(52, 52, 53, 53)) == Keys{2});
    // Same cell as item 2 but outside its bounds: filtered by the exact box test.
    CHECK(index.query(box(58, 58, 59, 59)).empty());

    index.insert(1, box(200, 200, 201, 201)); // re-insert moves the item
    CHECK(index.size() == 3);
    CHECK(index.query(box(1, 1, 2, 2)).empty());
    CHECK(index.query(box(199, 199, 202, 202)) == Keys{1});

    CHECK(index.remove(3));
    CHECK_FALSE(index.remove(3));
    CHECK(index.query(box(3, 3, 5, 5)).empty());

    index.clear();
    CHECK(index.size() == 0);
    CHECK(index.query(box(-1e6, -1e6, 1e6, 1e6)).empty());
}

TEST_CASE("SpatialIndex handles huge, degenerate and invalid bounds", "[core][index]") {
    SpatialIndex index{1.0};

    index.insert(1, box(-1e6, -1e6, 1e6, 1e6)); // too many cells: kept unbounded
    index.insert(2, box(3, 3, 3, 3));           // a point
    index.insert(3, BoundingBox{});             // invalid: never returned
    constexpr double inf = std::numeric_limits<double>::infinity();
    index.insert(4, box(-inf, 0, inf, 0));      // non-finite
    index.insert(5, box(1e300, 1e300, 1e300 + 1e290, 1e300)); // beyond int64 range

    CHECK(index.size() == 5);
    CHECK(index.query(box(2.5, 2.5, 3.5, 3.5)) == Keys{1, 2});
    CHECK(index.query(box(100, -1, 101, 1)) == Keys{1, 4});
    CHECK(index.query(box(1e300, 1e300, 1e300, 1e300)) == Keys{5});

    CHECK(index.remove(1));
    CHECK(index.remove(3));
    CHECK(index.remove(4));
    CHECK(index.query(box(2.5, 2.5, 3.5, 3.5)) == Keys{2});
}

TEST_CASE("SpatialIndex matches brute force on random data", "[core][index]") {
    std::mt19937_64 rng{1234};
    std::uniform_real_distribution<double> pos{-500.0, 500.0};
    std::uniform_real_distribution<double> size{0.0, 80.0};
    std::uniform_int_distribution<int> action{0, 9};

    SpatialIndex index{25.0};
    std::map<SpatialIndex::Key, BoundingBox> reference;
    SpatialIndex::Key nextKey = 1;

    const auto randomBox = [&] {
        const Vec2 p{pos(rng), pos(rng)};
        return BoundingBox{p, p + Vec2{size(rng), size(rng)}};
    };

    for (int step = 0; step < 3000; ++step) {
        const int a = action(rng);
        if (a < 6 || reference.empty()) {
            const auto b = randomBox();
            index.insert(nextKey, b);
            reference[nextKey] = b;
            ++nextKey;
        } else {
            auto it = reference.begin();
            std::advance(it, static_cast<long>(rng() % reference.size()));
            if (a < 8) {
                const auto b = randomBox();
                index.insert(it->first, b);
                it->second = b;
            } else {
                REQUIRE(index.remove(it->first));
                reference.erase(it);
            }
        }

        if (step % 50 == 0) {
            const auto area = randomBox();
            Keys expected;
            for (const auto& [key, b] : reference) {
                if (b.intersects(area)) {
                    expected.push_back(key);
                }
            }
            REQUIRE(index.query(area) == expected);
        }
    }
    CHECK(index.size() == reference.size());
}
