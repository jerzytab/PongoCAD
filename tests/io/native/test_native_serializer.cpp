#include "../document_compare.hpp"

#include <pongocad/core/model/SlopeStrokes.hpp>
#include <pongocad/core/model/Associations.hpp>
#include <pongocad/core/text/Language.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>

namespace {

namespace native = pongocad::io::native;
using pongocad::test::isClose;
using pongocad::test::makeSampleDrawing;
using pongocad::test::requireSameDrawing;

// Every value must survive exactly: the native format is lossless.
constexpr double kExact = 0.0;

struct InEnglish {
    InEnglish() { pongocad::core::text::setLanguage(pongocad::core::text::Language::English); }
    ~InEnglish() { pongocad::core::text::setLanguage(pongocad::core::text::Language::Polish); }
    InEnglish(const InEnglish&) = delete;
    InEnglish& operator=(const InEnglish&) = delete;
};

std::filesystem::path tempPath(const std::string& name) {
    return std::filesystem::temp_directory_path() / ("pongocad_test_" + name);
}

std::string replaceFirst(std::string text, const std::string& from, const std::string& to) {
    const auto pos = text.find(from);
    REQUIRE(pos != std::string::npos);
    text.replace(pos, from.size(), to);
    return text;
}

} // namespace

TEST_CASE("Native format keeps every entity, layer and id exactly", "[io][native]") {
    const auto original = makeSampleDrawing();

    const auto loaded = native::deserialize(native::serialize(original));

    REQUIRE(loaded.has_value());
    requireSameDrawing(original, *loaded, true, kExact);
    CHECK(loaded->activeLayerId() == original.activeLayerId());
    CHECK(loaded->activeColor() == original.activeColor());
}

TEST_CASE("Errors of a drawing file are in the language of the program", "[io][native][language]") {
    const auto drawing = makeSampleDrawing();
    const auto text = native::serialize(drawing);
    const InEnglish english;
    CHECK(native::deserialize("{}").error().message == "This is not a PongoCAD drawing");
    const auto noLayers = native::deserialize(replaceFirst(text, "\"layers\"", "\"none\""));
    REQUIRE_FALSE(noLayers.has_value());
    CHECK(noLayers.error().message.starts_with("file: "));
    CHECK(native::serialize(drawing) == text); // what is saved does not depend on it
}

TEST_CASE("Native format: new entities after loading get fresh ids", "[io][native]") {
    const auto original = makeSampleDrawing();
    auto loaded = native::deserialize(native::serialize(original));
    REQUIRE(loaded.has_value());

    const auto newId = loaded->addEntity(pongocad::test::LineSegment{});

    CHECK(newId.value > original.entities().back().id.value);
}

TEST_CASE("Native format: an empty drawing round-trips", "[io][native]") {
    const pongocad::core::model::Document empty;

    const auto loaded = native::deserialize(native::serialize(empty));

    REQUIRE(loaded.has_value());
    requireSameDrawing(empty, *loaded, true, kExact);
}

TEST_CASE("Native format names its format and schema version", "[io][native]") {
    const auto json = native::serialize(makeSampleDrawing());

    CHECK(json.find(R"("format": "pongocad-drawing")") != std::string::npos);
    CHECK(json.find(R"("schema_version": 54)") != std::string::npos);
}

TEST_CASE("Native format rejects broken or foreign files", "[io][native]") {
    const auto valid = native::serialize(makeSampleDrawing());

    SECTION("not JSON") {
        CHECK_FALSE(native::deserialize("{ this is not json").has_value());
    }
    SECTION("JSON of another program") {
        CHECK_FALSE(native::deserialize(R"({"hello": "world"})").has_value());
    }
    SECTION("newer schema version") {
        const auto result = native::deserialize(
            replaceFirst(valid, R"("schema_version": 54)", R"("schema_version": 99)")
        );
        REQUIRE_FALSE(result.has_value());
        CHECK(result.error().message.find("99") != std::string::npos);
    }
    SECTION("unknown entity type") {
        CHECK_FALSE(native::deserialize(replaceFirst(valid, R"("type": "circle")", R"("type": "blob")")).has_value());
    }
    SECTION("entity on a missing layer") {
        CHECK_FALSE(native::deserialize(replaceFirst(valid, R"("layer": 1,)", R"("layer": 777,)")).has_value());
    }
    SECTION("missing coordinate") {
        CHECK_FALSE(native::deserialize(replaceFirst(valid, R"("radius")", R"("radios")")).has_value());
    }
}

TEST_CASE("Native files are written and read back", "[io][native]") {
    const auto path = tempPath("roundtrip.pongo");
    const auto original = makeSampleDrawing();

    REQUIRE(native::saveFile(original, path).has_value());
    const auto loaded = native::loadFile(path);

    REQUIRE(loaded.has_value());
    requireSameDrawing(original, *loaded, true, kExact);
    std::filesystem::remove(path);
}

