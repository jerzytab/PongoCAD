#pragma once

#include <microcad/automation/ScriptFiles.hpp>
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

    ScriptDocument(core::model::Document drawing, std::string description);

    /// One request of the script. An error is a message for its author.
    [[nodiscard]] Answer call(const QString& method, const QJsonObject& params);

    /// All changes so far; null when there are none.
    [[nodiscard]] std::unique_ptr<core::commands::Command> takeChanges();
    /// The drawing with all changes so far, to be saved or printed.
    [[nodiscard]] const core::model::Document& upToDate();
    /// The pages asked for by "export_pdf".
    [[nodiscard]] std::expected<std::vector<ScriptFiles::Page>, QString> pages(const QJsonObject& params, const QString& name) const;
    /// Objects added so far to the space shown, to be seen before they are in
    /// the drawing.
    [[nodiscard]] std::vector<const core::model::Entity*> added(std::size_t most) const;
    /// Objects changed or removed so far, some perhaps many times; those that
    /// only follow others are there after upToDate().
    [[nodiscard]] std::span<const core::model::EntityId> touched() const noexcept { return touched_; }
    [[nodiscard]] const core::model::Document& document() const noexcept { return work_; }

private:
    [[nodiscard]] Answer entities(const QJsonObject& params) const;
    [[nodiscard]] Answer add(const QJsonObject& params);
    [[nodiscard]] Answer update(const QJsonObject& params);
    /// The linetype of the object, with another text in the line.
    [[nodiscard]] core::model::LinetypeId linetypeWithText(const core::model::Entity& entity, const QString& words);
    [[nodiscard]] Answer remove(const QJsonObject& params);
    [[nodiscard]] Answer transform(const QJsonObject& params);
    [[nodiscard]] Answer measure(const QJsonObject& params) const;
    [[nodiscard]] Answer layers() const;
    [[nodiscard]] Answer blocks() const;
    /// The objects go into the block, as with BLOCK, but none is inserted.
    [[nodiscard]] Answer defineBlock(const QJsonObject& params);
    [[nodiscard]] Answer linetypes() const;
    [[nodiscard]] Answer defineLinetype(const QJsonObject& params);
    [[nodiscard]] Answer setLayer(const QJsonObject& params);
    [[nodiscard]] Answer layouts() const;
    [[nodiscard]] Answer addLayout(const QJsonObject& params);
    [[nodiscard]] Answer setLayout(const QJsonObject& params);
    [[nodiscard]] Answer removeLayout(const QJsonObject& params);
    /// Where objects are added and looked for; the answer is the one before.
    [[nodiscard]] Answer useSpace(const QJsonObject& params);
    [[nodiscard]] core::model::Layout layoutNamedBy(const QJsonValue& id) const;

    /// Objects that may be changed, from "ids".
    [[nodiscard]] std::expected<std::vector<core::model::Entity>, QString> changeable(const QJsonObject& params) const;
    [[nodiscard]] std::expected<core::model::LayerId, QString> layerNamed(const QJsonValue& name) const;
    /// Adds to the copy; the ids of the new objects.
    /// `around`, sorted: the only objects a hatch or dimension may follow, for
    /// each of the specs; empty for any.
    [[nodiscard]] QJsonArray addAll(
        std::vector<core::commands::AddEntitiesCommand::NewEntitySpec> specs,
        const std::vector<std::vector<core::model::EntityId>>& around = {}
    );
    void apply(std::unique_ptr<core::commands::Command> command);
    /// Puts the objects added since the last other change into one command.
    void closeAdded();

    /// Lets dimensions and hatches follow the objects changed since the last
    /// time. Changes made one after another count as one.
    void settle();

    core::model::Document work_;
    core::model::SpaceId shown_{}; ///< the space the user looks at
    std::unique_ptr<core::commands::CompositeCommand> changes_;
    std::vector<core::model::Entity> added_; ///< not yet in changes_
    std::vector<core::model::EntityId> touched_;
    std::uint64_t firstNew_{0};
    bool linked_{false}; ///< something follows other objects
    bool unsettled_{false};
};

} // namespace microcad::automation
