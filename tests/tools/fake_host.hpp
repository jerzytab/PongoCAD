#pragma once

// A ToolHost over a real document and undo stack, for tool tests.

#include <opencad2d/core/commands/Command.hpp>
#include <opencad2d/core/geometry/Primitives.hpp>
#include <opencad2d/core/model/Document.hpp>
#include <opencad2d/tools/Tool.hpp>

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace opencad2d::test {

namespace geo = opencad2d::core::geometry;
namespace model = opencad2d::core::model;
using namespace opencad2d::tools;

class FakeHost final : public ToolHost {
public:
    model::Document doc;
    opencad2d::core::commands::UndoStack undo;
    std::vector<model::EntityId> selected;
    std::vector<std::string> prompts;
    ToolSettings toolSettings;

    [[nodiscard]] const model::Document& document() const override { return doc; }
    [[nodiscard]] std::span<const model::EntityId> selection() const override { return selected; }
    void execute(std::unique_ptr<opencad2d::core::commands::Command> command) override {
        undo.executeAndPush(std::move(command), doc);
    }
    void prompt(std::string_view message) override { prompts.emplace_back(message); }
    [[nodiscard]] std::optional<model::EntityId> pickEntity(const geo::Vec2& world) const override {
        const auto hits = doc.queryEntities(geo::BoundingBox{world - geo::Vec2{1.0, 1.0}, world + geo::Vec2{1.0, 1.0}});
        if (hits.empty()) {
            return std::nullopt;
        }
        return hits.back()->id;
    }
    void clearSelection() override { selected.clear(); }
    [[nodiscard]] ToolSettings& settings() override { return toolSettings; }
};

inline std::unique_ptr<Tool> started(ToolKind kind, FakeHost& host) {
    auto tool = makeTool(kind);
    REQUIRE(tool);
    REQUIRE(tool->kind() == kind);
    tool->start(host);
    return tool;
}

template <typename T>
const T& geometryOf(const model::Entity& entity) {
    REQUIRE(std::holds_alternative<T>(entity.geometry));
    return std::get<T>(entity.geometry);
}

} // namespace opencad2d::test
