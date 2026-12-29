#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/StyleTableEdit.hpp>

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;

namespace pongocad::ui {

class StyleBar;

/// STYLE: edits the text styles. The style shown when the dialog is accepted
/// becomes the current one.
class TextStyleDialog final : public QDialog {
    Q_OBJECT

public:
    explicit TextStyleDialog(
        const core::model::Document& document, QWidget* parent = nullptr, StyleNames names = StyleNames::Editable
    );

    [[nodiscard]] const core::model::TextStyles& styles() const noexcept { return edit_.table(); }
    /// Goes with styles(): the styles of the drawing that got another name.
    [[nodiscard]] core::model::StyleRenames renames() const { return edit_.renames(); }
    /// Copies the style shown under a new name and shows the copy. False when
    /// the name is empty or taken.
    bool addStyle(const QString& name);
    /// Names the style shown. False for an empty or taken name, or a style that
    /// keeps its name.
    bool renameStyle(const QString& name);
    /// Removes the style shown. False when it is used or the only one.
    bool removeStyle();

private:
    void showStyle();
    [[nodiscard]] core::geometry::TextStyle& shown() { return edit_.shown(); }
    void refreshBar();

    StyleTableEdit<core::model::TextStyles> edit_;
    bool filling_{false};

    StyleBar* bar_{nullptr};
    QComboBox* font_{nullptr};
    QDoubleSpinBox* height_{nullptr};
    QDoubleSpinBox* widthFactor_{nullptr};
    QDoubleSpinBox* oblique_{nullptr};
    QCheckBox* annotative_{nullptr};
    QWidget* preview_{nullptr};
};

} // namespace pongocad::ui
