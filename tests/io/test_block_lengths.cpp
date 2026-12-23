// Lengths of dynamic blocks in both formats.

#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/io/dxf/DxfFactory.hpp>
#include <microcad/io/native/NativeSerializer.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
namespace dxf = microcad::io::dxf;
namespace native = microcad::io::native;
using Catch::Approx;

namespace {

model::Entity part(model::EntityGeometry geometry) {
    model::Entity entity;
    entity.geometry = std::move(geometry);
    entity.layerId = model::LayerId{1};
    return entity;
}

/// Two blocks with lengths, one inside a third block, and their inserts.
model::Document stretched() {
    model::BlockLength width{"Szerokość", {0, 0}, {100, 0}};
    width.sizes = {80, 160};
    width.stretches = {{{{90, -10}, {110, 60}}, 1.0, false}, {{{45, -10}, {55, 60}}, 0.5, false}, {{{0, 60}, {5, 70}}, -1.0, false}};
    model::BlockLength height{"Height", {0, 0}, {0, 50}};
    height.least = 30;
    height.most = 200;
    height.step = 10;
    height.stretches = {{{{-10, 40}, {110, 60}}, 1.0, false}};
    model::BlockTraits window;
    window.lengths = {width, height};

    model::BlockLength both{"Length", {-50, 0}, {50, 0}};
    both.bothWays = true;
    both.stretches = {{{{40, -10}, {60, 10}}, 1.0, false}, {{{-60, -10}, {-40, 10}}, 1.0, true}};
    model::BlockTraits bench;
    bench.lengths = {both};

    model::Document doc;
    REQUIRE(doc.defineBlock(model::makeBlock("Window", {}, {
        part(geo::Polyline{{{{0, 0}}, {{100, 0}}, {{100, 50}}, {{0, 50}}}, true}),
        part(geo::LineSegment{{50, 0}, {50, 50}}), part(geo::Circle{{95, 45}, 2}), part(geo::Point{{2, 65}}),
        part(geo::Arc{{100, 25}, 10, geo::Angle::fromDegrees(-90), geo::Angle::fromDegrees(90)}),
    }, window)));
    REQUIRE(doc.defineBlock(model::makeBlock("Bench", {}, {
        part(geo::Polyline{{{{-50, -5}}, {{50, -5}}, {{50, 5}}, {{-50, 5}}}, true})
    }, bench)));
    const auto shown = doc.findBlock("Window");
    REQUIRE(doc.defineBlock(model::makeBlock("Wall", {}, {part(model::Insert{model::withLengths(shown, {160}), {10, 0}, 1, 1, {}})})));
    const auto add = [&](const char* name, std::vector<double> lengths, const geo::Vec2& at, double turn = 0.0) {
        doc.addEntity(
            model::Insert{model::withLengths(doc.findBlock(name), std::move(lengths)), at, 1, 1, geo::Angle::fromDegrees(turn)},
            model::LayerId{1}
        );
    };
    add("Window", {}, {0, 0});
    add("Window", {160, 80}, {0, 200});
    add("Window", {160, 80}, {0, 400});
    add("Window", {80}, {300, 0}, 30);
    add("Bench", {200}, {400, 200});
    add("Wall", {}, {600, 0});
    return doc;
}

void requireSame(const model::Document& a, const model::Document& b) {
    REQUIRE(a.blocks().size() == b.blocks().size());
    for (const auto& block : a.blocks()) {
        const auto same = b.findBlock(block->name);
        REQUIRE(same);
        INFO(block->name);
        REQUIRE(same->traits.lengths.size() == block->traits.lengths.size());
        for (std::size_t i = 0; i < block->traits.lengths.size(); ++i) {
            const auto& x = block->traits.lengths[i];
            const auto& y = same->traits.lengths[i];
            CHECK(x.name == y.name);
            CHECK(x.start.distanceTo(y.start) < 1e-9);
            CHECK(x.end.distanceTo(y.end) < 1e-9);
            CHECK(x.least == Approx(y.least));
            CHECK(x.most == Approx(y.most));
            CHECK(x.step == Approx(y.step));
            CHECK(x.sizes == y.sizes);
            CHECK(x.bothWays == y.bothWays);
            REQUIRE(x.stretches.size() == y.stretches.size());
            for (std::size_t k = 0; k < x.stretches.size(); ++k) {
                CHECK(x.stretches[k].frame.min.distanceTo(y.stretches[k].frame.min) < 1e-9);
                CHECK(x.stretches[k].frame.max.distanceTo(y.stretches[k].frame.max) < 1e-9);
                CHECK(x.stretches[k].factor == Approx(y.stretches[k].factor));
                CHECK(x.stretches[k].atStart == y.stretches[k].atStart);
            }
        }
    }
    REQUIRE(a.entityCount() == b.entityCount());
    for (std::size_t i = 0; i < a.entityCount(); ++i) {
        const auto& x = std::get<model::Insert>(a.entities()[i].geometry);
        const auto& y = std::get<model::Insert>(b.entities()[i].geometry);
        CHECK(x.blockName() == y.blockName());
        CHECK(model::definitionOf(y.block) == b.findBlock(y.blockName()));
        for (std::size_t k = 0; k < x.block->traits.lengths.size(); ++k) {
            CHECK(model::lengthOf(*x.block, k) == Approx(model::lengthOf(*y.block, k)));
        }
        const auto p = a.entities()[i].boundingBox();
        const auto q = b.entities()[i].boundingBox();
        CHECK(p.min.distanceTo(q.min) < 1e-6);
        CHECK(p.max.distanceTo(q.max) < 1e-6);
    }
}

std::string contentOf(const std::filesystem::path& path) {
    std::ifstream file{path, std::ios::binary};
    std::string text{std::istreambuf_iterator<char>{file}, {}};
    std::erase(text, '\r');
    return text;
}

} // namespace

