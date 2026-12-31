#pragma once

#include <pongocad/core/model/BlockTies.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Entity.hpp>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pongocad::core::commands {

class Command {
public:
    virtual ~Command() = default;

    [[nodiscard]] virtual std::string_view description() const noexcept = 0;
    virtual void execute(model::Document& document) = 0;
    virtual void undo(model::Document& document) = 0;

    /// The objects it has cut or lengthened, once executed: constraints give way to that.
    [[nodiscard]] virtual std::vector<model::Reshaped> reshaped() const { return {}; }
};

class AddEntityCommand final : public Command {
public:
    explicit AddEntityCommand(
        model::EntityGeometry geometry,
        std::string cmdDescription = "Add object",
        std::optional<model::SpaceId> space = std::nullopt ///< the current one
    );

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

    [[nodiscard]] model::EntityId createdEntityId() const noexcept {
        return savedEntity_.has_value() ? savedEntity_->id : model::EntityId{};
    }

private:
    model::EntityGeometry initialGeometry_;
    std::string description_;
    std::optional<model::SpaceId> space_;
    std::optional<model::Entity> savedEntity_{};
};

class RemoveEntitiesCommand final : public Command {
public:
    explicit RemoveEntitiesCommand(
        std::vector<model::EntityId> entityIds,
        std::string cmdDescription = "Erase objects"
    );

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::vector<model::EntityId> targetIds_;
    std::string description_;
    std::vector<model::Entity> removedEntities_{};
};

class AddEntitiesCommand final : public Command {
public:
    struct NewEntitySpec {
        model::EntityGeometry geometry;
        std::optional<model::LayerId> layerId{std::nullopt};
        std::optional<model::ColorRgb> color{std::nullopt};
        std::optional<model::LinetypeId> linetype{std::nullopt};
        std::optional<model::Lineweight> lineweight{std::nullopt};
        double linetypeScale{1.0};
        std::shared_ptr<const model::Links> links{}; ///< not null: a copy that follows the other copies
        /// Takes the place of this replaced object, so that what follows it
        /// goes on doing so (ReplaceEntitiesCommand only).
        std::optional<model::EntityId> keeps{};
        bool ordered{false}; ///< see model::Entity
        /// Of an object that takes the place of another, or when no single look
        /// is shown; otherwise new objects belong to the look shown.
        std::optional<std::uint32_t> hiddenIn{};
        /// What it is a copy of: fields and constraints of what is copied together are about the copies.
        std::optional<model::EntityId> source{};
        std::shared_ptr<const model::Hyperlink> hyperlink{};
        model::ObjectDataPtr data{};

        /// New geometry that looks like an existing object: same layer,
        /// colour and line style.
        [[nodiscard]] static NewEntitySpec like(const model::Entity& style, model::EntityGeometry geometry) {
            return NewEntitySpec{
                std::move(geometry), style.layerId, style.color, style.linetype, style.lineweight, style.linetypeScale,
                style.links, std::nullopt, style.ordered, style.hiddenIn, style.id, style.hyperlink, style.data
            };
        }
    };

    explicit AddEntitiesCommand(
        std::vector<NewEntitySpec> specs,
        std::string cmdDescription = "Add objects"
    );
    /// Objects made before in a copy of the drawing: they keep their ids.
    explicit AddEntitiesCommand(
        std::vector<model::Entity> made,
        std::string cmdDescription = "Add objects"
    )
        : description_{std::move(cmdDescription)}
        , savedEntities_{std::move(made)} {}

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

    [[nodiscard]] const std::vector<model::Entity>& createdEntities() const noexcept {
        return savedEntities_;
    }

private:
    std::vector<NewEntitySpec> specs_;
    std::string description_;
    std::vector<model::Entity> savedEntities_{};
    std::optional<model::BlockBehavior> otherTies_{}; ///< before or after, when copies have been tied
};

class ModifyEntitiesCommand final : public Command {
public:
    ModifyEntitiesCommand(
        std::vector<model::Entity> beforeEntities,
        std::vector<model::Entity> afterEntities,
        std::string cmdDescription = "Modify objects"
    );

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::vector<model::Entity> beforeEntities_;
    std::vector<model::Entity> afterEntities_;
    std::string description_;
};

