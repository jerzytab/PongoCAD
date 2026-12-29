// COMPARE with a drawing that has been through a file.

#include "document_compare.hpp"

#include <pongocad/core/commands/Compare.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>
#include <vector>

using namespace pongocad;

TEST_CASE("A drawing does not differ from its own files", "[io][compare]") {
    const auto drawing = test::makeSampleDrawing();
    const auto path = std::filesystem::temp_directory_path() / "pongocad_compared";
    const auto check = [&](const core::model::Document& read) {
        const auto comparison = core::commands::compareDrawings(drawing, read);
        for (const auto& change : comparison.changes) {
            const auto* entity = change.here.value != 0 ? drawing.findEntity(change.here) : comparison.other->findEntity(change.there);
            UNSCOPED_INFO(
                "kind " << static_cast<int>(change.kind) << " object " << entity->geometry.index() << " here " << change.here.value << " shape "
                        << change.shape << " moved " << change.moved.value_or(0.0) << " layer " << change.layer << " look " << change.look
            );
        }
        CHECK(comparison.changes.empty());
        CHECK(comparison.layers.empty());
        CHECK(comparison.blocks == std::vector<std::string>{});
        CHECK(comparison.sheets.empty());
    };
    SECTION("native") {
        REQUIRE(io::native::saveFile(drawing, path));
        const auto read = io::native::loadFile(path);
        REQUIRE(read);
        check(*read);
    }
    SECTION("DXF") {
        REQUIRE(io::dxf::makeDxfWriter()->writeFile(drawing, path));
        const auto read = io::dxf::makeDxfReader()->readFile(path);
        REQUIRE(read);
        check(read->document);
    }
    std::filesystem::remove(path);
}
