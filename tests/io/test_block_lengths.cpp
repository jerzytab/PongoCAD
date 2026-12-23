// Dynamic blocks in both formats.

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
    model::BlockParameter width{"Szerokość", {0, 0}, {100, 0}};
    width.sizes = {80, 160};
    width.actions = {{{{90, -10}, {110, 60}}, 1.0, false}, {{{45, -10}, {55, 60}}, 0.5, false}, {{{0, 60}, {5, 70}}, -1.0, false}};
    model::BlockParameter height{"Height", {0, 0}, {0, 50}};
    height.least = 30;
    height.most = 200;
    height.step = 10;
    height.actions = {{{{-10, 40}, {110, 60}}, 1.0, false}};
    model::BlockTraits window;
    window.behavior.parameters = {width, height};

    model::BlockParameter both{"Length", {-50, 0}, {50, 0}};
    both.bothWays = true;
    both.actions = {{{{40, -10}, {60, 10}}, 1.0, false}, {{{-60, -10}, {-40, 10}}, 1.0, true}};
    model::BlockTraits bench;
    bench.behavior.parameters = {both};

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

/// A door with every kind of parameter and a rail with balusters.
model::Document dynamic() {
    using Kind = model::BlockParameterKind;
    using Action = model::BlockActionKind;
    const auto made = [](Kind kind, const char* name, geo::Vec2 start, geo::Vec2 end, std::vector<model::BlockAction> actions) {
        model::BlockParameter p{name, start, end};
        p.kind = kind;
        p.actions = std::move(actions);
        return p;
    };
    model::BlockTraits door;
    auto turn = made(Kind::Turn, "Skrzydło", {0, 0}, {0, 90}, {{{{-5, 1}, {5, 95}}, 1.0, false, Action::Move}});
    turn.least = -2.0;
    turn.most = 0.5;
    door.behavior.parameters = {
        made(Kind::Length, "Width", {0, 0}, {90, 0}, {
            {{{80, -20}, {100, 20}}, 1.0, false}, {{{40, -5}, {50, 105}}, 0.5, false}, {{{94, -3}, {99, 3}}, 1.0, false, Action::Move}
        }),
        turn,
        made(Kind::Place, "Label", {120, 50}, {120, 50}, {{{{118, 48}, {140, 60}}, 1.0, false, Action::Move}}),
        made(Kind::Flip, "Side", {45, 0}, {45, 100}, {{model::BlockAction::everything(), 1.0, false, Action::Move}}),
    };
    door.behavior.choices = {{"Size", {45, -30}, {"Width"}, {{"80", {80}}, {"9 & 0", {90}}, {"100", {100}}}}};

    model::BlockTraits rail;
    rail.behavior.parameters = {made(Kind::Length, "Length", {0, 0}, {100, 0}, {
        {{{-5, -5}, {5, 89}}, 1.0, false, Action::Array, 25.0}, {{{95, 80}, {110, 100}}, 1.0, false}
    })};

    model::Document doc;
    REQUIRE(doc.defineBlock(model::makeBlock("Door", {}, {
        part(geo::LineSegment{{0, 0}, {90, 0}}), part(geo::LineSegment{{0, 2}, {0, 90}}), part(geo::Circle{{96, 0}, 1}),
        part(geo::LineSegment{{120, 50}, {135, 50}}),
    }, door)));
    REQUIRE(doc.defineBlock(model::makeBlock("Rail", {}, {
        part(geo::LineSegment{{0, 0}, {0, 88}}), part(geo::LineSegment{{0, 90}, {100, 90}}),
    }, rail)));
    const auto add = [&](const char* name, std::vector<model::BlockValue> values, const geo::Vec2& at) {
        doc.addEntity(model::Insert{model::withValues(doc.findBlock(name), std::move(values)), at, 1, 1, {}}, model::LayerId{1});
    };
    add("Door", {}, {0, 0});
    add("Door", {{90}, {-1.5}, {}, {}}, {0, 200});
    add("Door", {{90}, {}, {}, {1}}, {0, 400});
    add("Door", {{90}, {}, {-20, 12}, {}}, {300, 0});
    add("Door", {{100}, {-0.5}, {7, 9}, {1}}, {300, 200});
    add("Rail", {}, {600, 0});
    add("Rail", {{210}}, {600, 200});
    return doc;
}