/// Puts the objects given by model::followers() into the drawing, with the new
/// blocks of slopes.
class FollowCommand final : public Command {
public:
    FollowCommand(const model::Document& document, std::vector<model::Entity> after);

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::vector<model::Entity> before_{};
    std::vector<model::Entity> after_;
    std::vector<model::BlockPtr> blocksBefore_{}; ///< empty when the blocks stay
};

class ReplaceEntitiesCommand final : public Command {
public:
    ReplaceEntitiesCommand(
        std::vector<model::EntityId> toRemoveIds,
        std::vector<AddEntitiesCommand::NewEntitySpec> toAddSpecs,
        std::string cmdDescription = "Explode objects"
    );

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

    [[nodiscard]] std::vector<model::Reshaped> reshaped() const override;

private:
    std::vector<model::EntityId> toRemoveIds_;
    std::vector<AddEntitiesCommand::NewEntitySpec> toAddSpecs_;
    std::string description_;
    std::vector<model::Entity> removedEntities_{};
    std::vector<model::Entity> addedEntities_{};
};

/// Replaces the whole layer table (and the active layer) in one undoable step.
/// Used by the Layer Properties Manager (LAYER).
class SetLayersCommand final : public Command {
public:
    SetLayersCommand(
        std::vector<model::Layer> beforeLayers,
        model::LayerId beforeActive,
        std::vector<model::Layer> afterLayers,
        model::LayerId afterActive,
        std::string cmdDescription = "Layer properties"
    );

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::vector<model::Layer> beforeLayers_;
    model::LayerId beforeActive_;
    std::vector<model::Layer> afterLayers_;
    model::LayerId afterActive_;
    std::string description_;
};

/// Sets the layer used for newly drawn entities (CLAYER).
class SetActiveLayerCommand final : public Command {
public:
    explicit SetActiveLayerCommand(model::LayerId layerId, std::string cmdDescription = "Current layer");

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::LayerId newLayer_;
    model::LayerId previousLayer_{};
    std::string description_;
};

/// Sets the colour used for newly drawn entities (CECOLOR).
class SetActiveColorCommand final : public Command {
public:
    explicit SetActiveColorCommand(model::ColorRgb color, std::string cmdDescription = "Current color");

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::ColorRgb newColor_;
    model::ColorRgb previousColor_{};
    std::string description_;
};

/// Adds a linetype, or changes the one with this name. Undo leaves a new one
/// in the table (see Document::linetypes), but brings back a changed one.
class DefineLinetypeCommand final : public Command {
public:
    explicit DefineLinetypeCommand(model::Linetype linetype);

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::Linetype linetype_; ///< its id does not matter
    std::optional<model::Linetype> before_{};
};

/// Leaves out linetypes that nothing uses. The others keep their ids.
class SetLinetypesCommand final : public Command {
public:
    explicit SetLinetypesCommand(std::vector<model::Linetype> linetypes, std::string cmdDescription = "PURGE");

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::vector<model::Linetype> newLinetypes_;
    std::vector<model::Linetype> previousLinetypes_{};
    std::string description_;
};

/// Sets the linetype, lineweight (CELTYPE, CELWEIGHT) and pattern scale (LTSCALE).
class SetLineSettingsCommand final : public Command {
public:
    explicit SetLineSettingsCommand(model::LineSettings settings, std::string cmdDescription = "Linetype");

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::LineSettings newSettings_;
    model::LineSettings previousSettings_{};
    std::string description_;
};

/// IMAGEFRAME, XCLIPFRAME, IMAGEQUALITY
class SetImageSettingsCommand final : public Command {
public:
    explicit SetImageSettingsCommand(const model::ImageSettings& settings) noexcept;

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::ImageSettings newSettings_;
    model::ImageSettings previousSettings_{};
};

/// PTYPE: how the points of the drawing look.
class SetPointStyleCommand final : public Command {
public:
    explicit SetPointStyleCommand(const model::PointStyle& style) noexcept;

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::PointStyle newStyle_;
    model::PointStyle previousStyle_{};
};

/// SCALELISTEDIT: replaces the scales offered in lists.
class SetScalesCommand final : public Command {
public:
    explicit SetScalesCommand(std::vector<double> scales) noexcept;

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::vector<double> newScales_;
    std::vector<double> previousScales_{};
};

/// How the drawing shows and reads numbers (UNITS).
class SetUnitsCommand final : public Command {
public:
    explicit SetUnitsCommand(const model::DrawingUnits& units) noexcept;

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::DrawingUnits newUnits_;
    model::DrawingUnits previousUnits_{};
};

