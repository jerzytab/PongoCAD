// The .pongopack file and the folder of installed packages.

#include <pongocad/io/package/PackageLibrary.hpp>

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Block.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <array>

using namespace pongocad;
namespace geo = core::geometry;
namespace model = core::model;
namespace package = io::package;

namespace {

/// Hydrant on its layer, a frame with the hydrant in it, never inserted, and one more.
model::Document drawing() {
    model::Document out;
    const auto water = out.addLayer("SUWH", {0, 0, 255, false});
    (void)out.addLayer("Zbędna", {1, 2, 3, false});
    model::Entity circle;
    circle.geometry = geo::Circle{{}, 1.0};
    circle.layerId = model::LayerId{1};
    const auto hydrant = model::makeBlock("SUWH hydrant", {}, {circle});
    out.addEntity(model::Insert{hydrant, {30.0, 40.0}, 2.0, 2.0, {}}, water);
    model::Entity inner;
    inner.geometry = model::Insert{hydrant, {}, 1.0, 1.0, {}};
    inner.layerId = water;
    REQUIRE(out.defineBlock(model::makeBlock("Ramka", {}, {inner})));
    REQUIRE(out.defineBlock(model::makeBlock("Inny", {}, {circle})));
    out.addEntity(geo::Circle{{}, 100.0});
    return out;
}

package::Package sample(std::vector<std::string> blocks = {"SUWH hydrant", "Ramka"}) {
    package::Package out;
    out.id = "znaki-proba";
    out.name = "Znaki – próba";
    out.version = "0.1.0";
    out.author = "Ktoś";
    out.licence = "CC0-1.0";
    out.description = "Opis\nw dwóch wierszach";
    out.mapSigns = package::MapSigns{};
    out.drawing = package::drawingOfBlocks(drawing(), blocks);
    out.scripts = {{"rząd_1.py", "print('żółw')\n"}};
    return out;
}

/// The file with one value changed.
std::string with(const char* key, const QJsonValue& value) {
    const auto json = package::serialize(sample());
    auto root = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    root.insert(QString::fromLatin1(key), value);
    return QJsonDocument{root}.toJson().toStdString();
}

QJsonArray scriptNamed(const QString& name) {
    return {QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("text"), QString{}}}};
}

} // namespace

TEST_CASE("Package drawing has the chosen blocks on their layers and nothing else", "[package]") {
    const std::array<std::string, 3> chosen{"SUWH hydrant", "Ramka", "Nie ma"};
    const auto out = package::drawingOfBlocks(drawing(), chosen);
    REQUIRE(out.entityCount() == 2);
    CHECK(out.blocks().size() == 2);
    CHECK_FALSE(out.findBlock("Inny"));
    REQUIRE(out.findLayerByName("SUWH") != nullptr);
    CHECK(out.findLayerByName("Zbędna") == nullptr);
    CHECK(out.entities()[0].layerId == out.findLayerByName("SUWH")->id);
    CHECK(out.entities()[1].layerId == model::LayerId{1}); // never inserted
    const auto& first = std::get<model::Insert>(out.entities()[0].geometry);
    CHECK(geo::isClose(first.scaleX, 1.0));
    CHECK(first.position.distanceTo({}) < 1e-12);
}

TEST_CASE("Package survives writing and reading", "[package]") {
    const auto written = sample();
    const auto read = package::deserialize(package::serialize(written));
    REQUIRE(read);
    CHECK(read->id == written.id);
    CHECK(read->name == written.name);
    CHECK(read->version == written.version);
    CHECK(read->author == written.author);
    CHECK(read->licence == written.licence);
    CHECK(read->description == written.description);
    CHECK(read->mapSigns == written.mapSigns);
    CHECK(read->scripts == written.scripts);
    CHECK(package::symbolsOf(*read).size() == 2);
    CHECK(read->drawing.blocks().size() == 2);
}

