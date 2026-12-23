#pragma once

// A ToolHost over a real document and undo stack, for tool tests.

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/tools/Tool.hpp>

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace microcad::test {

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
using namespace microcad::tools;

class FakeHost : public ToolHost {
public:
    model::Document doc;
    microcad::core::commands::UndoStack undo;
    std::vector<model::EntityId> selected;
    std::vector<std::string> prompts;
    ToolSettings toolSettings;
    geo::Angle level{};
    [[nodiscard]] geo::Angle levelDirection() const override { return level; }

    [[nodiscard]] const model::Document& document() const override { return doc; }
    [[nodiscard]] std::span<const model::EntityId> selection() const override { return selected; }
    void execute(std::unique_ptr<microcad::core::commands::Command> command) override {
        undo.executeAndPush(std::move(command), doc);
    }
    void undoLast() override { undo.undo(doc); }
    void show(std::string_view line) override { prompts.emplace_back(line); }
    [[nodiscard]] std::optional<model::EntityId> pickEntity(const geo::Vec2& world) const override {
        auto hits = doc.queryEntities(geo::BoundingBox{world - geo::Vec2{1.0, 1.0}, world + geo::Vec2{1.0, 1.0}});
        std::erase_if(hits, [&](const auto* e) {
            return std::holds_alternative<geo::ConstructionLine>(e->geometry) && e->distanceToPoint(world) > 1.0;
        });
        if (hits.empty()) {
            return std::nullopt;
        }
        return hits.back()->id;
    }
    void clearSelection() override { selected.clear(); }
    std::vector<geo::Text> opened; ///< texts to be typed in the editor
    void editText(const geo::Text& text) override { opened.push_back(text); }
    [[nodiscard]] ToolSettings& settings() override { return toolSettings; }
    bool copyToClipboard(const model::Document& objects, const geo::Vec2& base) override {
        toolSettings.pasted = std::make_shared<const model::Document>(objects);
        toolSettings.pastedBase = base;
        return true;
    }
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

} // namespace microcad::test
