// Two versions of a drawing made into one.

#include "../document_compare.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Associations.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Fields.hpp>
#include <pongocad/core/model/Groups.hpp>
#include <pongocad/io/native/DrawingMerge.hpp>

#include <catch2/catch_test_macros.hpp>

#include <functional>
#include <memory>
#include <random>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace native = pongocad::io::native;

using native::DrawingMerge;
using native::Keep;
using Kind = native::MergeConflict::Kind;
using model::Document;
using model::EntityId;

namespace {

constexpr model::ColorRgb kRed{255, 0, 0};
constexpr model::ColorRgb kBlue{0, 0, 255};

/// As if saved and opened again, as versions from git are.
Document reopened(const Document& document) {
    auto read = native::deserialize(native::serialize(document));
    REQUIRE(read.has_value());
    return std::move(*read);
}

Document with(Document document, const std::function<void(Document&)>& change) {
    change(document);
    return reopened(document);
}

void edit(Document& document, EntityId id, const std::function<void(model::Entity&)>& change) {
    auto entity = *document.findEntity(id);
    change(entity);
    REQUIRE(document.updateEntity(entity));
}

DrawingMerge merge(const Document& base, const Document& mine, const Document& theirs) {
    auto out = DrawingMerge::of(&base, mine, theirs);
    INFO((out ? std::string{} : out.error().message));
    REQUIRE(out.has_value());
    return std::move(*out);
}

Document result(const DrawingMerge& merge, const std::vector<Keep>& answers = {}) {
    auto out = merge.result(answers);
    INFO((out ? std::string{} : out.error().message));
    REQUIRE(out.has_value());
    return std::move(*out);
}

/// Without a question.
Document merged(const Document& base, const Document& mine, const Document& theirs) {
    const auto out = merge(base, mine, theirs);
    REQUIRE(out.conflicts().empty());
    return result(out);
}

const geo::LineSegment& lineOf(const Document& document, EntityId id) {
    REQUIRE(document.findEntity(id) != nullptr);
    return std::get<geo::LineSegment>(document.findEntity(id)->geometry);
}

struct Lines {
    Document base{};
    EntityId first{};
    EntityId second{};

    Lines() {
        first = base.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
        second = base.addEntity(geo::LineSegment{{0, 5}, {10, 5}});
        base = reopened(base);
    }
};

void moveUp(model::Entity& entity) { entity.geometry = model::translateGeometry(entity.geometry, {0, 1}); }

} // namespace

TEST_CASE("Changes of one side come as they are", "[merge]") {
    const auto base = reopened(pongocad::test::makeSampleDrawing());
    const auto changed = with(base, [](Document& document) {
        document.addLayer("Nowa", kRed);
        edit(document, document.entities()[3].id, moveUp);
        document.removeEntity(document.entities()[5].id);
        document.addEntity(geo::Circle{{1, 1}, 7});
        document.setUnits({.insertUnit = 6});
    });
    CHECK(native::serialize(merged(base, base, base)) == native::serialize(base));
    CHECK(native::serialize(merged(base, changed, base)) == native::serialize(changed));
    CHECK(native::serialize(merged(base, base, changed)) == native::serialize(changed));
    CHECK(native::serialize(merged(base, changed, changed)) == native::serialize(changed));
}

TEST_CASE("Changes of different objects are put together", "[merge]") {
    const Lines d;
    const auto mine = with(d.base, [&](Document& document) {
        edit(document, d.first, moveUp);
        document.addEntity(geo::Circle{{0, 0}, 1});
    });
    const auto theirs = with(d.base, [&](Document& document) {
        document.removeEntity(d.second);
        document.addEntity(geo::Circle{{0, 0}, 2}); // gets the same number as the other one
    });
    const auto out = merged(d.base, mine, theirs);
    CHECK(out.entityCount() == 3);
    CHECK(lineOf(out, d.first).start.y == 1);
    CHECK(out.findEntity(d.second) == nullptr);
}

