// Core performance benchmarks (PLAN.md target: 50k entities).
// Not registered with CTest; run manually:
//   pongocad_benchmarks --benchmark-samples 20

#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_test_macros.hpp>

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/commands/Paste.hpp>
#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/snap/SnapEngine.hpp>

#include <cstddef>
#include <memory>
#include <random>
#include <vector>

namespace {

using namespace pongocad::core;

constexpr std::size_t kEntityCount = 50'000;
constexpr double kWorldSize = 5'000.0;
constexpr double kAperture = 5.0;
constexpr std::size_t kQueryCount = 64;

struct Fixture {
    model::Document doc;
    std::vector<model::EntityId> ids;
    std::vector<geometry::Vec2> cursors;
};

model::EntityGeometry randomGeometry(std::mt19937_64& rng) {
    std::uniform_real_distribution<double> pos{0.0, kWorldSize};
    std::uniform_real_distribution<double> size{1.0, 40.0};
    std::uniform_real_distribution<double> deg{0.0, 360.0};
    std::uniform_int_distribution<int> kind{0, 9};

    const geometry::Vec2 p{pos(rng), pos(rng)};
    const int k = kind(rng);
    if (k < 4) {
        return geometry::LineSegment{p, p + geometry::Vec2{size(rng), size(rng)}};
    }
    if (k < 7) {
        return geometry::Circle{p, size(rng)};
    }
    if (k < 9) {
        const double start = deg(rng);
        return geometry::Arc{
            p,
            size(rng),
            geometry::Angle::fromDegrees(start),
            geometry::Angle::fromDegrees(start + 90.0)
        };
    }
    return geometry::Polyline::makeRectangle(p, p + geometry::Vec2{size(rng), size(rng)});
}

void fill(Fixture& f, std::size_t count) {
    std::mt19937_64 rng{42};
    f.ids.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        f.ids.push_back(f.doc.addEntity(randomGeometry(rng)));
    }
    std::uniform_real_distribution<double> pos{0.0, kWorldSize};
    for (std::size_t i = 0; i < kQueryCount; ++i) {
        f.cursors.emplace_back(pos(rng), pos(rng));
    }
}

/// Brute-force pick, equivalent to CanvasWidget::hitTestEntityAtScreen before stage 1.
model::EntityId bruteForcePick(const model::Document& doc, const geometry::Vec2& pt, double tol) {
    double best = tol;
    model::EntityId bestId{};
    for (const auto& entity : doc.entities()) {
        const double d = entity.distanceToPoint(pt);
        if (d <= best) {
            best = d;
            bestId = entity.id;
        }
    }
    return bestId;
}

} // namespace

TEST_CASE("Core benchmarks with 50k entities", "[!benchmark]") {
    BENCHMARK_ADVANCED("build document (50k addEntity)")(Catch::Benchmark::Chronometer meter) {
        meter.measure([] {
            Fixture f;
            fill(f, kEntityCount);
            return f.doc.entityCount();
        });
    };

    Fixture f;
    fill(f, kEntityCount);
    const snap::SnapEngine snapEngine;

    BENCHMARK("findEntity x64") {
        std::size_t found = 0;
        for (std::size_t i = 0; i < kQueryCount; ++i) {
            found += f.doc.findEntity(f.ids[(i * 769) % f.ids.size()]) != nullptr ? 1U : 0U;
        }
        return found;
    };

    BENCHMARK("findBestSnap x64 (mouse move)") {
        std::size_t hits = 0;
        for (const auto& c : f.cursors) {
            hits += snapEngine.findBestSnap(f.doc, c, kAperture).isValid() ? 1U : 0U;
        }
        return hits;
    };

    BENCHMARK("brute-force pick x64 (old hit-test)") {
        std::size_t hits = 0;
        for (const auto& c : f.cursors) {
            hits += bruteForcePick(f.doc, c, kAperture).isValid() ? 1U : 0U;
        }
        return hits;
    };

    BENCHMARK("indexed pick x64 (new hit-test)") {
        std::size_t hits = 0;
        for (const auto& c : f.cursors) {
            const geometry::Vec2 margin{kAperture, kAperture};
            double best = kAperture;
            model::EntityId bestId{};
            for (const auto* entity : f.doc.queryEntities(geometry::BoundingBox{c - margin, c + margin})) {
                const double d = entity->distanceToPoint(c);
                if (d <= best) {
                    best = d;
                    bestId = entity->id;
                }
            }
            hits += bestId.isValid() ? 1U : 0U;
        }
        return hits;
    };

    BENCHMARK("erase 1000 entities + undo") {
        commands::UndoStack stack;
        std::vector<model::EntityId> victims;
        victims.reserve(1000);
        for (std::size_t i = 0; i < 1000; ++i) {
            victims.push_back(f.ids[(i * 37) % f.ids.size()]);
        }
        stack.executeAndPush(std::make_unique<commands::RemoveEntitiesCommand>(victims), f.doc);
        stack.undo(f.doc);
        return f.doc.entityCount();
    };

    BENCHMARK("copy everything, paste and undo") {
        const auto objects = std::make_shared<const model::Document>(commands::copyOfObjects(f.doc, f.ids));
        commands::UndoStack stack;
        stack.executeAndPush(std::make_unique<commands::PasteCommand>(objects, geometry::Vec2{5.0, 5.0}), f.doc);
        stack.undo(f.doc);
        return f.doc.entityCount();
    };
}
