#pragma once

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/Document.hpp>

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

#include <expected>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace microcad::automation {

/// The drawing as a script sees it. The script works on a copy; its changes
/// are kept as commands and reach the real drawing together, as one step to
/// undo, or not at all.
class ScriptDocument {
public:
    using Answer = std::expected<QJsonValue, QString>;

    ScriptDocument(const core::model::Document& drawing, std::string description);

    /// One request of the script. An error is a message for its author.
    [[nodiscard]] Answer call(const QString& method, const QJsonObject& params);

    /// All changes so far; null when there are none.
    [[nodiscard]] std::unique_ptr<core::commands::Command> takeChanges();
    /// Objects added so far, to be shown before they are in the drawing.
    [[nodiscard]] std::vector<const core::model::Entity*> added(std::size_t most) const;
    [[nodiscard]] const core::model::Document& document() const noexcept { return work_; }

private:
    [[nodiscard]] Answer entities(const QJsonObject& params) const;
    [[nodiscard]] Answer add(const QJsonObject& params);
    [[nodiscard]] Answer update(const QJsonObject& params);
    [[nodiscard]] Answer remove(const QJsonObject& params);
    [[nodiscard]] Answer transform(const QJsonObject& params);
    [[nodiscard]] Answer measure(const QJsonObject& params) const;
    [[nodiscard]] Answer layers() const;
    [[nodiscard]] Answer blocks() const;
    /// The objects go into the block, as with BLOK, but none is inserted.
    [[nodiscard]] Answer defineBlock(const QJsonObject& params);
    [[nodiscard]] Answer setLayer(const QJsonObject& params);

    /// Objects that may be changed, from "ids".
    [[nodiscard]] std::expected<std::vector<core::model::Entity>, QString> changeable(const QJsonObject& params) const;
    [[nodiscard]] std::expected<core::model::LayerId, QString> layerNamed(const QJsonValue& name) const;
    /// Adds to the copy; the ids of the new objects.
    [[nodiscard]] QJsonArray addAll(std::vector<core::commands::AddEntitiesCommand::NewEntitySpec> specs);
    void apply(std::unique_ptr<core::commands::Command> command);
    /// Puts the objects added since the last other change into one command.
    void closeAdded();

    /// Lets dimensions and hatches follow the objects changed since the last
    /// time. Changes made one after another count as one.
    void settle();

    core::model::Document work_;
    std::unique_ptr<core::commands::CompositeCommand> changes_;
    std::vector<core::model::Entity> added_; ///< not yet in changes_
    std::uint64_t firstNew_{0};
    bool linked_{false}; ///< something follows other objects
    bool unsettled_{false};
};

} // namespace microcad::automation