TEST_CASE("Saving replaces an existing file", "[io][native]") {
    const auto path = tempPath("replace.pongo");
    {
        std::ofstream old{path};
        old << "old content";
    }

    REQUIRE(native::saveFile(makeSampleDrawing(), path).has_value());

    CHECK(native::loadFile(path).has_value());
    std::filesystem::remove(path);
}

TEST_CASE("Files are compressed, and older plain ones still open", "[io][native]") {
    const auto path = tempPath("compressed.pongo");
    const auto write = [&](const std::string& content) { std::ofstream{path, std::ios::binary | std::ios::trunc} << content; };
    const auto original = makeSampleDrawing();
    REQUIRE(native::saveFile(original, path).has_value());
    std::string content;
    {
        std::ifstream file{path, std::ios::binary};
        content.assign(std::istreambuf_iterator<char>{file}, {});
    }
    const auto plain = native::serialize(original);
    CHECK(content.starts_with("PONG"));
    CHECK(content.size() * 3 < plain.size());
    CHECK_FALSE(content.contains("schema_version"));
    write("MCAD" + content.substr(4)); // as MicroCAD wrote it
    CHECK(native::loadFile(path).has_value());

    write(plain);
    const auto older = native::loadFile(path);
    REQUIRE(older.has_value());
    requireSameDrawing(original, *older, true, kExact);

    const auto refused = [&](const std::string& damaged) {
        write(damaged);
        const auto result = native::loadFile(path);
        return !result && result.error().message.contains("uszkodzony");
    };
    CHECK(refused(content.substr(0, content.size() / 2)));
    CHECK(refused(content.substr(0, 8)));
    auto changed = content;
    changed[content.size() / 2] = static_cast<char>(changed[content.size() / 2] ^ 0x55);
    CHECK(refused(changed));
    auto huge = content;
    huge[8] = '\xff'; // the length: 4 GB
    CHECK(refused(huge));
    std::filesystem::remove(path);
}

TEST_CASE("Loading a missing file reports an error", "[io][native]") {
    const auto result = native::loadFile(tempPath("does_not_exist.pongo"));

    REQUIRE_FALSE(result.has_value());
    CHECK_FALSE(result.error().message.empty());
}

TEST_CASE("Files without line styles read as continuous lines", "[io][native][linestyle]") {
    const std::string v2 = R"({"format": "microcad-drawing", "schema_version": 2, "name": "stary",
        "active_layer": 1, "active": {"color": "bylayer"},
        "layers": [{"id": 1, "name": "0", "color": {"r": 1, "g": 2, "b": 3},
                    "visible": true, "frozen": false, "locked": false}],
        "entities": [{"id": 1, "type": "point", "layer": 1, "color": "bylayer", "position": [0, 0]}]})";
    const auto doc = pongocad::io::native::deserialize(v2);
    REQUIRE(doc.has_value());
    CHECK(doc->layers().front().linetype == pongocad::core::model::LinetypeId::continuous());
    CHECK(doc->entities().front().linetype.isByLayer());
    CHECK(doc->entities().front().lineweight.isByLayer());

    std::string bad = v2;
    bad.replace(bad.find(R"("position")"), 0, R"("linetype": "NIEMA", )");
    CHECK_FALSE(pongocad::io::native::deserialize(bad).has_value());
}

TEST_CASE("Texts of older files get the Standard style, unknown styles are refused", "[io][native][text]") {
    const std::string v6 = R"({"format": "microcad-drawing", "schema_version": 6, "name": "stary",
        "active_layer": 1, "active": {"color": "bylayer"},
        "layers": [{"id": 1, "name": "0", "color": {"r": 1, "g": 2, "b": 3},
                    "visible": true, "frozen": false, "locked": false}],
        "entities": [{"id": 1, "type": "text", "layer": 1, "color": "bylayer", "position": [0, 0], "height": 2.5,
                      "rotation_rad": 0, "content": "a", "align_h": "left", "align_v": "baseline"}]})";
    const auto doc = pongocad::io::native::deserialize(v6);
    REQUIRE(doc.has_value());
    using pongocad::core::geometry::Text;
    CHECK(std::get<Text>(doc->entities().front().geometry).style == pongocad::core::geometry::TextStyle{});

    for (const char* wrong : {R"("style": "NIEMA", )", R"("width_factor": 0, )", R"("oblique_rad": 1.6, )"}) {
        INFO(wrong);
        std::string bad = v6;
        bad.replace(bad.find(R"("content")"), 0, wrong);
        CHECK_FALSE(pongocad::io::native::deserialize(bad).has_value());
    }
}