TEST_CASE("A drawing file keeps the lengths of blocks", "[io][native][lengths]") {
    const auto doc = stretched();
    const auto text = native::serialize(doc);
    CHECK(text.contains("36"));
    const auto back = native::deserialize(text);
    REQUIRE(back.has_value());
    requireSame(doc, *back);
}

TEST_CASE("DXF keeps the lengths of blocks as AutoCAD does", "[io][dxf][lengths]") {
    const auto doc = stretched();
    const auto path = std::filesystem::temp_directory_path() / "microcad_block_lengths.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto text = contentOf(path);
    const auto back = dxf::makeDxfReader()->readFile(path);
    REQUIRE(back.has_value());
    requireSame(doc, back->document);

    // Inserts of the same lengths share a copy; programs without dynamic blocks show it.
    CHECK(text.contains("*U4\n"));
    CHECK_FALSE(text.contains("*U5\n"));
    CHECK(text.contains("ACAD_EVALUATION_GRAPH\n"));
    CHECK(text.contains("ACAD_ENHANCEDBLOCKDATA\n"));

    // What MicroCAD cannot stretch the same way stays an ordinary insert.
    auto other = text;
    const std::string_view action = "BLOCKSTRETCHACTION\n  5\n";
    for (auto at = other.find(action); at != std::string::npos; at = other.find(action, at)) {
        other.replace(at, action.size(), "BLOCKSCALEACTION\n  5\n");
    }
    std::ofstream{path, std::ios::binary | std::ios::trunc} << other;
    const auto plain = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(plain.has_value());
    REQUIRE(plain->document.entityCount() == doc.entityCount());
    const auto& insert = std::get<model::Insert>(plain->document.entities()[1].geometry);
    CHECK(insert.blockName().starts_with("*U"));
    CHECK(insert.block->traits.lengths.empty());
    CHECK(plain->document.entities()[1].boundingBox().width() == Approx(doc.entities()[1].boundingBox().width()));
}
