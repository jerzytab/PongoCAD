#pragma once

#include <QString>
#include <QStringList>

#include <optional>

class QWidget;

namespace pongocad::ui {

/// Gets a whole repository from a server into a new folder in `folder`. Which of its drawings and scripts to open then,
/// perhaps none; nothing when the user gives up.
[[nodiscard]] std::optional<QStringList> askForClone(const QString& folder, QWidget* parent);

} // namespace pongocad::ui