TEST_CASE("Native reader refuses broken blocks", "[io][native][block]") {
    using namespace pongocad::core;
    model::Document doc;
    model::Entity line;
    line.geometry = geometry::LineSegment{{0.0, 0.0}, {1.0, 0.0}};
    doc.addEntity(model::Insert{model::makeBlock("Klamra", {}, {line}), {2.0, 3.0}, 1.0, 1.0, {}});
    const auto valid = native::serialize(doc);
    REQUIRE(native::deserialize(valid).has_value());
    for (const auto& [from, to] : {
             std::pair{R"("block": "Klamra")", R"("block": "Inny")"},
             std::pair{R"("name": "Klamra")", R"("name": "")"},
             std::pair{R"("scale_x": 1)", R"("scale_x": 0)"},
         }) {
        INFO(to);
        const auto broken = replaceFirst(valid, from, to);
        REQUIRE(broken != valid);
        CHECK_FALSE(native::deserialize(broken).has_value());
    }
}

TEST_CASE("Layouts of a file must be complete", "[io][native][layout]") {
    const auto valid = native::serialize(makeSampleDrawing());
    REQUIRE(native::deserialize(valid).has_value());
    CHECK(native::deserialize(valid)->currentSpace().isModel());

    CHECK_FALSE(native::deserialize(replaceFirst(valid, R"("space": 2)", R"("space": 77)")).has_value());
    CHECK_FALSE(native::deserialize(replaceFirst(valid, R"("name": "Szczegóły")", R"("name": "Rzut żółty")")).has_value());
    CHECK_FALSE(native::deserialize(replaceFirst(valid, R"("width": 420)", R"("width": 0)")).has_value());
    // A sheet view cannot lie in the model.
    CHECK_FALSE(native::deserialize(replaceFirst(valid, R"("type": "circle")", R"("type": "sheet_view")")).has_value());
}

TEST_CASE("Native format: drawings of schema 9 have no attributes", "[io][native][attribute]") {
    pongocad::core::model::Document doc;
    REQUIRE(doc.defineBlock(pongocad::core::model::makeBlock("B", {}, {})));
    doc.addEntity(pongocad::core::model::Insert{doc.findBlock("B"), {}, 1.0, 1.0, {}, {}});
    const auto bytes = native::serialize(doc);
    CHECK(bytes.find("attribute") == std::string::npos);
    const auto old = replaceFirst(bytes, "\"schema_version\": 14", "\"schema_version\": 9");
    const auto loaded = native::deserialize(old);
    REQUIRE(loaded.has_value());
    CHECK(std::get<pongocad::core::model::Insert>(loaded->entities()[0].geometry).attributes.empty());
}

TEST_CASE("Native format: tables of schema 12 had a text style and one height", "[io][native][table]") {
    namespace geo = pongocad::core::geometry;
    pongocad::core::model::Document doc;
    auto table = geo::Table::make(1, 2, 10.0, 5.0);
    table.style = doc.currentTableStyle();
    doc.addEntity(table);
    auto old = replaceFirst(native::serialize(doc), "\"schema_version\": 14", "\"schema_version\": 12");
    old = replaceFirst(old, "\"scale\": 1,\n            \"style\"", "\"text_height\": 5, \"align_h\": \"right\", \"style\"");
    const auto loaded = native::deserialize(old);
    REQUIRE(loaded.has_value());
    const auto& read = std::get<geo::Table>(loaded->entities()[0].geometry);
    CHECK(geo::isClose(read.textHeight(), 5.0));
    CHECK(geo::isClose(read.margin(), 2.0));
    CHECK(read.align == geo::TextAlignH::Right);
    CHECK(read.style.name == "Tabela Standard");
    CHECK(read.style.textStyle.name == "Standard");
}

