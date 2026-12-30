#pragma once

#include <pongocad/core/commands/Compare.hpp>

#include <QString>
#include <QStringList>
#include <Qt>

#include <functional>

class QTreeWidget;

namespace pongocad::ui {

/// Two drawings that were compared, as a list for the user.
struct Differences {
    const core::model::Document& here;
    const core::commands::Comparison& comparison;
    bool otherIsNewer{true}; ///< decides what is added and what removed
    bool canTakeOver{true};  ///< objects on locked layers are marked
    std::function<QString(double)> length; ///< as the drawing writes it
    std::function<QString(core::model::SpaceId)> nameOfSpace;
};

/// In a row of a change: its index in Comparison::changes.
constexpr int kChangeRole = Qt::UserRole;
/// In a heading: core::commands::Difference.
constexpr int kDifferenceRole = Qt::UserRole + 1;

void setUpDifferences(QTreeWidget& list);
void fillDifferences(QTreeWidget& list, const Differences& differences);
/// A drawing and a later one, only to be looked at.
void fillPastDifferences(QTreeWidget& list, const core::model::Document& before, const core::commands::Comparison& comparison);
/// Where the change is; empty for the model.
[[nodiscard]] QString layoutOf(const core::model::Document& before, const core::commands::Change& change);
/// What is only named: layers, blocks and layouts.
[[nodiscard]] QStringList otherDifferences(const core::commands::Comparison& comparison);

} // namespace pongocad::ui