TEST_CASE("Notes of two people are put together", "[merge][notes]") {
    const Lines d;
    const auto noted = [&](const char* text, EntityId on, const char* written) {
        return [=](Document& document) {
            auto notes = document.notes();
            notes.push_back({.number = model::nextNoteNumber(notes), .objects = {on}, .text = text, .written = written});
            document.setNotes(std::move(notes));
        };
    };
    const auto mine = with(d.base, noted("mine", d.first, "2027-01-02T10:00:00"));
    const auto theirs = with(d.base, [&](Document& document) {
        document.addEntity(geo::Circle{{0, 0}, 1});
        const auto added = document.addEntity(geo::Circle{{0, 0}, 2});
        noted("theirs", added, "2027-01-02T11:00:00")(document);
    });
    const auto mineToo = with(mine, [](Document& document) { document.addEntity(geo::Circle{{9, 9}, 9}); });
    const auto out = merged(d.base, mineToo, theirs);
    REQUIRE(out.notes().size() == 2);
    CHECK(out.notes()[0].text == "mine");
    CHECK(out.notes()[0].number == 1);
    CHECK(out.notes()[1].text == "theirs");
    CHECK(out.notes()[1].number == 2);
    REQUIRE(out.notes()[1].objects.size() == 1); // it has another number now
    const auto* circle = out.findEntity(out.notes()[1].objects.front());
    REQUIRE(circle != nullptr);
    CHECK(std::get<geo::Circle>(circle->geometry).radius == 2);
}

TEST_CASE("Different things said about one object are put together", "[merge]") {
    const Lines d;
    const auto mine = with(d.base, [&](Document& document) { edit(document, d.first, moveUp); });
    const auto theirs = with(d.base, [&](Document& document) { edit(document, d.first, [](auto& entity) { entity.color = kRed; }); });
    const auto out = merged(d.base, mine, theirs);
    CHECK(lineOf(out, d.first).start.y == 1);
    CHECK(out.findEntity(d.first)->color == kRed);
}

TEST_CASE("An object changed in two ways waits for an answer", "[merge]") {
    const Lines d;
    const auto mine = with(d.base, [&](Document& document) { edit(document, d.first, moveUp); });
    const auto theirs = with(d.base, [&](Document& document) {
        edit(document, d.first, [](auto& entity) {
            entity.geometry = geo::LineSegment{{0, 0}, {20, 0}};
            entity.color = kRed;
        });
    });
    const auto both = merge(d.base, mine, theirs);
    REQUIRE(both.conflicts().size() == 1);
    const auto& conflict = both.conflicts().front();
    CHECK(conflict.kind == Kind::Object);
    CHECK(conflict.object == d.first);
    CHECK(conflict.shape);
    CHECK_FALSE(conflict.look);
    CHECK(conflict.canKeepBoth());
    CHECK(lineOf(result(both), d.first).start.y == 1);
    CHECK(result(both).findEntity(d.first)->color == kRed); // nobody else touched it
    CHECK(lineOf(result(both, {Keep::Theirs}), d.first).end.x == 20);
    CHECK(result(both, {Keep::Both}).entityCount() == 3);
}

TEST_CASE("An object removed here and changed there waits for an answer", "[merge]") {
    const Lines d;
    const auto mine = with(d.base, [&](Document& document) { document.removeEntity(d.first); });
    const auto theirs = with(d.base, [&](Document& document) { edit(document, d.first, moveUp); });
    const auto both = merge(d.base, mine, theirs);
    REQUIRE(both.conflicts().size() == 1);
    CHECK(both.conflicts().front().removedInMine);
    CHECK_FALSE(both.conflicts().front().canKeepBoth());
    CHECK(result(both).findEntity(d.first) == nullptr);
    CHECK(lineOf(result(both, {Keep::Theirs}), d.first).start.y == 1);
}

TEST_CASE("The number of a removed object given to a new one misleads nobody", "[merge]") {
    const Lines d;
    const auto mine = with(reopened(with(d.base, [&](Document& document) { document.removeEntity(d.second); })), [&](Document& document) {
        REQUIRE(document.addEntity(geo::Circle{{100, 100}, 1}) == d.second);
    });
    const auto theirs = with(d.base, [&](Document& document) { edit(document, d.second, moveUp); });
    const auto both = merge(d.base, mine, theirs);
    REQUIRE(both.conflicts().size() == 1);
    CHECK(both.conflicts().front().removedInMine);
    CHECK(result(both).entityCount() == 2);
    CHECK(result(both, {Keep::Theirs}).entityCount() == 3);
}