TEST_CASE("Native format keeps what follows what", "[io][native][links]") {
    namespace model = pongocad::core::model;
    namespace geo = pongocad::core::geometry;
    model::Document doc;
    const auto line = doc.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    const auto dimension = doc.addEntity(geo::Dimension{});
    const auto hatch = doc.addEntity(geo::Hatch{{geo::Polyline::makeRectangle({0, 0}, {5, 5})}, {}, 1.0, {}, {}});
    model::Links onLine;
    onLine.points[0] = model::Anchor{line, model::AnchorSpot::End, 0, 0, {}, false};
    onLine.points[2] = model::Anchor{line, model::AnchorSpot::Segment, 3, 7, hatch, true};
    doc.setLinks(dimension, std::make_shared<const model::Links>(onLine));
    model::Links around;
    around.boundary = {line, dimension};
    around.outlines = true;
    around.reach = {{0, 0}, {5, 5}};
    doc.setLinks(hatch, std::make_shared<const model::Links>(around));

    const auto bytes = native::serialize(doc);
    const auto loaded = native::deserialize(bytes);
    REQUIRE(loaded.has_value());
    CHECK_FALSE(loaded->findEntity(line)->links);
    REQUIRE(loaded->findEntity(dimension)->links);
    CHECK(loaded->findEntity(dimension)->links->points == onLine.points);
    REQUIRE(loaded->findEntity(hatch)->links);
    CHECK(loaded->findEntity(hatch)->links->boundary == around.boundary);
    CHECK(loaded->findEntity(hatch)->links->outlines);
    CHECK(isClose(loaded->findEntity(hatch)->links->reach.max.x, 5.0));

    const auto slope = doc.addEntity(model::slopeInsert({{{0, 0}, {0, -8}}}, {}, "Skarpa 1"));
    model::Links between;
    between.slope = model::SlopeEdges{line, hatch};
    doc.setLinks(slope, std::make_shared<const model::Links>(between));
    const auto more = native::deserialize(native::serialize(doc));
    REQUIRE(more.has_value());
    REQUIRE(more->findEntity(slope)->links);
    CHECK(more->findEntity(slope)->links->slope == between.slope);

    // Links of a damaged file are left out, the objects are not.
    const auto odd = native::deserialize(replaceFirst(bytes, "\"spot\": \"end\"", "\"spot\": \"nowhere\""));
    REQUIRE(odd.has_value());
    CHECK_FALSE(odd->findEntity(dimension)->links->points[0]);
}

TEST_CASE("Native file: a removed default dimension style stays removed", "[io][native][styles]") {
    pongocad::core::model::Document doc;
    auto styles = doc.dimensionStyles();
    styles.styles[0].name = "Plan";
    doc.setDimensionStyles(styles, {{"ISO-25", "Plan"}});
    const auto loaded = native::deserialize(native::serialize(doc));
    REQUIRE(loaded.has_value());
    CHECK(loaded->dimensionStyles() == styles);
}

TEST_CASE("Native format: leaders of schema 53 were in dimension styles", "[io][native][leader]") {
    namespace geo = pongocad::core::geometry;
    pongocad::core::model::Document doc;
    auto dimensions = doc.dimensionStyles();
    dimensions.styles.push_back(dimensions.styles[0]);
    dimensions.styles[1].name = "Plan";
    dimensions.styles[1].textHeight = 5.0;
    doc.setDimensionStyles(dimensions);
    geo::Leader leader;
    leader.points = {{0, 0}, {10, 10}};
    leader.text = "a";
    leader.style = geo::leaderStyleOf(dimensions.styles[1]);
    const auto id = doc.addEntity(leader);
    auto old = replaceFirst(native::serialize(doc), "\"schema_version\": 54", "\"schema_version\": 53");
    old = replaceFirst(old, "\"leader_styles\"", "\"not_there\"");
    const auto loaded = native::deserialize(old);
    REQUIRE(loaded.has_value());
    const auto& read = std::get<geo::Leader>(loaded->findEntity(id)->geometry);
    CHECK(read.style == leader.style);
    REQUIRE(loaded->findLeaderStyle("Plan") != nullptr);
    CHECK(loaded->findLeaderStyle("Plan")->textHeight == 5.0);
    const auto again = native::deserialize(native::serialize(*loaded));
    REQUIRE(again.has_value());
    CHECK(again->leaderStyles() == loaded->leaderStyles());
}

TEST_CASE("Native format: a drawing asks for no newer program than it needs", "[io][native]") {
    namespace geo = pongocad::core::geometry;
    pongocad::core::model::Document doc;
    const auto has = [&](const char* version) {
        return native::serialize(doc).find(std::string{"\"schema_version\": "} + version) != std::string::npos;
    };
    doc.addEntity(geo::LineSegment{{0.0, 0.0}, {1.0, 0.0}});
    CHECK(has("14"));
    geo::Hatch hatch;
    hatch.loops = {geo::Polyline::makeRectangle({0.0, 0.0}, {10.0, 10.0})};
    hatch.gradient.emplace();
    doc.addEntity(hatch);
    CHECK(has("15"));
    pongocad::core::model::Entity part;
    part.geometry = geo::Region{hatch.loops};
    REQUIRE(doc.defineBlock(pongocad::core::model::makeBlock("B", {}, {part})));
    CHECK(has("16"));
    doc.addEntity(geo::ConstructionLine{{0.0, 0.0}, {1.0, 0.0}, true});
    CHECK(has("17"));
}

