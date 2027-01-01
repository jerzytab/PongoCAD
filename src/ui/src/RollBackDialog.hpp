#pragma once

#include <pongocad/ui/GitChanges.hpp>

#include <QString>

#include <vector>

class QWidget;

namespace pongocad::ui {

/// Which of the files are to be as in the last commit. At first it is the `chosen` one; none when the user gives up.
[[nodiscard]] std::vector<ChangedFile> askForRollBack(const std::vector<ChangedFile>& files, const QString& chosen, QWidget* parent);

} // namespace pongocad::ui
