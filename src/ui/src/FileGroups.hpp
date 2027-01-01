#pragma once

#include <pongocad/ui/GitChanges.hpp>

#include <QTreeWidget>

#include <cstddef>
#include <functional>
#include <vector>

namespace pongocad::ui {

[[nodiscard]] bool isDrawing(const ChangedFile& file);
[[nodiscard]] bool isScript(const ChangedFile& file);

/// A list of files with their kinds, for fillFileGroups().
[[nodiscard]] QTreeWidget* createFileGroups(const QString& name, QWidget* parent);
/// Drawings, scripts and the others under their headings. `each` is called with every row and the index of its file.
void fillFileGroups(QTreeWidget& list, const std::vector<ChangedFile>& files, const std::function<void(QTreeWidgetItem&, std::size_t)>& each);
/// The file of a row; null for a heading.
[[nodiscard]] const ChangedFile* fileOfRow(const std::vector<ChangedFile>& files, const QTreeWidgetItem* row);

} // namespace pongocad::ui
