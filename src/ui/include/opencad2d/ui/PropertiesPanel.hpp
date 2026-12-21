#pragma once

#include <opencad2d/core/model/Document.hpp>
#include <opencad2d/tools/EntityProperties.hpp>

#include <QDockWidget>

#include <functional>
#include <string>

class QLabel;
class QScrollArea;

namespace opencad2d::ui {

/// The WŁAŚCIWOŚCI palette (Ctrl+1): shows tools::describeSelection() rows
/// and reports edits through the callback. It never changes the document
/// itself: the owner turns an edit into an undoable command.
class PropertiesPanel final : public QDockWidget {
    Q_OBJECT

public:
    using EditCallback = std::function<void(const std::string& key, const tools::PropertyValue& value)>;

    explicit PropertiesPanel(QWidget* parent = nullptr);

    void setEditCallback(EditCallback callback);

    /// Rebuilds the rows. Safe to call from inside an edit callback: the old
    /// editors are deleted later, not immediately.
    void showSheet(const core::model::Document& document, const tools::PropertySheet& sheet);

    /// For tests: the editor widget of a row, by key (nullptr if absent).
    [[nodiscard]] QWidget* editorFor(const std::string& key) const;
    [[nodiscard]] QString title() const;

private:
    [[nodiscard]] QWidget* makeEditor(
        const core::model::Document& document,
        const tools::PropertyRow& row,
        QWidget* parent
    );

    QLabel* titleLabel_{nullptr};
    QScrollArea* scroll_{nullptr};
    EditCallback onEdit_;
};

} // namespace opencad2d::ui