TEST_CASE("Native file: units of the drawing", "[io][native][units]") {
    using namespace pongocad::core::model;
    Document doc;
    const auto plain = native::serialize(doc);
    CHECK_FALSE(plain.contains("\"units\"")); // older programs still open it
    CHECK(native::deserialize(plain)->units() == DrawingUnits{});
    const DrawingUnits units{LengthFormat::Fractional, 0, AngleFormat::Surveyors, 8, true, 90.0, 0};
    doc.setUnits(units);
    const auto bytes = native::serialize(doc);
    CHECK(bytes.contains("\"schema_version\": 18"));
    CHECK(native::deserialize(bytes)->units() == units);
    CHECK_FALSE(native::deserialize(replaceFirst(bytes, "\"insert\": 0", "\"insert\": 77")).has_value());
    CHECK_FALSE(native::deserialize(replaceFirst(bytes, "\"length_precision\": 0", "\"x\": 0")).has_value());
}

TEST_CASE("Native format keeps the draw order", "[io][native][draworder]") {
    namespace model = pongocad::core::model;
    using model::Document;
    using namespace pongocad::core::geometry;
    Document doc;
    const auto first = doc.addEntity(LineSegment{{0, 0}, {10, 0}});
    pongocad::core::geometry::Hatch hatch;
    hatch.loops.push_back(Polyline::makeRectangle({0, 0}, {10, 10}));
    const auto fill = doc.addEntity(hatch);
    const auto last = doc.addEntity(Circle{{5, 5}, 2});
    CHECK_FALSE(native::serialize(doc).contains("draw_key")); // older programs still open it

    doc.setDrawPlaces(model::placesAfterMove(doc, std::vector{first, fill}, model::DrawMove::Front));
    const auto bytes = native::serialize(doc);
    CHECK(bytes.contains("\"schema_version\": 19"));
    const auto loaded = native::deserialize(bytes);
    REQUIRE(loaded.has_value());
    const std::vector ids{last, fill, first};
    CHECK(model::inDrawOrder(*loaded, ids) == model::inDrawOrder(doc, ids));
    CHECK(loaded->findEntity(fill)->ordered);
}

TEST_CASE("Native format keeps the layers frozen in a sheet view", "[io][native][layout]") {
    namespace model = pongocad::core::model;
    model::Document doc;
    const auto a = doc.addLayer("A", {});
    const auto layout = doc.makeLayout();
    doc.setLayouts({layout});
    doc.setCurrentSpace(layout.id);
    model::SheetView view;
    const auto id = doc.addEntity(view);
    CHECK_FALSE(native::serialize(doc).contains("frozen_layers"));

    auto entity = *doc.findEntity(id);
    std::get<model::SheetView>(entity.geometry).frozenLayers = {a, model::LayerId{777}}; // the second was deleted
    doc.updateEntity(entity);
    const auto bytes = native::serialize(doc);
    CHECK(bytes.contains("\"schema_version\": 20"));
    const auto loaded = native::deserialize(bytes);
    REQUIRE(loaded.has_value());
    CHECK(std::get<model::SheetView>(loaded->findEntity(id)->geometry).frozenLayers == std::vector{a});
    CHECK_FALSE(native::deserialize(replaceFirst(bytes, "777", "-7")).has_value());
}

TEST_CASE("Native format keeps the looks of layers in a sheet view", "[io][native][layout]") {
    namespace model = pongocad::core::model;
    model::Document doc;
    const auto a = doc.addLayer("A", {});
    const auto b = doc.addLayer("B", {});
    const auto layout = doc.makeLayout();
    doc.setLayouts({layout});
    doc.setCurrentSpace(layout.id);
    model::SheetView view;
    const auto dashed = doc.findLinetypeByName("DASHED")->id;
    view.setLook({model::LayerId{777}, {}, {}, model::Lineweight{50}}); // deleted since
    view.setLook({b, {}, dashed, model::Lineweight::standard()});
    view.setLook({a, model::ColorRgb{10, 20, 30}, {}, {}});
    REQUIRE(view.looks.size() == 3);
    CHECK(view.looks.front().layer == a); // sorted
    const auto id = doc.addEntity(view);
    const auto bytes = native::serialize(doc);
    CHECK(bytes.contains("\"schema_version\": 34"));
    const auto loaded = native::deserialize(bytes);
    REQUIRE(loaded.has_value());
    const auto& back = std::get<model::SheetView>(loaded->findEntity(id)->geometry);
    view.setLook({model::LayerId{777}, {}, {}, {}}); // takes it away
    CHECK(back.looks == view.looks);
    CHECK_FALSE(native::deserialize(replaceFirst(bytes, "777", "-7")).has_value());
}

