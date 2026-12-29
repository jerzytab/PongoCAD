#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Document.hpp>

#include <cstddef>
#include <expected>
#include <optional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::core::commands {

class RenameBlockCommand final : public Command {
public:
    RenameBlockCommand(std::string name, std::string newName);

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::string name_;
    std::string newName_;
    bool done_{false};
};

/// Replaces the block table. Blocks still inserted come back by themselves,
/// so only unused ones can be left out.
class SetBlocksCommand final : public Command {
public:
    explicit SetBlocksCommand(std::vector<model::BlockPtr> blocks, std::string cmdDescription = "BLOCKS");

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::vector<model::BlockPtr> newBlocks_;
    std::vector<model::BlockPtr> previousBlocks_{};
    std::vector<model::Entity> inserts_{};
    std::string description_;
};

/// Replaces what is dynamic in the block being edited, or the constraints of a drawing.
class SetBlockBehaviorCommand final : public Command {
public:
    SetBlockBehaviorCommand(model::BlockBehavior behavior, std::string cmdDescription);

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::BlockBehavior other_; ///< not in the drawing now
    std::string description_;
};

/// Both at once: some of the objects and what is dynamic.
[[nodiscard]] std::unique_ptr<Command> changeBlock(
    const model::Document& contents, std::vector<model::Entity> objects, model::BlockBehavior behavior, std::string description
);
/// Puts `behavior` into the drawing or the block being edited with its constraints and
/// measured values holding: missing `values` as they are drawn, those with a
/// formula as it counts them. The objects
/// `steady` stay if they can. The error is a message for the user.
[[nodiscard]] std::expected<std::unique_ptr<Command>, std::string> tieBlock(
    const model::Document& contents, model::BlockBehavior behavior, std::vector<model::BlockValue> values,
    std::vector<model::EntityId> steady, std::string description
);

/// Puts other looks into the block being edited. An object is seen in a new one
/// when it is in the look with the bit `like`; 0: everything is.
[[nodiscard]] std::unique_ptr<Command> changeBlockLooks(const model::Document& contents, model::BlockLooks looks, std::uint32_t like = 0);

/// Shows the objects in the looks with the bits `looks`, or leaves them out;
/// nullptr when nothing changes.
[[nodiscard]] std::unique_ptr<Command> showInLooks(
    const model::Document& contents, std::span<const model::EntityId> ids, std::uint32_t looks, bool shown
);

/// Says in words what the block is for; nullptr when there is none of that name.
[[nodiscard]] std::unique_ptr<Command> describeBlock(const model::Document& document, std::string_view name, std::string words);

struct BlockUse {
    std::size_t inserts{0}; ///< in the drawing, all spaces
    std::size_t inBlocks{0}; ///< other blocks that contain it directly
};
[[nodiscard]] BlockUse blockUse(const model::Document& document, std::string_view name);

/// Blocks no insert of the drawing shows, not even inside another block.
[[nodiscard]] std::vector<std::string> unusedBlocks(const model::Document& document);

/// Those of the named blocks that nothing uses once all of them are gone.
[[nodiscard]] std::vector<std::string> removableBlocks(const model::Document& document, std::vector<std::string> names);

/// Removes removableBlocks(); nullptr when there are none.
[[nodiscard]] std::unique_ptr<Command> removeBlocks(const model::Document& document, std::vector<std::string> names);

/// What BLOCK was asked for.
struct BlockRequest {
    enum class Objects { Keep, Convert, Delete };

    std::string name;
    geometry::Vec2 base{};
    std::vector<model::EntityId> objects; ///< views on sheets are left out
    Objects afterwards{Objects::Convert}; ///< what becomes of them in the drawing
    model::BlockTraits traits{};
};
/// Those of the objects that can be part of a block, in draw order.
[[nodiscard]] std::vector<model::EntityId> blockableObjects(const model::Document& document, std::span<const model::EntityId> ids);
/// Replaces a block of that name in every insert. The error is a message for the user.
[[nodiscard]] std::expected<std::unique_ptr<Command>, std::string> makeBlockCommand(
    const model::Document& document, const BlockRequest& request
);

/// The block editor's drawing: the contents of the block, with its base point
/// at 0,0, and the tables of `drawing`. The block and those that contain it
/// are missing, because it cannot hold itself.
[[nodiscard]] model::Document blockContents(const model::Document& drawing, const model::BlockDefinition& block);

/// Puts what the editor holds back into `drawing` as the block `name`, with
/// the changes of layers, styles and other blocks. Layers deleted in the
/// editor stay: the drawing may use them. Line types are added at once (the
/// table only grows). The error is a message for the user.
[[nodiscard]] std::expected<std::unique_ptr<Command>, std::string> applyBlockContents(
    model::Document& drawing, const model::Document& contents, const std::string& name
);

} // namespace pongocad::core::commands