TEST_CASE("One new object in both is not drawn twice", "[merge]") {
    const Lines d;
    const auto mine = with(d.base, [&](Document& document) {
        document.addEntity(geo::Circle{{0, 0}, 1});
        document.addEntity(geo::Circle{{0, 0}, 2});
    });
    const auto theirs = with(d.base, [&](Document& document) { document.addEntity(geo::Circle{{0, 0}, 2}); });
    CHECK(merged(d.base, mine, theirs).entityCount() == 4);
}

TEST_CASE("New layers of both sides stay apart", "[merge]") {
    const Lines d;
    const auto adding = [&](const char* name, double y) {
        return with(d.base, [&](Document& document) { document.addEntity(geo::LineSegment{{0, y}, {1, y}}, document.addLayer(name, kRed)); });
    };
    const auto out = merged(d.base, adding("Okna", 20), adding("Drzwi", 30));
    REQUIRE(out.findLayerByName("Okna") != nullptr);
    REQUIRE(out.findLayerByName("Drzwi") != nullptr);
    for (const auto& entity : out.entities()) {
        const auto y = entity.boundingBox().min.y;
        if (y >= 20) {
            CHECK(out.findLayer(entity.layerId)->name == (y < 25 ? "Okna" : "Drzwi"));
        }
    }
    const auto same = merged(d.base, adding("Okna", 20), adding("okna", 30)); // one layer with one look
    CHECK(same.layers().size() == d.base.layers().size() + 1);
}

TEST_CASE("Settings of a layer are merged one by one", "[merge]") {
    Lines d;
    const auto layer = d.base.addLayer("Okna", kRed);
    const auto changing = [&](const std::function<void(model::Layer&)>& change) {
        return with(d.base, [&](Document& document) {
            auto its = *document.findLayer(layer);
            change(its);
            REQUIRE(document.updateLayer(its));
        });
    };
    const auto renamed = changing([](auto& its) { its.name = "Okna PCV"; });
    const auto blue = changing([](auto& its) { its.color = kBlue; });
    const auto out = merged(d.base, renamed, blue);
    CHECK(out.findLayer(layer)->name == "Okna PCV");
    CHECK(out.findLayer(layer)->color == kBlue);

    const auto green = changing([](auto& its) { its.color = {0, 255, 0}; });
    const auto both = merge(d.base, green, blue);
    REQUIRE(both.conflicts().size() == 1);
    CHECK(both.conflicts().front().kind == Kind::Layer);
    CHECK(both.conflicts().front().name == "Okna");
    CHECK(result(both, {Keep::Theirs}).findLayer(layer)->color == kBlue);
}

TEST_CASE("A layer removed here and used there stays", "[merge]") {
    Lines d;
    const auto layer = d.base.addLayer("Okna", kRed);
    d.base = reopened(d.base);
    const auto without = with(d.base, [&](Document& document) { REQUIRE(document.removeLayer(layer)); });
    const auto used = with(d.base, [&](Document& document) { document.addEntity(geo::Circle{{0, 0}, 1}, layer); });
    CHECK(merged(d.base, without, used).findLayer(layer) != nullptr);
    CHECK(merged(d.base, used, without).findLayer(layer) != nullptr);
    CHECK(merged(d.base, without, d.base).findLayer(layer) == nullptr);
    CHECK(merged(d.base, d.base, without).findLayer(layer) == nullptr);
}

TEST_CASE("Blocks are merged by their names", "[merge]") {
    const auto block = [](const char* name, double radius) {
        model::Entity circle;
        circle.geometry = geo::Circle{{0, 0}, radius};
        return model::makeBlock(name, {}, {circle});
    };
    Lines d;
    REQUIRE(d.base.defineBlock(block("Drzwi", 1)));
    const auto insert = d.base.addEntity(model::Insert{d.base.findBlock("Drzwi"), {5, 5}});
    d.base = reopened(d.base);
    const auto defining = [&](const char* name, double radius) { return with(d.base, [&](Document& document) { REQUIRE(document.defineBlock(block(name, radius))); }); };
    const auto moved = with(d.base, [&](Document& document) { edit(document, insert, moveUp); });

    const auto out = merged(d.base, moved, defining("Drzwi", 3));
    const auto& its = std::get<model::Insert>(out.findEntity(insert)->geometry);
    CHECK(its.position.y == 6);
    CHECK(out.findEntity(insert)->boundingBox().width() == 6);
    CHECK(merged(d.base, defining("Okno", 1), defining("Szafa", 1)).blocks().size() == 3);

    const auto both = merge(d.base, defining("Drzwi", 3), defining("Drzwi", 4));
    REQUIRE(both.conflicts().size() == 1);
    CHECK(both.conflicts().front().kind == Kind::Block);
    CHECK(result(both).findEntity(insert)->boundingBox().width() == 6);
    CHECK(result(both, {Keep::Theirs}).findEntity(insert)->boundingBox().width() == 8);
}

