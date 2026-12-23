#pragma once

#include <microcad/core/model/Document.hpp>
#include <microcad/ui/StyleTableEdit.hpp>

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;

namespace microcad::ui {

class StyleBar;

/// DIMSTYLE: edits the dimension styles. The style shown when the dialog is
/// accepted becomes the current one.
class DimensionStyleDialog final : public QDialog {
    Q_OBJECT

public:
    explicit DimensionStyleDialog(
        const core::model::Document& document, QWidget* parent = nullptr, StyleNames names = StyleNames::Editable
    );

    [[nodiscard]] const core::model::DimensionStyles& styles() const noexcept { return edit_.table(); }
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
    [[nodiscard]] core::geometry::DimensionStyle& shown() { return edit_.shown(); }
    void refreshBar();

    StyleTableEdit<core::model::DimensionStyles> edit_;
    bool filling_{false};

    StyleBar* bar_{nullptr};
    /// The boxes edit sizes of the shown style through these.
    struct SizeBox {
        QDoubleSpinBox* box;
        double core::geometry::DimensionStyle::*size;
    };
    std::vector<SizeBox> sizes_;
    QSpinBox* decimals_{nullptr};
    QSpinBox* angleDecimals_{nullptr};
    QComboBox* textStyle_{nullptr};
    QComboBox* arrow_{nullptr};
    QComboBox* separator_{nullptr};
    QCheckBox* trimZeros_{nullptr};
    QCheckBox* annotative_{nullptr};
    QDoubleSpinBox* scale_{nullptr}; ///< one of sizes_
};

} // namespace microcad::ui
