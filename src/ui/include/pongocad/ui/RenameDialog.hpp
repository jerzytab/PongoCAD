#pragma once

#include <pongocad/core/commands/Renames.hpp>
#include <pongocad/core/model/Document.hpp>

#include <QDialog>
#include <QString>

#include <functional>
#include <memory>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace pongocad::ui {

/// RENAME: everything in the drawing that has a name. Each change goes to the
/// drawing at once and is one step to undo.
class RenameDialog final : public QDialog {
    Q_OBJECT

public:
    using Execute = std::function<void(std::unique_ptr<core::commands::Command>)>;

    /// `document` must outlive the dialog.
    RenameDialog(const core::model::Document& document, Execute execute, QWidget* parent = nullptr);

private:
    void showNames(const QString& selected = {});
    void onNameChosen();
    void rename();
    [[nodiscard]] core::commands::NamedKind kind() const;

    const core::model::Document& document_;
    Execute execute_;
    QListWidget* kinds_{nullptr};
    QListWidget* names_{nullptr};
    QLineEdit* newName_{nullptr};
    QPushButton* rename_{nullptr};
    QLabel* message_{nullptr};
};

} // namespace pongocad::ui