TEST_CASE("Blocks that would contain each other are refused", "[merge]") {
    const auto block = [](const char* name, const model::BlockPtr& inside) {
        model::Entity part;
        part.geometry = inside ? model::EntityGeometry{model::Insert{inside, {1, 1}}} : model::EntityGeometry{geo::Circle{{0, 0}, 1}};
        return model::makeBlock(name, {}, {part});
    };
    Lines d;
    REQUIRE(d.base.defineBlock(block("A", nullptr)));
    REQUIRE(d.base.defineBlock(block("B", nullptr)));
    const auto mine = with(d.base, [&](Document& document) { REQUIRE(document.defineBlock(block("A", document.findBlock("B")))); });
    const auto theirs = with(d.base, [&](Document& document) { REQUIRE(document.defineBlock(block("B", document.findBlock("A")))); });
    CHECK_FALSE(DrawingMerge::of(&d.base, mine, theirs).has_value());
}

TEST_CASE("A style changed there reaches the objects changed here", "[merge]") {
    Lines d;
    const auto text = d.base.addEntity(geo::Text{{0, 0}, 2.5, {}, "Salon"});
    d.base = reopened(d.base);
    const auto moved = with(d.base, [&](Document& document) { edit(document, text, moveUp); });
    const auto wide = with(d.base, [&](Document& document) {
        auto styles = document.textStyles();
        styles.styles.front().widthFactor = 0.5;
        document.setTextStyles(styles);
    });
    const auto out = merged(d.base, moved, wide);
    CHECK(std::get<geo::Text>(out.findEntity(text)->geometry).position.y == 1);
    CHECK(std::get<geo::Text>(out.findEntity(text)->geometry).style.widthFactor == 0.5);
}

TEST_CASE("Words and the place of a text are merged", "[merge]") {
    Lines d;
    const auto text = d.base.addEntity(geo::Text{{0, 0}, 2.5, {}, "Salon"});
    d.base = reopened(d.base);
    const auto saying = [&](const char* words) {
        return with(d.base, [&](Document& document) { edit(document, text, [&](auto& entity) { std::get<geo::Text>(entity.geometry).content = words; }); });
    };
    const auto moved = with(d.base, [&](Document& document) { edit(document, text, moveUp); });
    CHECK(std::get<geo::Text>(merged(d.base, moved, saying("Kuchnia")).findEntity(text)->geometry).content == "Kuchnia");
    const auto both = merge(d.base, saying("Pokój"), saying("Kuchnia"));
    REQUIRE(both.conflicts().size() == 1);
    CHECK(both.conflicts().front().content);
    CHECK_FALSE(both.conflicts().front().shape);
}

TEST_CASE("What is told about an object is merged field by field", "[merge]") {
    Lines d;
    const auto telling = [&](Document& document, std::map<std::string, std::string, std::less<>> values) {
        std::vector<model::DataField> fields;
        for (const auto& [name, value] : values) {
            fields.push_back({name, model::DataKind::Text, {}});
        }
        document.setDataSets({{"Okno", fields}});
        model::ObjectData data;
        data.sets["Okno"] = std::move(values);
        edit(document, d.first, [&](auto& entity) { entity.data = std::make_shared<const model::ObjectData>(data); });
    };
    d.base = with(d.base, [&](Document& document) { telling(document, {{"Numer", "1"}}); });
    const auto mine = with(d.base, [&](Document& document) { telling(document, {{"Numer", "1"}, {"Producent", "A"}}); });
    const auto theirs = with(d.base, [&](Document& document) { telling(document, {{"Numer", "2"}, {"Cena", "100"}}); });
    const auto out = merged(d.base, mine, theirs);
    const auto& data = *out.findEntity(d.first)->data;
    CHECK(data.value("Okno", "Numer") == "2");
    CHECK(data.value("Okno", "Producent") == "A");
    CHECK(data.value("Okno", "Cena") == "100");
    CHECK(out.dataSets().front().fields.size() == 3);

    const auto other = with(d.base, [&](Document& document) { telling(document, {{"Numer", "3"}}); });
    const auto both = merge(d.base, other, theirs);
    REQUIRE(both.conflicts().size() == 1);
    CHECK(both.conflicts().front().data);
    CHECK(result(both).findEntity(d.first)->data->value("Okno", "Numer") == "3");
    CHECK(result(both, {Keep::Theirs}).findEntity(d.first)->data->value("Okno", "Numer") == "2");
}

