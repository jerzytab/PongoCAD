#pragma once

#include <pongocad/ui/GitChanges.hpp>

#include <QString>

#include <memory>

class QWidget;

namespace pongocad::ui {

struct BranchMerge;

/// Which branch to take changes from, with what would come. `other` is not asked for when it is given. Null when the user gives up.
[[nodiscard]] std::shared_ptr<const BranchMerge> askForMerge(const RepositoryState& state, bool trusted, const QString& other, QWidget* parent);

} // namespace pongocad::ui
