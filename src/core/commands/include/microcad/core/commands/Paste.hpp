#pragma once

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Document.hpp>

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace microcad::core::commands {

/// A drawing with copies of the listed objects in its model, and with the
/// layers, line types, styles and blocks they use. Sheet views are left out.
[[nodiscard]] model::Document copyOfObjects(const model::Document& source, std::span<const model::EntityId> ids);

/// The box of all objects of the drawing's model, hidden ones too.
[[nodiscard]] geometry::BoundingBox objectBounds(const model::Document& objects);

/// The objects in another place.
[[nodiscard]] model::Document movedObjects(const model::Document& objects, const geometry::Vec2& offset);

/// The objects made larger from the origin, for a drawing in smaller units.
[[nodiscard]] model::Document scaledObjects(const model::Document& objects, double factor);

/// The same objects made into one insert of a new block, based at `base`.
[[nodiscard]] model::Document asOneBlock(const model::Document& objects, const geometry::Vec2& base, std::string name);

/// Adds the objects of another drawing's model to the current space, moved by
/// `offset`. Layers, line types, styles and blocks are matched by name: what
/// the target has stays as it is, what it lacks is added with the objects and
/// goes away with undo (line types stay, see Document::linetypes).
class PasteCommand final : public Command {
public:
    PasteCommand(
        std::shared_ptr<const model::Document> objects,
        const geometry::Vec2& offset,
        std::string cmdDescription = "PASTECLIP"
    );

    /// Adds a layout of `source` with everything on its sheet. Its viewports show the model of the
    /// target: what they showed there, or its middle at the same scale when there is nothing.
    [[nodiscard]] static std::unique_ptr<PasteCommand> ofLayout(std::shared_ptr<const model::Document> source, model::SpaceId layout);

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    /// Adds the layout to the document; gives where its objects go.
    model::SpaceId addSheet(model::Document& document);

    std::shared_ptr<const model::Document> objects_;
    geometry::Vec2 offset_;
    std::string description_;
    model::SpaceId from_{model::SpaceId::model()}; ///< a layout is added when this is one
    std::vector<model::Layout> layoutsBefore_{};
    std::vector<model::Layout> layoutsAfter_{};
    std::vector<model::Entity> added_{};
    std::vector<model::Layer> layersBefore_{};
    std::vector<model::Layer> layersAfter_{};
    model::TextStyles textStylesBefore_{};
    model::DimensionStyles dimensionStylesBefore_{};
    model::LeaderStyles leaderStylesBefore_{};
    model::MultilineStyles multilineStylesBefore_{};
    model::TableStyles tableStylesBefore_{};
    std::vector<model::BlockPtr> blocksBefore_{};
    model::BlockBehavior tiesBefore_{};
    model::BlockBehavior tiesAfter_{};
};

} // namespace microcad::core::commands