TEST_CASE("Dimensions follow what the other side has moved", "[merge]") {
    Lines d;
    const auto dimensioning = [&](Document& document) {
        const auto id = document.addEntity(geo::Dimension{.kind = geo::DimensionKind::Aligned, .first = {0, 0}, .second = {10, 0}, .linePoint = {5, -5}});
        document.setLinks(id, model::linksOf(document, *document.findEntity(id)));
        REQUIRE(document.findEntity(id)->links);
        return id;
    };
    const auto stretching = [&](geo::Vec2 start, geo::Vec2 end) {
        return [=](Document& document) {
            pongocad::core::commands::UndoStack undo;
            auto line = *document.findEntity(EntityId{1});
            line.geometry = geo::LineSegment{start, end};
            undo.executeAndPush(std::make_unique<pongocad::core::commands::ModifyEntitiesCommand>(std::vector{*document.findEntity(EntityId{1})}, std::vector{line}), document);
        };
    };
    REQUIRE(d.first == EntityId{1});
    EntityId dimension;
    const auto mine = with(d.base, [&](Document& document) { dimension = dimensioning(document); });
    const auto theirs = with(d.base, stretching({0, 0}, {20, 0}));
    const auto ends = [&](const Document& document) {
        const auto& its = std::get<geo::Dimension>(document.findEntity(dimension)->geometry);
        return std::pair{its.first.x, its.second.x};
    };
    CHECK(ends(merged(d.base, mine, theirs)) == std::pair{0.0, 20.0});
    CHECK(ends(merged(d.base, theirs, mine)) == std::pair{0.0, 20.0});
}

TEST_CASE("Numbers are changed wherever they are mentioned", "[merge]") {
    const Lines d;
    const auto mine = with(d.base, [&](Document& document) {
        for (int i = 0; i < 9; ++i) {
            document.addEntity(geo::Point{{1.0 * i, 50}});
        }
    });
    EntityId line;
    const auto theirs = with(d.base, [&](Document& document) {
        line = document.addEntity(geo::LineSegment{{0, 80}, {10, 80}});
        const auto text = document.addEntity(geo::Text{{0, 90}, 2.5, {}, "x"});
        edit(document, text, [&](auto& entity) {
            geo::TextRun run{.from = 0, .to = 1};
            run.format.field = geo::TextField{.kind = geo::TextFieldKind::Object, .object = line.value, .value = geo::TextObjectValue::Length};
            std::get<geo::Text>(entity.geometry).runs = {run};
        });
        const auto dimension = document.addEntity(geo::Dimension{});
        model::Links links;
        links.points[0] = model::Anchor{line, model::AnchorSpot::End, 0, 0, {}, false};
        document.setLinks(dimension, std::make_shared<const model::Links>(links));
        const auto group = std::make_shared<const model::ObjectGroup>("Para", "");
        for (const auto id : {line, text}) {
            edit(document, id, [&](auto& entity) { entity.group = group; });
        }
        model::BlockBehavior ties;
        ties.constraints.push_back({model::ConstraintKind::Horizontal, {{line, 0, model::ConstraintSpot::Curve}}, {}});
        document.setTies(ties);
    });
    const auto both = merge(d.base, mine, theirs);
    REQUIRE(both.conflicts().empty());
    const auto& renumbered = both.theirs();
    const auto isLine = [&](EntityId id) {
        const auto* its = renumbered.findEntity(id);
        return its != nullptr && std::holds_alternative<geo::LineSegment>(its->geometry) && its->boundingBox().min.y == 80;
    };
    int seen = 0;
    for (const auto& entity : renumbered.entities()) {
        if (const auto* text = std::get_if<geo::Text>(&entity.geometry)) {
            CHECK(isLine(EntityId{text->runs.front().format.field->object}));
            ++seen;
        }
        if (entity.links) {
            CHECK(isLine(entity.links->points[0]->object));
            ++seen;
        }
    }
    CHECK(seen == 2);
    const auto out = result(both);
    CHECK(out.entityCount() == 2 + 9 + 3);
    const auto groups = model::groupsOf(out);
    REQUIRE(groups.size() == 1);
    CHECK(groups.front().objects.size() == 2);
    CHECK(groups.front().group->name == "Para");
    REQUIRE(out.ties().constraints.size() == 1);
    CHECK(isLine(out.ties().constraints.front().places.front().object));
}