TEST_CASE("Saved states of layers are kept", "[io][native][layers]") {
    namespace model = pongocad::core::model;
    model::Document doc;
    const auto a = doc.addLayer("A", {255, 0, 0});
    CHECK_FALSE(native::serialize(doc).contains("layer_states"));
    auto state = model::captureLayerState(doc, "Żółty", "opis");
    state.active = a;
    state.layers.front().frozen = true;
    auto other = state;
    other.name = "Drugi";
    doc.setLayerStates({state, other});
    const auto bytes = native::serialize(doc);
    CHECK(bytes.contains("\"schema_version\": 21"));
    const auto loaded = native::deserialize(bytes);
    REQUIRE(loaded.has_value());
    CHECK(loaded->layerStates() == doc.layerStates());
    CHECK_FALSE(native::deserialize(replaceFirst(bytes, "Drugi", "Żółty")).has_value());

    state.layers.back().id = model::LayerId{777}; // deleted since
    doc.setLayerStates({state});
    const auto without = native::deserialize(native::serialize(doc));
    REQUIRE(without.has_value());
    CHECK(without->layerStates().front().layers.size() == state.layers.size() - 1);
}

TEST_CASE("Layers that are not printed are kept", "[io][native][layers]") {
    namespace model = pongocad::core::model;
    model::Document doc;
    const auto a = doc.addLayer("Pomocnicza", {255, 0, 0});
    CHECK_FALSE(native::serialize(doc).contains("\"printed\""));
    auto layer = *doc.findLayer(a);
    layer.printed = false;
    doc.updateLayer(layer);
    const auto bytes = native::serialize(doc);
    CHECK(bytes.contains("\"schema_version\": 22"));
    const auto loaded = native::deserialize(bytes);
    REQUIRE(loaded.has_value());
    CHECK(loaded->layers() == doc.layers());

    doc.setLayerStates({model::captureLayerState(doc, "Stan")});
    layer.printed = true;
    doc.updateLayer(layer);
    CHECK(native::serialize(doc).contains("\"schema_version\": 22"));
}

TEST_CASE("Dimensions that measure the model from a sheet are kept", "[io][native][links][layout]") {
    namespace model = pongocad::core::model;
    namespace geo = pongocad::core::geometry;
    model::Document doc;
    doc.addEntity(geo::LineSegment{{0, 0}, {1000, 0}});
    const auto layout = doc.makeLayout();
    doc.setLayouts({layout});
    doc.setCurrentSpace(layout.id);
    const auto view = doc.addEntity(model::SheetView{{100, 100}, 100, 100, {500, 200}, 0.05});
    geo::Dimension d;
    d.first = {75, 90};
    d.second = {125, 90};
    d.linePoint = {100, 80};
    CHECK_FALSE(native::serialize(doc).contains("\"schema_version\": 23"));
    d.viewFactor = 20.0;
    const auto id = doc.addEntity(d);
    doc.setLinks(id, model::linksOf(doc, *doc.findEntity(id)));

    const auto bytes = native::serialize(doc);
    CHECK(bytes.contains("\"schema_version\": 23"));
    const auto loaded = native::deserialize(bytes);
    REQUIRE(loaded.has_value());
    const auto* back = loaded->findEntity(id);
    CHECK(std::get<geo::Dimension>(back->geometry).measuredText() == "1000");
    REQUIRE(back->links);
    REQUIRE(back->links->through);
    CHECK(back->links->through->view == view);
    CHECK(isClose(back->links->through->as.scale, 0.05));
    CHECK(geo::areClose(back->links->through->as.viewCenter, {500, 200}));
}

TEST_CASE("Native format keeps formats of parts of a text", "[io][native][text]") {
    using namespace pongocad::core::geometry;
    pongocad::core::model::Document doc;
    Text text{{1.0, 2.0}, 2.5, Angle{}, "Rzut piętra m2"};
    text.columnWidth = 40.0;
    text.spacingFactor = 1.5;
    TextFormat look;
    look.bold = look.strikethrough = true;
    look.font = "ISOCPEUR";
    look.color = Rgb{1, 2, 3};
    look.heightFactor = 1.2;
    look.tracking = 0.9;
    look.widthFactor = 0.8;
    look.oblique = Angle::fromDegrees(12.0);
    TextFormat raised;
    raised.script = TextScript::Super;
    text.setRuns({{5, 12, look}, {14, 15, raised}});
    const auto id = doc.addEntity(text);
    const auto bytes = native::serialize(doc);
    CHECK(bytes.contains("\"schema_version\": 24"));
    const auto loaded = native::deserialize(bytes);
    REQUIRE(loaded.has_value());
    const auto& back = std::get<Text>(loaded->findEntity(id)->geometry);
    CHECK(back.runs == text.runs);
    CHECK(back.columnWidth == 40.0);
    CHECK(back.spacingFactor == 1.5);
    // Into the middle of "ę".
    CHECK_FALSE(native::deserialize(replaceFirst(bytes, "\"to\": 12", "\"to\": 8")).has_value());
}

