#pragma once

#include <microcad/core/model/Document.hpp>
#include <microcad/ui/StyleTableEdit.hpp>

#include <QDialog>

class QComboBox;
class QDoubleSpinBox;
class QSpinBox;

namespace microcad::ui {

class StyleBar;

/// TABLESTYLE: edits the table styles. The style shown when the dialog is
/// accepted becomes the current one.
class TableStyleDialog final : public QDialog {
    Q_OBJECT

public:
    explicit TableStyleDialog(
        const core::model::Document& document, QWidget* parent = nullptr, StyleNames names = StyleNames::Editable
    );

    [[nodiscard]] const core::model::TableStyles& styles() const noexcept { return edit_.table(); }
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
    [[nodiscard]] core::geometry::TableStyle& shown() { return edit_.shown(); }
    void refreshBar();

    StyleTableEdit<core::model::TableStyles> edit_;
    bool filling_{false};

    StyleBar* bar_{nullptr};
    QComboBox* textStyle_{nullptr};
    QDoubleSpinBox* titleHeight_{nullptr};
    QDoubleSpinBox* headerHeight_{nullptr};
    QDoubleSpinBox* dataHeight_{nullptr};
    QDoubleSpinBox* margin_{nullptr};
    QComboBox* align_{nullptr};
    QComboBox* borders_{nullptr};
    QSpinBox* decimals_{nullptr};
    QComboBox* separator_{nullptr};
    QWidget* preview_{nullptr};
};

} // namespace microcad::ui
