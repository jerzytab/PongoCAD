// Groups of objects in both formats.

#include <microcad/core/geometry/Leader.hpp>
#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/model/Groups.hpp>
#include <microcad/io/dxf/DxfFactory.hpp>
#include <microcad/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace dxf = microcad::io::dxf;
namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
namespace native = microcad::io::native;

namespace {

void join(model::Document& doc, const std::vector<model::EntityId>& ids, model::ObjectGroup group) {
    const auto shared = std::make_shared<const model::ObjectGroup>(std::move(group));
    for (const auto id : ids) {
        auto entity = *doc.findEntity(id);
        entity.group = shared;
        doc.updateEntity(entity);
    }
}

model::Document drawing() {
    model::Document doc;
    std::vector<model::EntityId> ids;
    for (int i = 0; i < 5; ++i) {
        ids.push_back(doc.addEntity(geo::Circle{{i * 50.0, 0}, 10.0 + i}));
    }
    join(doc, {ids[0], ids[2], ids[3]}, {"Łazienka parter", "Za ścianą"});
    join(doc, {ids[1], ids[4]}, {});
    return doc;
}

void check(const model::Document& doc) {
    const auto groups = model::groupsOf(doc);
    REQUIRE(groups.size() == 2);
    CHECK(groups[0].group->name == "Łazienka parter");
    CHECK(groups[0].group->description == "Za ścianą");
    REQUIRE(groups[0].objects.size() == 3);
    CHECK(std::get<geo::Circle>(doc.findEntity(groups[0].objects[1])->geometry).radius == 12.0);
    CHECK(groups[1].group->name.empty());
    CHECK(groups[1].objects.size() == 2);
}

std::filesystem::path fileFor(const char* name) {
    return std::filesystem::temp_directory_path() / name;
}

} // namespace

TEST_CASE("Groups are kept in the native format", "[io][native][group]") {
    const auto text = native::serialize(drawing());
    CHECK(text.contains("\"schema_version\": 62"));
    const auto read = native::deserialize(text);
    REQUIRE(read);
    check(*read);

    model::Document plain;
    plain.addEntity(geo::Circle{{0, 0}, 5.0});
    CHECK_FALSE(native::serialize(plain).contains("\"schema_version\": 62"));
}

TEST_CASE("Groups are kept in DXF", "[io][dxf][group]") {
    const auto path = fileFor("microcad_groups.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(drawing(), path));
    const auto read = dxf::makeDxfReader()->readFile(path);
    REQUIRE(read);
    check(read->document);
    std::filesystem::remove(path);
}

TEST_CASE("Of groups within groups the outer one is read from DXF", "[io][dxf][group]") {
    const auto path = fileFor("microcad_nested_groups.dxf");
    REQUIRE(dxf::makeDxfWriter()->writeFile(drawing(), path));
    std::string text;
    {
        std::ifstream in{path, std::ios::binary};
        text.assign(std::istreambuf_iterator<char>{in}, {});
    }
    // The second group also gets the objects of the first one.
    const auto first = text.find("AcDbGroup");
    const auto members = text.find("340\n", first);
    const auto end = text.find("  0\n", members);
    const auto second = text.find("340\n", text.find("AcDbGroup", end));
    text.insert(second, text.substr(members, end - members));
    {
        std::ofstream out{path, std::ios::binary | std::ios::trunc};
        out << text;
    }
    const auto read = dxf::makeDxfReader()->readFile(path);
    REQUIRE(read);
    const auto groups = model::groupsOf(read->document);
    REQUIRE(groups.size() == 1);
    CHECK(groups.front().objects.size() == 5);
    std::filesystem::remove(path);
}