TEST_CASE("Drawings without a common beginning are put together", "[merge]") {
    const Lines d;
    Document other;
    other.addEntity(geo::Circle{{0, 0}, 1});
    const auto both = DrawingMerge::of(nullptr, d.base, reopened(other));
    REQUIRE(both.has_value());
    CHECK(both->conflicts().empty());
    CHECK(result(*both).entityCount() == 3);
}

TEST_CASE("Whatever two people do, their drawings can be merged", "[merge]") {
    std::mt19937 random{5}; // NOLINT(cert-msc51-cpp): the same each time
    const auto sample = reopened(pongocad::test::makeSampleDrawing());
    const auto changes = [&](Document& document) {
        for (auto times = 1 + random() % 6; times > 0; --times) {
            const auto id = document.entities()[random() % document.entityCount()].id;
            switch (random() % 7) {
                case 0: document.removeEntity(id); break;
                case 1: edit(document, id, moveUp); break;
                case 2: edit(document, id, [](auto& entity) { entity.color = kRed; }); break;
                case 3: document.addEntity(geo::Circle{{static_cast<double>(random() % 9), 0}, 1}); break;
                case 4: document.addEntity(geo::Point{{1, 1}}, document.addLayer("Warstwa" + std::to_string(random() % 3), kBlue)); break;
                case 5: {
                    auto layer = document.layers()[random() % document.layers().size()];
                    layer.frozen = !layer.frozen && layer.id != document.activeLayerId();
                    document.updateLayer(layer);
                    break;
                }
                default: {
                    auto layouts = document.layouts();
                    layouts.push_back(document.makeLayout());
                    document.setLayouts(layouts);
                    break;
                }
            }
        }
    };
    for (int round = 0; round < 60; ++round) {
        INFO("round " << round);
        const auto mine = with(sample, changes);
        const auto theirs = with(sample, changes);
        CHECK(native::serialize(merged(sample, mine, sample)) == native::serialize(mine));
        CHECK(native::serialize(merged(sample, sample, theirs)) == native::serialize(theirs));
        const auto both = merge(sample, mine, theirs);
        for (const auto keep : {Keep::Mine, Keep::Theirs, Keep::Both}) {
            const auto out = result(both, std::vector(both.conflicts().size(), keep));
            // Nothing new of either side is lost.
            for (const auto* side : {&both.mine(), &both.theirs()}) {
                for (const auto& entity : side->entities()) {
                    if (sample.findEntity(entity.id) == nullptr) {
                        CHECK(out.findEntity(entity.id) != nullptr);
                    }
                }
            }
        }
        CHECK(merge(sample, theirs, mine).conflicts().size() == both.conflicts().size());

        // Neither is what only one of them changed or removed.
        const auto out = result(both);
        const auto isSame = [](const model::Entity* a, const model::Entity* b) {
            return (a == nullptr) == (b == nullptr)
                && (a == nullptr || (a->color == b->color && geo::areClose(a->boundingBox().min, b->boundingBox().min, 1e-9) && a->layerId == b->layerId));
        };
        for (const auto& entity : sample.entities()) {
            const auto* here = both.mine().findEntity(entity.id);
            const auto* there = both.theirs().findEntity(entity.id);
            if (isSame(here, &entity)) {
                CHECK(isSame(out.findEntity(entity.id), there));
            } else if (isSame(there, &entity)) {
                CHECK(isSame(out.findEntity(entity.id), here));
            }
        }
    }
}