/// CANNOSCALE and its companions: annotative objects take the sizes for the scale.
class SetAnnotationCommand final : public Command {
public:
    explicit SetAnnotationCommand(const model::AnnotationSettings& settings) noexcept;

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::AnnotationSettings new_;
    model::AnnotationSettings previous_{};
    std::vector<model::Entity> before_{};
};

/// DWGPROPS: replaces the description and the colours of the drawing.
class SetProjectCommand final : public Command {
public:
    explicit SetProjectCommand(model::ProjectSettings project) noexcept;

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::ProjectSettings newProject_;
    model::ProjectSettings previousProject_{};
};

/// UCS: another coordinate system of the model.
class SetUcsCommand final : public Command {
public:
    explicit SetUcsCommand(model::UcsState state) noexcept;

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::UcsState newState_;
    model::UcsState previousState_{};
};

/// VIEW: replaces the saved views.
class SetViewsCommand final : public Command {
public:
    explicit SetViewsCommand(std::vector<model::NamedView> views) noexcept;

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::vector<model::NamedView> newViews_;
    std::vector<model::NamedView> previousViews_{};
};

/// VPORTS: replaces the saved arrangements of parts of the screen.
class SetNamedScreenPartsCommand final : public Command {
public:
    explicit SetNamedScreenPartsCommand(std::vector<model::NamedScreenParts> named) noexcept;

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::vector<model::NamedScreenParts> new_;
    std::vector<model::NamedScreenParts> previous_{};
};

/// LAYERSTATE: replaces the saved states of layers.
class SetLayerStatesCommand final : public Command {
public:
    explicit SetLayerStatesCommand(std::vector<model::LayerState> states) noexcept;

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::vector<model::LayerState> newStates_;
    std::vector<model::LayerState> previousStates_{};
};

/// DRAWORDER: gives objects the places found by model::placesAfterMove().
class SetDrawOrderCommand final : public Command {
public:
    explicit SetDrawOrderCommand(std::vector<model::DrawPlace> places) noexcept;

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::vector<model::DrawPlace> newPlaces_;
    std::vector<model::DrawPlace> previousPlaces_{};
};

/// Changes the dimension style table or the current style; the dimensions of
/// a changed style follow it.
class SetDimensionStylesCommand final : public Command {
public:
    explicit SetDimensionStylesCommand(
        model::DimensionStyles styles, std::string cmdDescription = "DIMSTYLE", model::StyleRenames renames = {}
    );

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::DimensionStyles newStyles_;
    model::DimensionStyles previousStyles_{};
    model::StyleRenames renames_;
    std::string description_;
};

/// Changes the text style table or the current style; the texts and
/// dimensions of a changed style follow it.
class SetTextStylesCommand final : public Command {
public:
    explicit SetTextStylesCommand(
        model::TextStyles styles, std::string cmdDescription = "STYLE", model::StyleRenames renames = {}
    );

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::TextStyles newStyles_;
    model::TextStyles previousStyles_{};
    model::StyleRenames renames_;
    std::string description_;
};

class SetLeaderStylesCommand final : public Command {
public:
    explicit SetLeaderStylesCommand(
        model::LeaderStyles styles, std::string cmdDescription = "MLEADERSTYLE", model::StyleRenames renames = {}
    );

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::LeaderStyles newStyles_;
    model::LeaderStyles previousStyles_{};
    model::StyleRenames renames_;
    std::string description_;
};

class SetMultilineStylesCommand final : public Command {
public:
    explicit SetMultilineStylesCommand(
        model::MultilineStyles styles, std::string cmdDescription = "MLSTYLE", model::StyleRenames renames = {}
    );

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::MultilineStyles newStyles_;
    model::MultilineStyles previousStyles_{};
    model::StyleRenames renames_;
    std::string description_;
};

class SetTableStylesCommand final : public Command {
public:
    explicit SetTableStylesCommand(
        model::TableStyles styles, std::string cmdDescription = "TABLESTYLE", model::StyleRenames renames = {}
    );

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::TableStyles newStyles_;
    model::TableStyles previousStyles_{};
    model::StyleRenames renames_;
    std::string description_;
};

