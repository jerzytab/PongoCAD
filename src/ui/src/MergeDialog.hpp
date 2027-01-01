#pragma once

#include <pongocad/ui/GitChanges.hpp>

#include <memory>

class QWidget;

namespace pongocad::ui {

struct BranchMerge;

/// Which branch to take changes from, with what would come. Null when the user gives up.
[[nodiscard]] std::shared_ptr<const BranchMerge> askForMerge(const RepositoryState& state, bool trusted, QWidget* parent);

} // namespace pongocad::ui