TEST_CASE("Damaged and hostile packages are refused", "[package]") {
    CHECK_FALSE(package::deserialize(""));
    CHECK_FALSE(package::deserialize("{}"));
    CHECK_FALSE(package::deserialize("[1, 2"));
    CHECK(package::deserialize(with("version", 1)));
    CHECK_FALSE(package::deserialize(with("version", 2)));
    CHECK_FALSE(package::deserialize(with("version", 0)));
    CHECK_FALSE(package::deserialize(with("name", " ")));
    CHECK_FALSE(package::deserialize(with("packageVersion", "nowa")));
    CHECK_FALSE(package::deserialize(with("drawing", 7)));
    CHECK_FALSE(package::deserialize(with("mapSigns", QJsonObject{{QStringLiteral("scale"), 0}})));
    CHECK_FALSE(package::deserialize(with("description", QString{10'000, u'x'})));

    const auto id = GENERATE("", "../znaki", "a/b", "a\\b", "Znaki", "con", "lpt1", "-a", "a.b");
    CAPTURE(id);
    CHECK_FALSE(package::deserialize(with("id", QString::fromLatin1(id))));

    const auto script = GENERATE("", ".py", "a.exe", "../a.py", "a/b.py", "a\\b.py", "c:a.py", "nul.py", "a.b.py");
    CAPTURE(script);
    CHECK_FALSE(package::deserialize(with("scripts", scriptNamed(QString::fromLatin1(script)))));
}

TEST_CASE("Package id is made from the name", "[package]") {
    CHECK(package::idFromName("Znaki BDOT500 – próba (ŁĄKI)") == "znaki-bdot500-proba-laki");
    CHECK(package::idFromName(" --- ").empty());
    CHECK(package::isValidId(package::idFromName("CON")));
    CHECK(package::isValidId(package::idFromName(std::string(200, 'x') + " y")));
}

TEST_CASE("Map signs are scaled to the map, other blocks to the units", "[package]") {
    auto signs = sample();
    const model::DrawingUnits millimetres{};
    // 2 mm on a 1:500 map is a metre in the terrain.
    CHECK(geo::isClose(2.0 * package::symbolScale(signs, millimetres, {.mapScale = 500}), 1.0));
    CHECK(geo::isClose(2.0 * package::symbolScale(signs, millimetres, {.mapScale = 1000}), 1.5));
    CHECK(geo::isClose(package::symbolScale(signs, millimetres, {.mapScale = 500, .unitMillimetres = 1.0}), 500.0));
    CHECK(geo::isClose(package::symbolScale(signs, millimetres, {.mapScale = 500, .onSheet = true}), 1.0));
    CHECK(geo::isClose(package::symbolScale(signs, millimetres, {.mapScale = 2000, .onSheet = true}), 0.75));

    signs.mapSigns.reset();
    CHECK(geo::isClose(package::symbolScale(signs, millimetres, {.mapScale = 500}), 1.0));
    model::DrawingUnits metres;
    metres.insertUnit = 6;
    CHECK(geo::isClose(package::symbolScale(signs, metres, {}), 0.001));
}

TEST_CASE("Library installs, replaces and removes packages", "[package]") {
    const QTemporaryDir dir;
    const auto folder = std::filesystem::path{dir.path().toStdU16String()} / "packages";
    package::PackageLibrary library{folder};
    CHECK(library.load().empty()); // no folder yet
    REQUIRE(library.install(sample()));
    REQUIRE(library.scriptFiles("znaki-proba").size() == 1);
    CHECK(std::filesystem::exists(library.scriptFiles("znaki-proba").front()));

    auto newer = sample({"SUWH hydrant"});
    newer.version = "0.2.0";
    newer.scripts.clear();
    const auto old = library.find("znaki-proba");
    REQUIRE(library.install(newer));
    CHECK(old->version == "0.1.0"); // still whole for who holds it
    CHECK_FALSE(std::filesystem::exists(folder / "znaki-proba.scripts"));

    QFile broken{QString::fromStdU16String((folder / "zepsuta.pongopack").u16string())};
    REQUIRE(broken.open(QIODevice::WriteOnly));
    broken.write("{");
    broken.close();
    package::PackageLibrary again{folder};
    CHECK(again.load().size() == 1);
    REQUIRE(again.packages().size() == 1);
    CHECK(again.packages().front()->version == "0.2.0");

    REQUIRE(again.remove("znaki-proba"));
    CHECK(again.packages().empty());
    CHECK_FALSE(std::filesystem::exists(folder / "znaki-proba.pongopack"));
    CHECK_FALSE(again.remove("znaki-proba"));
}
