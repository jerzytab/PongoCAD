#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/lisp/Drawing.hpp>

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace pongocad::core::commands {
class Command;
class UndoStack;
}

namespace pongocad::ui {

class CanvasWidget;
class SpokenCommands;

/// The drawing for (entget), (ssget) and their companions.
class LispDrawing final : public lisp::Drawing {
public:
    LispDrawing(CanvasWidget& canvas, core::model::Document& document, core::commands::UndoStack& undo, SpokenCommands& spoken) noexcept
        : canvas_{canvas}, document_{document}, undo_{undo}, spoken_{spoken} {}

    [[nodiscard]] std::optional<lisp::Record> record(const lisp::ObjectName& object) override;
    [[nodiscard]] std::optional<lisp::ObjectName> next(const std::optional<lisp::ObjectName>& object) override;
    [[nodiscard]] std::optional<lisp::ObjectName> withHandle(const std::string& handle) override;
    [[nodiscard]] std::expected<bool, std::string> change(const lisp::Record& record) override;
    [[nodiscard]] std::expected<Made, std::string> make(const lisp::Record& record) override;
    bool eraseOrRestore(const lisp::ObjectName& object) override;
    [[nodiscard]] std::vector<lisp::ObjectName> select(const lisp::Selecting& what) override;
    void setSelected(const std::vector<lisp::ObjectName>& objects) override;
    [[nodiscard]] std::optional<lisp::PointedPart> partAt(const lisp::ObjectName& insert, const lisp::Point& at) override;
    [[nodiscard]] lisp::CurveAnswer curve(const lisp::CurveQuestion& question) override;
    [[nodiscard]] std::optional<std::array<lisp::Point, 2>> textBox(const lisp::Record& record) override;
    [[nodiscard]] std::vector<std::string> namesIn(lisp::Table table) override;
    [[nodiscard]] std::optional<lisp::Record> entry(lisp::Table table, const std::string& name) override;
    [[nodiscard]] std::optional<lisp::ObjectName> entryObject(lisp::Table table, const std::string& name) override;

    /// Another drawing comes: nothing remembered is good for it.
    void forget();
    /// A program has ended; what it began to make and did not end is gone.
    void dropUnfinished();

private:
    void execute(std::unique_ptr<core::commands::Command> command);
    [[nodiscard]] core::model::BlockPtr blockOf(const lisp::ObjectName& object) const;
    [[nodiscard]] std::uint32_t placeOf(const std::string& block);
    [[nodiscard]] bool isLocked(const core::model::Entity& entity) const;
    [[nodiscard]] std::expected<bool, std::string> changeLayer(const lisp::ObjectName& name, const lisp::Record& record);
    [[nodiscard]] std::expected<bool, std::string> changeAttribute(const lisp::ObjectName& name, const lisp::Record& record);
    [[nodiscard]] std::expected<Made, std::string> makeLayer(const lisp::Record& record);
    [[nodiscard]] std::expected<Made, std::string> makePart(const std::string& kind, const lisp::Record& record);
    [[nodiscard]] Made place(core::model::Entity entity);
    [[nodiscard]] std::vector<core::model::EntityId> found(const lisp::Selecting& what) const;

    CanvasWidget& canvas_;
    core::model::Document& document_;
    core::commands::UndoStack& undo_;
    SpokenCommands& spoken_;

    std::map<std::uint64_t, core::model::Entity> erased_{};
    std::vector<std::string> blocks_{}; ///< by the places in names of their objects, which have to stay
    std::optional<core::model::Entity> open_{}; ///< a polyline or an insert before SEQEND
    struct OpenBlock {
        std::string name{};
        core::geometry::Vec2 base{};
        std::vector<core::model::Entity> entities{};
    };
    std::optional<OpenBlock> openBlock_{};
};

} // namespace pongocad::ui