TEST_CASE("Paragraphs and fractions of texts are kept", "[io][native][text]") {
    namespace geo = pongocad::core::geometry;
    pongocad::core::model::Document document;
    geo::Text text{{1.0, 2.0}, 3.0, geo::Angle{}, "1/2 a\nb\nc"};
    text.columnWidth = 40.0;
    geo::TextFormat stack;
    stack.script = geo::TextScript::Stack;
    text.setRuns({{0, 3, stack}});
    text.setParagraphs({{geo::TextSide::Justify, {}, 0.0}, {{}, geo::TextList::Bullet, 4.0}});
    document.addEntity(text);
    const auto bytes = pongocad::io::native::serialize(document);
    CHECK(bytes.contains("\"schema_version\": 25"));
    const auto loaded = pongocad::io::native::deserialize(bytes);
    REQUIRE(loaded.has_value());
    const auto& back = std::get<geo::Text>(loaded->entities().front().geometry);
    CHECK(back.runs == text.runs);
    CHECK(back.paragraphs == text.paragraphs);
}

TEST_CASE("What is said about a block is kept", "[io][native][block]") {
    namespace model = pongocad::core::model;
    model::Document document;
    const model::BlockTraits traits{.description = "Śruba\nz łbem", .insertUnit = 4, .uniformScale = true, .explodable = false};
    REQUIRE(document.defineBlock(model::makeBlock("Zwykły", {}, {})));
    CHECK_FALSE(pongocad::io::native::serialize(document).contains("\"schema_version\": 26"));
    REQUIRE(document.defineBlock(model::makeBlock("Śruba", {}, {}, traits)));
    const auto bytes = pongocad::io::native::serialize(document);
    CHECK(bytes.contains("\"schema_version\": 26"));
    const auto loaded = pongocad::io::native::deserialize(bytes);
    REQUIRE(loaded.has_value());
    CHECK(loaded->findBlock("Śruba")->traits == traits);
    CHECK(loaded->findBlock("Zwykły")->traits == model::BlockTraits{});
    CHECK_FALSE(pongocad::io::native::deserialize(replaceFirst(bytes, "\"unit\": 4", "\"unit\": 400")).has_value());
}

TEST_CASE("Texts and symbols of linetypes are kept", "[io][native][linestyle]") {
    namespace native = pongocad::io::native;
    pongocad::core::model::Document document;
    CHECK_FALSE(native::serialize(document).contains("\"schema_version\": 27"));
    const pongocad::core::geometry::LinePattern pattern{
        .dashes = {20.0, -4.0},
        .marks = {{.at = 22.0, .text = "wA ż", .height = 1.5}, {.at = 5.0, .offset = -0.5, .strokes = {{{0.0, 0.0}, {0.25, -1.0}}}, .filled = true}},
        .fromEnds = true
    };
    document.defineLinetype("WODA", "wodociąg", pattern);
    pongocad::core::model::BlockTraits traits;
    traits.sign = pongocad::core::model::SignKind::AreaAlong;
    REQUIRE(document.defineBlock(pongocad::core::model::makeBlock("Płot", {}, {}, traits)));
    const auto bytes = native::serialize(document);
    CHECK(bytes.contains("\"schema_version\": 27"));
    const auto loaded = native::deserialize(bytes);
    REQUIRE(loaded.has_value());
    const auto* linetype = loaded->findLinetypeByName("WODA");
    REQUIRE(linetype != nullptr);
    CHECK(pongocad::test::samePattern(linetype->pattern, pattern, 0.0));
    CHECK(loaded->findBlock("Płot")->traits.sign == pongocad::core::model::SignKind::AreaAlong);
    CHECK_FALSE(native::deserialize(replaceFirst(bytes, "\"height\": 1.5", "\"height\": 0")).has_value());
}

TEST_CASE("Signs of slopes and gates need newer schemas", "[io][native][slope]") {
    namespace native = pongocad::io::native;
    namespace model = pongocad::core::model;
    model::Document document;
    model::BlockTraits traits;
    traits.sign = model::SignKind::Area;
    REQUIRE(document.defineBlock(model::makeBlock("Plac", {}, {}, traits)));
    CHECK_FALSE(native::serialize(document).contains("\"schema_version\": 28"));
    traits.sign = model::SignKind::Slope;
    REQUIRE(document.defineBlock(model::makeBlock("Skarpa", {}, {}, traits)));
    const auto bytes = native::serialize(document);
    CHECK(bytes.contains("\"schema_version\": 28"));
    const auto loaded = native::deserialize(bytes);
    REQUIRE(loaded.has_value());
    CHECK(loaded->findBlock("Skarpa")->traits == traits);
    traits.sign = model::SignKind::Opening;
    REQUIRE(document.defineBlock(model::makeBlock("Brama", {}, {}, traits)));
    traits.sign = model::SignKind::AreaCorners;
    REQUIRE(document.defineBlock(model::makeBlock("Wiata", {}, {}, traits)));
    const auto newer = native::serialize(document);
    CHECK(newer.contains("\"schema_version\": 29"));
    const auto again = native::deserialize(newer);
    REQUIRE(again.has_value());
    CHECK(again->findBlock("Brama")->traits.sign == model::SignKind::Opening);
    CHECK(again->findBlock("Wiata")->traits == traits);
}

