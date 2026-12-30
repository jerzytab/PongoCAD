#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/ObjectData.hpp>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace pongocad::core::commands {

/// Only the table: what the objects have is up to changeDataSets().
class SetDataSetsCommand final : public Command {
public:
    explicit SetDataSetsCommand(std::vector<model::DataSet> sets) noexcept;

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::vector<model::DataSet> newSets_;
    std::vector<model::DataSet> previousSets_{};
};

/// A set as it is to be, and the names it and its fields have in the drawing; nullopt for new ones.
struct EditedDataSet {
    model::DataSet now{};
    std::optional<std::string> was{};
    std::vector<std::optional<std::string>> fieldsWere{}; ///< as many as fields
};

struct DataSetsChange {
    std::unique_ptr<Command> command{}; ///< null when nothing changes
    std::size_t losing{0};              ///< how many objects lose some of their values
};

/// Replaces all sets of the drawing. The values of the objects, those in blocks too, follow the new names;
/// those of deleted sets and fields go, and so do those that a field of another kind cannot have.
[[nodiscard]] DataSetsChange changeDataSets(const model::Document& document, std::span<const EditedDataSet> sets);

/// Changes what is told about the objects, but not about those on locked layers. nullptr when nothing changes.
[[nodiscard]] std::unique_ptr<Command> changeObjectData(
    const model::Document& document, std::span<const model::EntityId> ids, const std::function<void(model::ObjectData&)>& change
);

} // namespace pongocad::core::commands