/// A door seen from above and from the front, alone and inside another block.
model::Document looks() {
    model::BlockTraits traits;
    model::BlockParameter width{"Width", {0, 0}, {90, 0}};
    width.actions = {{{{80, -10}, {100, 300}}, 1.0, false}};
    traits.behavior.parameters = {width};
    traits.behavior.looks = {"Widok", {45, 250}, {{"Z góry", 1}, {"Front", 4}, {"Plain", 2}}};
    const auto seen = [](model::EntityGeometry geometry, std::uint32_t hiddenIn) {
        auto out = part(std::move(geometry));
        out.hiddenIn = hiddenIn;
        return out;
    };
    model::Document doc;
    REQUIRE(doc.defineBlock(model::makeBlock("Door", {}, {
        seen(geo::LineSegment{{0, 0}, {0, 90}}, 4 | 2), seen(geo::LineSegment{{0, 0}, {90, 0}}, 0),
        seen(geo::Polyline{{{{0, 0}}, {{90, 0}}, {{90, 200}}, {{0, 200}}}, true}, 1 | 2), seen(geo::Circle{{45, 30}, 7}, 1),
    }, traits)));
    model::BlockTraits plain;
    plain.behavior.looks = {"Look", {0, 20}, {{"On", 1}, {"Off", 2}}};
    REQUIRE(doc.defineBlock(model::makeBlock("Lamp", {}, {
        seen(geo::Circle{{0, 0}, 5}, 0), seen(geo::LineSegment{{-9, 0}, {9, 0}}, 1),
    }, plain)));
    REQUIRE(doc.defineBlock(model::makeBlock("Wall", {}, {part(model::Insert{model::withLook(doc.findBlock("Door"), 1), {10, 0}, 1, 1, {}})})));
    const auto add = [&](const char* name, std::vector<double> lengths, std::size_t look, const geo::Vec2& at) {
        const auto block = model::withLook(model::withLengths(doc.findBlock(name), std::move(lengths)), look);
        doc.addEntity(model::Insert{block, at, 1, 1, {}}, model::LayerId{1});
    };
    add("Door", {}, 0, {0, 0});
    add("Door", {}, 1, {200, 0});
    add("Door", {120}, 1, {400, 0});
    add("Door", {120}, 2, {600, 0});
    add("Lamp", {}, 0, {0, 400});
    add("Lamp", {}, 1, {100, 400});
    add("Wall", {}, 0, {800, 0});
    return doc;
}

/// A door that turns only from above and has its list only from the front.
model::Document partlyOff() {
    model::BlockParameter width{"Width", {0, 0}, {90, 0}};
    width.actions = {{{{80, -10}, {100, 300}}, 1.0, false}, {{{40, -5}, {50, 5}}, 0.5, false}};
    width.actions[1].offIn = 1;
    model::BlockParameter leaf{"Leaf", {0, 0}, {0, 90}};
    leaf.kind = model::BlockParameterKind::Turn;
    leaf.actions = {{{{-5, 1}, {5, 95}}, 1.0, false, model::BlockActionKind::Move}};
    leaf.offIn = 2;
    model::BlockTraits traits;
    traits.behavior.parameters = {width, leaf};
    traits.behavior.choices = {{"Size", {45, -30}, {"Width"}, {{"90", {90}}, {"120", {120}}}, 1}};
    traits.behavior.looks = {"View", {45, 250}, {{"Top", 1}, {"Front", 2}}};
    const auto seen = [](model::EntityGeometry geometry, std::uint32_t hiddenIn) {
        auto out = part(std::move(geometry));
        out.hiddenIn = hiddenIn;
        return out;
    };
    model::Document doc;
    REQUIRE(doc.defineBlock(model::makeBlock("Door", {}, {
        seen(geo::LineSegment{{0, 2}, {0, 90}}, 2), seen(geo::LineSegment{{0, 0}, {90, 0}}, 0), seen(geo::LineSegment{{90, 0}, {90, 200}}, 1),
        seen(geo::LineSegment{{0, 3}, {0, 80}}, 1), // where the leaf is, but it does not turn
    }, traits)));
    const auto add = [&](std::vector<model::BlockValue> values, std::size_t look, const geo::Vec2& at) {
        const auto block = model::withLook(model::withValues(doc.findBlock("Door"), std::move(values)), look);
        doc.addEntity(model::Insert{block, at, 1, 1, {}}, model::LayerId{1});
    };
    add({}, 0, {0, 0});
    add({}, 1, {300, 0});
    add({{120}, {-1.0}}, 0, {600, 0});
    add({{120}, {}}, 1, {900, 0});
    add({{120}, {-1.0}}, 1, {1200, 0}); // the turn is only remembered
    return doc;
}

