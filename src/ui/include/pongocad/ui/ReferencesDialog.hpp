#pragma once

#include <pongocad/core/commands/References.hpp>
#include <pongocad/core/model/Document.hpp>

#include <QDialog>
#include <QString>

#include <expected>
#include <functional>
#include <memory>
#include <string>

class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QRadioButton;
class QTreeWidget;

namespace pongocad::ui {

/// EXTERNALREFERENCES: the drawings and pictures attached to this one. Changes are made at once,
/// each as one undo step.
class ReferencesDialog final : public QDialog {
    Q_OBJECT

public:
    using Source = std::shared_ptr<const core::model::Document>;
    using Load = std::function<std::expected<Source, QString>(const QString& file)>;
    using Execute = std::function<void(std::unique_ptr<core::commands::Command>)>;
    enum class Next { Nothing, Attach, AttachImage, AttachPdf, Open, Clip };

    ReferencesDialog(const core::model::Document& document, Load load, Execute execute, QWidget* parent = nullptr);

    /// What to do after the dialog; Open is for chosenFile().
    [[nodiscard]] Next next() const noexcept { return next_; }
    [[nodiscard]] QString chosenFile() const;
    [[nodiscard]] std::string chosen() const; ///< its name, or the file of a picture; empty: none
    [[nodiscard]] bool isImageChosen() const;

    /// Reads another file in place of the chosen one.
    void changeFile(const QString& file);

private:
    void fill(const std::string& chosen);
    void refresh();
    void reload(bool all);
    void askForFile();
    void detach();
    void bind();
    /// Reads the picture again, or another one in its place; the error is for the user.
    std::expected<void, QString> readImage(const std::string& image, const QString& file);
    void leaveFor(Next next);

    const core::model::Document& document_;
    Load load_;
    Execute execute_;
    Next next_{Next::Nothing};
    QTreeWidget* list_{nullptr};
    QLabel* status_{nullptr};
    QPushButton* reload_{nullptr};
    QPushButton* clip_{nullptr};
    QPushButton* reloadAll_{nullptr};
    QPushButton* change_{nullptr};
    QPushButton* open_{nullptr};
    QPushButton* bind_{nullptr};
    QPushButton* detach_{nullptr};
};

/// How a chosen file is placed in the drawing.
class AttachReferenceDialog final : public QDialog {
    Q_OBJECT

public:
    AttachReferenceDialog(
        const QString& file, const core::model::Document& source, const core::model::DrawingUnits& units, QWidget* parent = nullptr
    );

    [[nodiscard]] core::commands::ReferencePlace place() const; ///< at 0,0
    [[nodiscard]] bool pickPosition() const;

private:
    QRadioButton* pick_{nullptr};
    QDoubleSpinBox* scale_{nullptr};
    QDoubleSpinBox* rotation_{nullptr};
    QCheckBox* locked_{nullptr};
};

} // namespace pongocad::ui
