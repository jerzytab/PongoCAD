#include "../document_compare.hpp"

#include <opencad2d/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>

namespace {

namespace native = opencad2d::io::native;
using opencad2d::test::makeSampleDrawing;
using opencad2d::test::requireSameDrawing;

// Every value must survive exactly: the native format is lossless.
constexpr double kExact = 0.0;

std::filesystem::path tempPath(const std::string& name) {
    return std::filesystem::temp_directory_path() / ("microcad_test_" + name);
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

TEST_CASE("Native format: new entities after loading get fresh ids", "[io][native]") {
    const auto original = makeSampleDrawing();
    auto loaded = native::deserialize(native::serialize(original));
    REQUIRE(loaded.has_value());

    const auto newId = loaded->addEntity(opencad2d::test::LineSegment{});

    CHECK(newId.value > original.entities().back().id.value);
}

TEST_CASE("Native format: an empty drawing round-trips", "[io][native]") {
    const opencad2d::core::model::Document empty;

    const auto loaded = native::deserialize(native::serialize(empty));

    REQUIRE(loaded.has_value());
    requireSameDrawing(empty, *loaded, true, kExact);
}

TEST_CASE("Native format names its format and schema version", "[io][native]") {
    const auto json = native::serialize(makeSampleDrawing());

    CHECK(json.find(R"("format": "microcad-drawing")") != std::string::npos);
    CHECK(json.find(R"("schema_version": 2)") != std::string::npos);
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
            replaceFirst(valid, R"("schema_version": 2)", R"("schema_version": 99)")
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
    const auto path = tempPath("roundtrip.mcad");
    const auto original = makeSampleDrawing();

    REQUIRE(native::saveFile(original, path).has_value());
    const auto loaded = native::loadFile(path);

    REQUIRE(loaded.has_value());
    requireSameDrawing(original, *loaded, true, kExact);
    std::filesystem::remove(path);
}

TEST_CASE("Saving replaces an existing file", "[io][native]") {
    const auto path = tempPath("replace.mcad");
    {
        std::ofstream old{path};
        old << "old content";
    }

    REQUIRE(native::saveFile(makeSampleDrawing(), path).has_value());

    CHECK(native::loadFile(path).has_value());
    std::filesystem::remove(path);
}

TEST_CASE("Loading a missing file reports an error", "[io][native]") {
    const auto result = native::loadFile(tempPath("does_not_exist.mcad"));

    REQUIRE_FALSE(result.has_value());
    CHECK_FALSE(result.error().message.empty());
}