TEST_CASE("Constraints of a drawing are kept in the file", "[constraints][native]") {
    namespace geo = pongocad::core::geometry;
    namespace model = pongocad::core::model;
    model::Document doc;
    const auto one = doc.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    const auto other = doc.addEntity(geo::LineSegment{{10, 0}, {10, 5}});
    model::BlockBehavior ties;
    ties.constraints = {
        {model::ConstraintKind::Coincident, {{one, 0, model::ConstraintSpot::End}, {other, 0, model::ConstraintSpot::Start}}},
        {model::ConstraintKind::Fixed, {{other, 0, model::ConstraintSpot::End}}, {10, 5}}
    };
    doc.setTies(ties);
    const auto text = native::serialize(doc);
    const auto loaded = native::deserialize(text);
    REQUIRE(loaded);
    CHECK(loaded->ties() == ties);
    CHECK(loaded->blockBehavior() == nullptr);

    CHECK(text.contains(R"("schema_version": 49)")); // no dimension yet

    model::BlockParameter width;
    width.name = "W";
    width.measure = model::BlockMeasure{model::MeasureKind::Distance, {{one, 0, model::ConstraintSpot::Start}, {one, 0, model::ConstraintSpot::End}}};
    width.formula = "2 * v";
    width.end = {10, 0};
    ties.parameters = {width};
    ties.variables = {{"v", "5"}};
    doc.setTies(ties);
    const auto measured = native::deserialize(native::serialize(doc));
    REQUIRE(measured);
    CHECK(measured->ties() == ties);

    ties.parameters.clear();
    ties.variables.clear();
    doc.setTies(ties);
    doc.removeEntity(other); // what names nothing is left out
    const auto broken = native::deserialize(native::serialize(doc));
    REQUIRE(broken);
    CHECK(broken->ties().constraints.empty());
}

TEST_CASE("Native format keeps the width of polylines", "[io][native][width]") {
    pongocad::core::model::Document doc;
    pongocad::test::Polyline line;
    line.vertices = {{{0.0, 0.0}}, {{4.0, 0.0}}};
    doc.addEntity(line);
    CHECK_FALSE(native::serialize(doc).contains("widths")); // older programs still read it
    line.vertices = {{{0.0, 0.0}, 0.5, 1.0, 1.0}, {{4.0, 0.0}, 0.0, 3.0, 0.0}, {{8.0, 0.0}}};
    doc.addEntity(line);
    const auto text = native::serialize(doc);
    CHECK(text.contains(R"("schema_version": 51)"));
    const auto loaded = native::deserialize(text);
    REQUIRE(loaded.has_value());
    requireSameDrawing(doc, *loaded, true, kExact);
}

TEST_CASE("A dimension of points that have met opens again", "[constraints][native]") {
    namespace model = pongocad::core::model;
    model::Document doc;
    const auto one = doc.addEntity(pongocad::core::geometry::LineSegment{{0, 0}, {10, 0}});
    const auto other = doc.addEntity(pongocad::core::geometry::LineSegment{{10, 0}, {10, 5}});
    model::BlockParameter width;
    width.name = "W";
    width.measure = model::BlockMeasure{model::MeasureKind::Distance, {{one, 0, model::ConstraintSpot::End}, {other, 0, model::ConstraintSpot::Start}}};
    model::BlockBehavior ties;
    ties.parameters = {width};
    doc.setTies(ties);
    REQUIRE(doc.ties().parameters.size() == 1);
    const auto loaded = native::deserialize(native::serialize(doc));
    REQUIRE(loaded);
    CHECK(loaded->ties().parameters.size() == 1);
}

TEST_CASE("Identifiers that do not fit a number are refused", "[io][native]") {
    pongocad::core::model::Document document;
    document.addEntity(pongocad::core::geometry::LineSegment{{0, 0}, {10, 0}});
    const auto text = native::serialize(document);
    const auto place = text.find("\"id\": 1");
    REQUIRE(place != std::string::npos);
    CHECK_FALSE(native::deserialize(std::string{text}.replace(place, 7, "\"id\": 1e39")));
}