/// The names of the looks that show each object of a block.
std::vector<std::vector<std::string>> seenIn(const model::BlockDefinition& block) {
    std::vector<std::vector<std::string>> out;
    for (const auto& entity : block.entities) {
        out.emplace_back();
        for (const auto& look : block.traits.behavior.looks.all) {
            if ((entity.hiddenIn & look.bit) == 0) {
                out.back().push_back(look.name);
            }
        }
    }
    return out;
}

void requireSame(const model::Document& a, const model::Document& b) {
    REQUIRE(a.blocks().size() == b.blocks().size());
    for (const auto& block : a.blocks()) {
        const auto same = b.findBlock(block->name);
        REQUIRE(same);
        INFO(block->name);
        REQUIRE(same->traits.behavior.parameters.size() == block->traits.behavior.parameters.size());
        for (std::size_t i = 0; i < block->traits.behavior.parameters.size(); ++i) {
            const auto& x = block->traits.behavior.parameters[i];
            const auto& y = same->traits.behavior.parameters[i];
            CHECK(x.name == y.name);
            CHECK(x.kind == y.kind);
            CHECK(x.start.distanceTo(y.start) < 1e-9);
            CHECK(x.end.distanceTo(y.end) < 1e-9);
            CHECK(x.least == Approx(y.least));
            CHECK(x.most == Approx(y.most));
            CHECK(x.step == Approx(y.step));
            CHECK(x.sizes == y.sizes);
            CHECK(x.bothWays == y.bothWays);
            CHECK(x.offIn == y.offIn);
            REQUIRE(x.actions.size() == y.actions.size());
            for (std::size_t k = 0; k < x.actions.size(); ++k) {
                CHECK(x.actions[k].kind == y.actions[k].kind);
                CHECK(x.actions[k].spacing == Approx(y.actions[k].spacing));
                if (x.actions[k].kind == model::BlockActionKind::Stretch) { // DXF lists the objects of the others
                    CHECK(x.actions[k].frame.min.distanceTo(y.actions[k].frame.min) < 1e-9);
                    CHECK(x.actions[k].frame.max.distanceTo(y.actions[k].frame.max) < 1e-9);
                }
                CHECK(x.actions[k].factor == Approx(y.actions[k].factor));
                CHECK(x.actions[k].atStart == y.actions[k].atStart);
                CHECK(((x.actions[k].offIn | x.offIn) == (y.actions[k].offIn | y.offIn)));
            }
        }
    }
    for (const auto& block : a.blocks()) {
        const auto same = b.findBlock(block->name);
        CHECK(same->traits.behavior.choices == block->traits.behavior.choices);
        CHECK(same->traits.behavior.looks.name == block->traits.behavior.looks.name);
        CHECK(same->traits.behavior.looks.position.distanceTo(block->traits.behavior.looks.position) < 1e-9);
        CHECK(seenIn(*same) == seenIn(*block));
    }
    REQUIRE(a.entityCount() == b.entityCount());
    for (std::size_t i = 0; i < a.entityCount(); ++i) {
        const auto& x = std::get<model::Insert>(a.entities()[i].geometry);
        const auto& y = std::get<model::Insert>(b.entities()[i].geometry);
        CHECK(x.blockName() == y.blockName());
        CHECK(x.block->look == y.block->look);
        CHECK(model::definitionOf(y.block) == b.findBlock(y.blockName()));
        for (std::size_t k = 0; k < x.block->traits.behavior.parameters.size(); ++k) {
            const auto value = model::parameterValue(*x.block, k);
            const auto same = model::parameterValue(*y.block, k);
            CHECK(value.x == Approx(same.x).margin(1e-9));
            CHECK(value.y == Approx(same.y).margin(1e-9));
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

TEST_CASE("A drawing file keeps every kind of parameter", "[io][native][lengths]") {
    const auto doc = dynamic();
    const auto text = native::serialize(doc);
    CHECK(text.contains("37"));
    const auto back = native::deserialize(text);
    REQUIRE(back.has_value());
    requireSame(doc, *back);
}

TEST_CASE("DXF keeps every kind of parameter", "[io][dxf][lengths]") {
    const auto doc = dynamic();
    const auto path = std::filesystem::temp_directory_path() / "microcad_block_parameters.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto text = contentOf(path);
    const auto back = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(back.has_value());
    requireSame(doc, back->document);
    for (const char* kind : {"BLOCKROTATEACTION", "BLOCKFLIPACTION", "BLOCKMOVEACTION", "BLOCKARRAYACTION", "BLOCKLOOKUPACTION"}) {
        CHECK(text.contains(std::string{kind} + "\n  5\n"));
    }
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
        other.replace(at, action.size(), "BLOCKPOLARSTRETCHACTION\n  5\n");
    }
    std::ofstream{path, std::ios::binary | std::ios::trunc} << other;
    const auto plain = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(plain.has_value());
    REQUIRE(plain->document.entityCount() == doc.entityCount());
    const auto& insert = std::get<model::Insert>(plain->document.entities()[1].geometry);
    CHECK(insert.blockName().starts_with("*U"));
    CHECK(insert.block->traits.behavior.parameters.empty());
    CHECK(plain->document.entities()[1].boundingBox().width() == Approx(doc.entities()[1].boundingBox().width()));
}

TEST_CASE("A drawing file keeps the looks of blocks", "[io][native][lengths][looks]") {
    const auto doc = looks();
    const auto text = native::serialize(doc);
    CHECK(text.contains("38"));
    const auto back = native::deserialize(text);
    REQUIRE(back.has_value());
    requireSame(doc, *back);
    CHECK_FALSE(native::serialize(dynamic()).contains("hidden_in"));
}

TEST_CASE("DXF keeps the looks of blocks", "[io][dxf][lengths][looks]") {
    const auto doc = looks();
    const auto path = std::filesystem::temp_directory_path() / "microcad_block_looks.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto text = contentOf(path);
    const auto back = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(back.has_value());
    CHECK(text.contains("BLOCKVISIBILITYPARAMETER"));
    // Which looks leave an object out is told by the parameter alone.
    CHECK(text.contains("\n 60\n1\n"));
    CHECK_FALSE(text.contains("\n60\n6\n"));
    CHECK_FALSE(text.contains("\n60\n3\n"));
    CHECK(back->document.blocks().size() == doc.blocks().size()); // no "*U1" is left
    requireSame(doc, back->document);
}

TEST_CASE("Files keep what is turned off in some looks", "[io][native][dxf][lengths][looks]") {
    const auto doc = partlyOff();
    const auto text = native::serialize(doc);
    CHECK(text.contains("39"));
    CHECK_FALSE(native::serialize(looks()).contains("off_in"));
    const auto back = native::deserialize(text);
    REQUIRE(back.has_value());
    requireSame(doc, *back);

    const auto path = std::filesystem::temp_directory_path() / "microcad_block_off.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto read = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(read.has_value());
    CHECK(read->document.blocks().size() == 1);
    requireSame(doc, read->document);
}

TEST_CASE("Files keep what scales and what turns to a line", "[io][native][dxf][lengths]") {
    model::BlockParameter width{"Width", {0, 0}, {90, 0}};
    width.actions = {
        {{{-5, -5}, {95, 95}}, 1.0, false, model::BlockActionKind::Scale}, {{{100, 0}, {120, 20}}, 1.0, false, model::BlockActionKind::Scale}
    };
    width.actions[1].base = geo::Vec2{110, 10};
    width.actions.push_back({{{80, -20}, {100, 5}}, 1.0, false}); // the end of the arc is not stretched
    width.actions.push_back({{{-1, 200}, {1, 250}}, 0.5, false});
    width.actions.back().angle = 1.5;
    width.actions[2].spared = {{{85, -15}, {95, -15}}};
    width.actions[0].spared = {{{20, 30}, {30, 30}}};
    model::BlockTraits traits;
    traits.behavior.parameters = {width};
    traits.behavior.alignment = model::BlockAlignment{{45, 0}, {1, 0}};
    model::Document doc;
    REQUIRE(doc.defineBlock(model::makeBlock(
        "Door", {}, {part(geo::Arc{{0, 0}, 90, {}, geo::Angle::fromDegrees(90)}), part(geo::Circle{{110, 10}, 3}),
                    part(geo::LineSegment{{0, -10}, {90, -10}}),
                    part(geo::LineSegment{{0, 190}, {0, 240}}),
                    part(geo::LineSegment{{85, -15}, {95, -15}}), part(geo::LineSegment{{20, 30}, {30, 30}})}, traits
    )));
    doc.addEntity(model::Insert{doc.findBlock("Door"), {0, 0}, 1, 1, {}}, model::LayerId{1});
    doc.addEntity(model::Insert{model::withLengths(doc.findBlock("Door"), {120}), {300, 0}, 1, 1, geo::Angle::fromDegrees(30)}, model::LayerId{1});

    const auto text = native::serialize(doc);
    CHECK(text.contains("\"schema_version\": 40"));
    const auto back = native::deserialize(text);
    REQUIRE(back.has_value());
    requireSame(doc, *back);

    const auto path = std::filesystem::temp_directory_path() / "microcad_block_scale.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto read = dxf::makeDxfReader()->readFile(path);
    REQUIRE(read.has_value());
    requireSame(doc, read->document);

    // Laid across the line, it stays an ordinary block.
    auto across = contentOf(path);
    const std::string_view kind = "AcDbBlockAlignmentParameter\n280\n1\n";
    REQUIRE(across.contains(kind));
    across.replace(across.find(kind), kind.size(), "AcDbBlockAlignmentParameter\n280\n0\n");
    std::ofstream{path, std::ios::binary | std::ios::trunc} << across;
    const auto plain = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(plain.has_value());
    CHECK(plain->document.findBlock("Door")->traits.behavior.empty());
}

TEST_CASE("A DXF block with objects MicroCAD cannot tell apart shows one look", "[io][dxf][lengths][looks]") {
    model::BlockParameter place{"Place", {0, 0}, {0, 0}};
    place.kind = model::BlockParameterKind::Place;
    place.actions = {{{{-5, -5}, {5, 5}}, 1.0, false, model::BlockActionKind::Move}};
    model::BlockTraits traits;
    traits.behavior.parameters = {place};
    traits.behavior.looks = {"Look", {0, 20}, {{"One", 1}, {"Two", 2}}};
    auto other = part(geo::Circle{{50, 0}, 5});
    other.hiddenIn = 1;
    model::Document doc;
    REQUIRE(doc.defineBlock(model::makeBlock("Lamp", {}, {part(geo::Circle{{0, 0}, 2}), part(geo::Circle{{0, 0}, 2}), other}, traits)));
    doc.addEntity(model::Insert{doc.findBlock("Lamp"), {0, 0}, 1, 1, {}}, model::LayerId{1});
    const auto path = std::filesystem::temp_directory_path() / "microcad_block_same.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());

    // The action takes only one of two circles in the same place.
    auto text = contentOf(path);
    const auto action = text.find("AcDbBlockAction\n", text.find("BLOCKMOVEACTION\n  5\n"));
    REQUIRE(action != std::string::npos);
    const auto listed = text.find("330\n", action);
    text.erase(listed, text.find('\n', listed + 4) + 1 - listed);
    std::ofstream{path, std::ios::binary | std::ios::trunc} << text;
    const auto read = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(read.has_value());
    const auto block = read->document.findBlock("Lamp");
    CHECK(block->traits.behavior.empty());
    CHECK(block->entities.size() == 2);
    CHECK(read->document.entities()[0].boundingBox().width() == Approx(4));
}

TEST_CASE("Files keep two values with one grip", "[io][native][dxf][lengths]") {
    model::Document doc;
    const geo::BoundingBox right{{90, -10}, {110, 60}};
    const geo::BoundingBox top{{-10, 40}, {110, 60}};
    model::BlockTraits table;
    model::BlockParameter width{"Width", {0, 0}, {100, 0}};
    width.joined = true;
    width.sizes = {80, 160};
    width.actions = {{right, 1.0, false}, {top, 0.5, false}, {{{200, 0}, {220, 20}}, 1.0, false, model::BlockActionKind::Array, 30}};
    model::BlockParameter height{"Height", {0, 0}, {0, 50}};
    height.least = 20;
    height.step = 10;
    // Those that AutoCAD has as one with the width come first when read.
    height.actions = {{top, 0.5, false}, {{{200, 0}, {220, 20}}, 1.0, false, model::BlockActionKind::Array, 25}, {top, 1.0, false}};
    table.behavior.parameters = {width, height};
    table.behavior.choices = {{"Size", {50, -20}, {"Width", "Height"}, {{"Small", {80, 50}}, {"Large", {160, 90}}}}};
    REQUIRE(doc.defineBlock(model::makeBlock(
        "Table", {}, {part(geo::Polyline::makeRectangle({0, 0}, {100, 50})), part(geo::Polyline::makeRectangle({200, 0}, {220, 20}))}, table
    )));

    model::BlockTraits leader;
    model::BlockParameter length{"Length", {0, 0}, {0, 100}};
    length.joined = true;
    length.actions = {{{{-5, 95}, {5, 105}}, 1.0, false}, {{{-5, 110}, {5, 120}}, 1.0, false, model::BlockActionKind::Move}};
    model::BlockParameter angle{"Angle", {0, 0}, {0, 100}};
    angle.kind = model::BlockParameterKind::Turn;
    angle.least = -1.0;
    angle.most = 1.5;
    angle.actions = {{{{15, -5}, {25, 5}}, 1.0, false, model::BlockActionKind::Move}};
    leader.behavior.parameters = {length, angle};
    REQUIRE(doc.defineBlock(model::makeBlock("Leader", {}, {
        part(geo::LineSegment{{0, 10}, {0, 100}}), part(geo::Circle{{0, 115}, 2}), part(geo::Circle{{20, 0}, 2})
    }, leader)));
    const auto add = [&](const char* name, std::vector<model::BlockValue> values, const geo::Vec2& at) {
        doc.addEntity(model::Insert{model::withValues(doc.findBlock(name), std::move(values)), at, 1, 1, {}}, model::LayerId{1});
    };
    add("Table", {}, {0, 0});
    add("Table", {{160}, {90}}, {500, 0});
    add("Table", {{80}}, {1000, 0});
    add("Leader", {}, {0, 500});
    add("Leader", {{150}, {-0.5}}, {500, 500});
    add("Leader", {{100}, {1.25}}, {1000, 500});

    const auto text = native::serialize(doc);
    CHECK(text.contains("\"schema_version\": 41"));
    const auto back = native::deserialize(text);
    REQUIRE(back.has_value());
    requireSame(doc, *back);

    const auto path = std::filesystem::temp_directory_path() / "microcad_block_pairs.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto dxf = contentOf(path);
    CHECK(dxf.contains("BLOCKPOLARSTRETCHACTION"));
    const auto read = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(read.has_value());
    REQUIRE(read->document.findBlock("Table")->traits.behavior.partnerOf(0) == 1U);
    requireSame(doc, read->document);
}

TEST_CASE("Files keep tables with angles, looks and descriptions", "[io][native][dxf][lengths][looks]") {
    model::Document doc;
    model::BlockTraits valve;
    model::BlockParameter length{"Length", {0, 0}, {100, 100}};
    length.joined = true;
    model::BlockParameter angle{"Angle", {0, 0}, {100, 100}};
    angle.kind = model::BlockParameterKind::Turn;
    model::BlockParameter turn{"Turn", {0, 0}, {0, 50}};
    turn.kind = model::BlockParameterKind::Turn;
    model::BlockParameter side{"Side", {0, 0}, {0, 100}};
    side.kind = model::BlockParameterKind::Flip;
    valve.behavior.parameters = {length, angle, turn, side};
    valve.behavior.looks = {"Look", {0, -40}, {{"Plan", 1}, {"Front", 2}}};
    model::BlockChoice table{"Type", {50, -20}, {"Length", "Angle", "Turn", "Side"}};
    table.texts = {"Part number", "Weight"};
    table.rows = {{"A", {80, 0.5, 0.25, 0}, {"100-A", ""}}, {"B", {120, -0.5, -0.25, 1}, {"100-B", "7 kg"}, 2}};
    valve.behavior.choices = {table};
    REQUIRE(doc.defineBlock(model::makeBlock("Valve", {}, {part(geo::Circle{{0, 0}, 10})}, valve)));
    const auto block = doc.findBlock("Valve");
    doc.addEntity(model::Insert{block, {0, 0}, 1, 1, {}}, model::LayerId{1});
    doc.addEntity(model::Insert{model::withRow(block, table, 1), {500, 0}, 1, 1, {}}, model::LayerId{1});

    const auto text = native::serialize(doc);
    CHECK(text.contains("\"schema_version\": 42"));
    const auto back = native::deserialize(text);
    REQUIRE(back.has_value());
    requireSame(doc, *back);

    const auto path = std::filesystem::temp_directory_path() / "microcad_block_table.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    // A look the insert calls otherwise than the block is found by the row.
    auto content = contentOf(path);
    const auto state = content.find("Front", content.find("135625452"));
    REQUIRE(state != std::string::npos);
    std::ofstream{path, std::ios::binary | std::ios::trunc} << content.replace(state, 5, "Elevation");
    const auto read = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(read.has_value());
    const auto same = read->document.findBlock("Valve");
    REQUIRE(same->traits.behavior.choices.size() == 1);
    const auto& its = same->traits.behavior.choices[0];
    CHECK(its.parameters == table.parameters);
    CHECK(its.texts == table.texts);
    REQUIRE(its.rows.size() == 2);
    for (std::size_t r = 0; r < 2; ++r) {
        CHECK(its.rows[r].name == table.rows[r].name);
        CHECK(its.rows[r].texts == table.rows[r].texts);
        CHECK(its.rows[r].look == table.rows[r].look);
        for (std::size_t i = 0; i < table.parameters.size(); ++i) {
            CHECK(its.rows[r].values[i] == Approx(table.rows[r].values[i]));
        }
    }
    const auto& second = std::get<model::Insert>(read->document.entities()[1].geometry);
    CHECK(model::chosenRow(*second.block, its) == 1);
}

TEST_CASE("A table of properties of AutoCAD becomes a table of the block", "[io][dxf][lengths]") {
    model::Document doc;
    model::BlockTraits traits;
    traits.behavior.parameters = {{"Width", {0, 0}, {100, 0}}};
    REQUIRE(doc.defineBlock(model::makeBlock("Park", {}, {part(geo::LineSegment{{0, 0}, {100, 0}})}, traits)));
    doc.addEntity(model::Insert{doc.findBlock("Park"), {0, 0}, 1, 1, {}}, model::LayerId{1});
    const auto path = std::filesystem::temp_directory_path() / "microcad_property_table.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    auto text = contentOf(path);
    // Adds two nodes to the graph, and the variable that names the rows.
    const auto graph = text.find("ACAD_EVALUATION_GRAPH\n", text.find("OBJECTS\n"));
    REQUIRE(graph != std::string::npos);
    const auto end = text.find("  0\n", graph);
    const std::string nodes = "360\nF0001\n360\nF0002\n";
    const std::string objects =
        "  0\nBLOCKPROPERTIESTABLE\n  5\nF0001\n100\nAcDbEvalExpr\n 90\n90\n100\nAcDbBlock1PtParameter\n1010\n50.0\n1020\n-20.0\n1030\n0.0\n"
        "100\nAcDbBlockPropertiesTable\n 90\n2\n300\nBlock Table1\n301\n\n 91\n2\n"
        "340\nF0002\n300\n\n301\nUserVariable\n 90\n91\n170\n-9999\n170\n1\n300\nCustom\n340\n0\n"
        "340\nF0009\n300\n\n301\nUpdatedDistance\n 90\n1\n170\n-9999\n170\n-9999\n340\n0\n"
        " 92\n2\n 90\n0\n170\n1\n300\n1 Space\n170\n40\n140\n100.0\n 90\n1\n170\n1\n300\n2 Spaces\n170\n40\n140\n200.0\n 93\n2\n"
        "  0\nBLOCKUSERPARAMETER\n  5\nF0002\n100\nAcDbEvalExpr\n 90\n91\n100\nAcDbBlockUserParameter\n330\nF0003\n"
        "  0\nACDBASSOCVARIABLE\n  5\nF0003\n100\nAcDbAssocVariable\n 90\n2\n  1\nSpaces\n  1\n\n";
    text.insert(end, nodes + objects);
    std::ofstream{path, std::ios::binary | std::ios::trunc} << text;
    const auto read = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(read.has_value());
    const auto& behavior = read->document.findBlock("Park")->traits.behavior;
    REQUIRE(behavior.choices.size() == 1);
    CHECK(behavior.choices[0] == model::BlockChoice{"Spaces", {50, -20}, {"Width"}, {{"1 Space", {100}}, {"2 Spaces", {200}}}});
}

TEST_CASE("Files keep constraints and measured parameters", "[io][native][dxf][lengths][constraints]") {
    using Spot = model::ConstraintSpot;
    const auto at = [](std::uint64_t id, Spot spot, std::uint32_t side = 0) { return model::ConstraintPlace{model::EntityId{id}, side, spot}; };
    model::Document doc;
    auto outline = part(geo::Polyline::makeRectangle({0, 0}, {100, 50}));
    outline.id = model::EntityId{1};
    auto hole = part(geo::Circle{{50, 25}, 5});
    hole.id = model::EntityId{2};
    model::BlockTraits traits;
    auto& behavior = traits.behavior;
    for (const std::uint32_t side : {0U, 2U}) {
        behavior.constraints.push_back({model::ConstraintKind::Horizontal, {at(1, Spot::Curve, side)}});
        behavior.constraints.push_back({model::ConstraintKind::Vertical, {at(1, Spot::Curve, side + 1)}});
    }
    behavior.constraints.push_back({model::ConstraintKind::Vertical, {at(1, Spot::Middle), at(2, Spot::Centre)}});
    behavior.constraints.push_back({model::ConstraintKind::Fixed, {at(1, Spot::Start)}});
    model::BlockParameter width;
    width.name = "Width";
    width.sizes = {100, 250};
    width.measure = model::BlockMeasure{model::MeasureKind::Distance, {at(1, Spot::Start), at(1, Spot::End)}};
    model::BlockParameter diameter;
    diameter.name = "Hole";
    diameter.measure = model::BlockMeasure{model::MeasureKind::Diameter, {at(2, Spot::Curve)}};
    behavior.parameters = {width, diameter};
    const auto plate = model::makeBlock("Plate", {}, {outline, hole}, traits);
    REQUIRE(plate->traits.behavior.constraints.size() == 6);
    REQUIRE(doc.defineBlock(plate));
    doc.addEntity(model::Insert{model::withLengths(plate, {250, 12}), {10, 0}}, model::LayerId{1});

    const auto text = native::serialize(doc);
    CHECK(text.contains("\"schema_version\": 43"));
    const auto back = native::deserialize(text);
    REQUIRE(back);
    CHECK(back->findBlock("Plate")->traits == plate->traits);
    const auto& insert = std::get<model::Insert>(back->entities().front().geometry);
    CHECK(model::lengthOf(*insert.block, 0) == Approx(250));
    CHECK(std::get<geo::Circle>(insert.block->entities[1].geometry).center.x == Approx(125));

    // Formulas and variables need a newer file.
    auto counting = plate->traits;
    counting.behavior.parameters[1].formula = "Width / share";
    counting.behavior.variables = {{"share", "20"}};
    model::Document other;
    const auto drilled = model::makeBlock("Drilled", {}, {outline, hole}, counting);
    REQUIRE(other.defineBlock(drilled));
    other.addEntity(model::Insert{model::withLengths(drilled, {250}), {}}, model::LayerId{1});
    const auto newer = native::serialize(other);
    CHECK(newer.contains("\"schema_version\": 44"));
    const auto same = native::deserialize(newer);
    REQUIRE(same);
    CHECK(same->findBlock("Drilled")->traits == drilled->traits);
    CHECK(model::lengthOf(*std::get<model::Insert>(same->entities().front().geometry).block, 1) == Approx(12.5));

    // DXF has them too.
    const auto path = std::filesystem::temp_directory_path() / "microcad_block_constraints.dxf";
    REQUIRE(dxf::makeDxfWriter()->writeFile(doc, path).has_value());
    const auto read = dxf::makeDxfReader()->readFile(path);
    std::filesystem::remove(path);
    REQUIRE(read.has_value());
    const auto& reopened = read->document;
    CHECK(reopened.findBlock("Plate")->traits.behavior.constraints.size() == 6);
    const auto& wide = std::get<model::Insert>(reopened.entities().front().geometry);
    CHECK(wide.boundingBox().max.x == Approx(260));
    CHECK(model::lengthOf(*wide.block, 0) == Approx(250));
    CHECK(model::lengthOf(*wide.block, 1) == Approx(12));
}