/// BLOCK: adds a block definition or replaces the one with that name.
/// Inserts with sizes of their own. Another definition of the block may not
/// allow them, so commands that change blocks keep these to undo.
[[nodiscard]] std::vector<model::Entity> stretchedInserts(const model::Document& document);

class DefineBlockCommand final : public Command {
public:
    explicit DefineBlockCommand(model::BlockPtr block, std::string cmdDescription = "BLOCK");

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    model::BlockPtr block_;
    std::vector<model::BlockPtr> previousBlocks_{};
    std::vector<model::Entity> inserts_{};
    std::string description_;
};

/// Adds, changes, renames or removes layouts. The objects on a removed one
/// need a command of their own (removeLayout).
class SetLayoutsCommand final : public Command {
public:
    explicit SetLayoutsCommand(std::vector<model::Layout> layouts, std::string cmdDescription = "LAYOUT");

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::vector<model::Layout> newLayouts_;
    std::vector<model::Layout> previousLayouts_{};
    std::string description_;
};

/// Runs several commands as one undo step; undo goes in reverse order.
class CompositeCommand final : public Command {
public:
    explicit CompositeCommand(std::string cmdDescription);

    void add(std::unique_ptr<Command> command);
    [[nodiscard]] bool empty() const noexcept;

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;
    [[nodiscard]] std::vector<model::Reshaped> reshaped() const override;

private:
    std::vector<std::unique_ptr<Command>> commands_;
    std::string description_;
};

/// Puts the objects into a group, out of those they were in; null: into none. nullptr when nothing changes.
[[nodiscard]] std::unique_ptr<Command> setGroup(
    const model::Document& document, std::span<const model::EntityId> ids, std::shared_ptr<const model::ObjectGroup> group
);

struct GroupChange {
    std::shared_ptr<const model::ObjectGroup> from;
    std::shared_ptr<const model::ObjectGroup> to; ///< null: taken apart
};
/// Changes whole groups in one step. nullptr when nothing changes.
[[nodiscard]] std::unique_ptr<Command> changeGroups(const model::Document& document, std::span<const GroupChange> changes);

/// Makes the objects open something; null takes that away. nullptr when nothing changes. Objects on locked layers stay as they are.
[[nodiscard]] std::unique_ptr<Command> setHyperlink(
    const model::Document& document, std::span<const model::EntityId> ids, std::shared_ptr<const model::Hyperlink> hyperlink
);

/// Adds a layout with one sheet view that shows the whole model.
[[nodiscard]] std::unique_ptr<Command> addLayout(const model::Document& document, model::Layout layout);

/// Puts a layout at `position` among the others, 0 for the first; nullptr when
/// it is there already.
[[nodiscard]] std::unique_ptr<Command> moveLayout(const model::Document& document, model::SpaceId layout, std::size_t position);

/// Removes layouts with everything on their sheets, in one step.
[[nodiscard]] std::unique_ptr<Command> removeLayouts(const model::Document& document, std::span<const model::SpaceId> removed);
[[nodiscard]] std::unique_ptr<Command> removeLayout(const model::Document& document, model::SpaceId layout);

/// Dimensions, hatches and tied objects follow what a command changes, as a part of it.
class UndoStack {
public:
    /// Called after every execute, undo and redo, so views can refresh.
    using ChangeListener = std::function<void()>;
    void setChangeListener(ChangeListener listener);

    void executeAndPush(std::unique_ptr<Command> command, model::Document& document);

    [[nodiscard]] bool canUndo() const noexcept;
    [[nodiscard]] bool canRedo() const noexcept;

    [[nodiscard]] std::string_view undoDescription() const noexcept;
    [[nodiscard]] std::string_view redoDescription() const noexcept;

    void undo(model::Document& document);
    void redo(model::Document& document);

    void clear() noexcept;

    /// What is done from now to closeGroup() becomes one step. Undoing in between works step by step.
    void openGroup() noexcept { groupFrom_ = currentIndex_; }
    void closeGroup(std::string description);

    /// How many constraints the last command broke and so removed; 0 once told.
    [[nodiscard]] std::size_t takeLetGo() noexcept { return std::exchange(letGo_, 0); }

private:
    void notifyChanged() const;

    std::vector<std::unique_ptr<Command>> history_;
    std::size_t currentIndex_{0};
    std::size_t letGo_{0};
    std::optional<std::size_t> groupFrom_{};
    ChangeListener changeListener_{};
};

} // namespace pongocad::core::commands
