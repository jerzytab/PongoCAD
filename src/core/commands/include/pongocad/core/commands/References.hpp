#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/model/References.hpp>

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pongocad::core::commands {

/// The layer of underlays placed with ReferencePlace::locked.
inline constexpr std::string_view kUnderlayLayer = "Podkład";
/// The layers with that one added, locked, and its id. For a drawing without it.
[[nodiscard]] std::pair<std::vector<model::Layer>, model::LayerId> layersWithUnderlay(const model::Document& document);

/// Attaches the drawing as `name`, or shows its present contents there.
class SetReferenceCommand final : public Command {
public:
    SetReferenceCommand(
        std::string name, std::string file, std::shared_ptr<const model::Document> source, std::string cmdDescription = "EXTERNALREFERENCES"
    );

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    struct Tables {
        std::vector<model::Layer> layers;
        std::vector<model::BlockPtr> blocks;
    };
    void apply(model::Document& document, const Tables& tables) const;

    std::string name_;
    std::string file_;
    std::shared_ptr<const model::Document> source_; ///< until the first execute()
    std::string description_;
    Tables before_{};
    Tables after_{};
};

struct ReferencePlace {
    geometry::Vec2 position{};
    double scale{1.0};
    geometry::Angle rotation{};
    bool locked{true}; ///< on the locked layer kUnderlayLayer, else on the current one
};

/// Attaches the drawing and places it under all other objects.
class AttachReferenceCommand final : public Command {
public:
    AttachReferenceCommand(
        std::string name, std::string file, std::shared_ptr<const model::Document> source, const ReferencePlace& place
    );

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    ReferencePlace place_;
    std::string name_;
    std::vector<std::unique_ptr<Command>> steps_{}; ///< the later ones are made by the first execute()
    bool complete_{false};
};

/// Removes the reference, all its inserts and its layers, but for layers used
/// elsewhere. nullptr when there is none of that name, or another block has it inside.
[[nodiscard]] std::unique_ptr<Command> detachReference(const model::Document& document, std::string_view name);

/// Makes the reference a block of the drawing, which no longer needs its file.
/// nullptr when there is none of that name or its file could not be read.
[[nodiscard]] std::unique_ptr<Command> bindReference(const model::Document& document, std::string_view name);

/// A name not yet used by a block, like `wanted`.
[[nodiscard]] std::string freeReferenceName(const model::Document& document, std::string_view wanted);

} // namespace pongocad::core::commands
