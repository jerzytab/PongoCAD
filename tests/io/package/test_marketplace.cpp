// The index of the Marketplace and the check of what was downloaded.

#include <pongocad/io/package/Marketplace.hpp>

#include <pongocad/core/model/Block.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace pongocad;
namespace geo = core::geometry;
namespace model = core::model;
namespace package = io::package;

namespace {

package::Package sample() {
    package::Package out;
    out.id = "znaki";
    out.name = "Znaki";
    out.version = "0.2.0";
    out.author = "Ktoś";
    model::Entity circle;
    circle.geometry = geo::Circle{{}, 1.0};
    out.drawing.addEntity(model::Insert{model::makeBlock("SUWH hydrant", {}, {circle}), {}, 1.0, 1.0, {}});
    return out;
}

std::string sumOf(const std::string& file) {
    return QCryptographicHash::hash(QByteArray::fromStdString(file), QCryptographicHash::Sha256).toHex().toStdString();
}

QJsonObject entryObject() {
    const auto file = package::serialize(sample());
    return {
        {"id", "znaki"}, {"name", "Znaki"}, {"version", "0.2.0"}, {"author", "Ktoś"}, {"licence", "CC0-1.0"},
        {"description", "Opis"}, {"symbols", QJsonArray{"SUWH hydrant"}}, {"scripts", QJsonArray{}},
        {"size", static_cast<qint64>(file.size())}, {"sha256", QString::fromStdString(sumOf(file))},
    };
}

std::string indexOf(const QJsonArray& packages, int version = 1, const char* format = "pongocad-marketplace") {
    return QJsonDocument{QJsonObject{{"format", format}, {"version", version}, {"packages", packages}}}.toJson().toStdString();
}

package::MarketEntry entry() {
    const auto index = package::readMarketIndex(indexOf({entryObject()}));
    REQUIRE(index);
    REQUIRE(index->packages.size() == 1);
    return index->packages.front();
}

} // namespace

TEST_CASE("Marketplace index is read", "[package][marketplace]") {
    const auto read = entry();
    CHECK(read.name == "Znaki");
    CHECK(read.author == "Ktoś");
    CHECK(read.symbols == std::vector<std::string>{"SUWH hydrant"});
    CHECK(read.scripts.empty());
    CHECK(package::marketPathOf(read) == "packages/znaki.pongopack");
}

TEST_CASE("Broken entries of the index are left out, the rest stays", "[package][marketplace]") {
    const auto [key, value] = GENERATE(table<const char*, QJsonValue>({
        {"id", "../zle"}, {"id", "znaki"}, {"name", ""}, {"version", "nowa"}, {"sha256", "abc"}, {"size", 0}, {"size", 1e12},
        {"symbols", QJsonArray{1}}, {"description", QString(5000, u'x')},
    }));
    CAPTURE(key);
    auto broken = entryObject();
    broken["id"] = "inne";
    broken[key] = value;
    const auto index = package::readMarketIndex(indexOf({entryObject(), broken}));
    REQUIRE(index);
    CHECK(index->packages.size() == 1);
    CHECK(index->skipped == 1);
}

TEST_CASE("What is not an index is refused", "[package][marketplace]") {
    CHECK_FALSE(package::readMarketIndex("<html>"));
    CHECK_FALSE(package::readMarketIndex(indexOf({}, 1, "pongocad-package")));
    CHECK_FALSE(package::readMarketIndex(indexOf({}, 0)));
    const auto newer = package::readMarketIndex(indexOf({}, 2));
    REQUIRE_FALSE(newer);
    CHECK(newer.error().message.contains("nowszej"));
    CHECK(package::readMarketIndex(indexOf({}))); // nothing there yet
}

TEST_CASE("Downloaded file has to be the one from the index", "[package][marketplace]") {
    const auto file = package::serialize(sample());
    const auto read = package::readMarketPackage(entry(), file);
    REQUIRE(read);
    CHECK(read->id == "znaki");

    auto changed = file;
    changed[changed.find("Znaki")] = 'z';
    CHECK_FALSE(package::readMarketPackage(entry(), changed));
    CHECK_FALSE(package::readMarketPackage(entry(), file + " "));

    auto lying = entry(); // the right sum of a file with something else in it
    lying.version = "0.3.0";
    CHECK_FALSE(package::readMarketPackage(lying, file));
    lying = entry();
    lying.id = "inne";
    CHECK_FALSE(package::readMarketPackage(lying, file));
}

TEST_CASE("Versions are compared by numbers", "[package][marketplace]") {
    CHECK(package::compareVersions("0.9", "0.10") < 0);
    CHECK(package::compareVersions("1.0", "1.0.0") == 0);
    CHECK(package::compareVersions("2", "1.9.9.9") > 0);
}

TEST_CASE("Package is outdated only against a later version of the same author", "[package][marketplace]") {
    using enum package::MarketState;
    CHECK(package::marketStateOf(entry(), nullptr) == NotInstalled);
    auto installed = sample();
    CHECK(package::marketStateOf(entry(), &installed) == Installed);
    installed.version = "0.3.0";
    CHECK(package::marketStateOf(entry(), &installed) == Installed);
    installed.version = "0.1.0";
    CHECK(package::marketStateOf(entry(), &installed) == Outdated);
    installed.author = "Ktoś inny";
    CHECK(package::marketStateOf(entry(), &installed) == OtherAuthor);
}
