#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/StyleTableEdit.hpp>

#include <QDialog>

#include <vector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;

namespace pongocad::ui {

class StyleBar;

/// MLEADERSTYLE: edits the leader styles. The style shown when the dialog is
/// accepted becomes the current one.
class LeaderStyleDialog final : public QDialog {
    Q_OBJECT

public:
    explicit LeaderStyleDialog(
        const core::model::Document& document, QWidget* parent = nullptr, StyleNames names = StyleNames::Editable
    );

    [[nodiscard]] const core::model::LeaderStyles& styles() const noexcept { return edit_.table(); }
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
    /// Shows everything anew after `done`, which is returned.
    bool refreshed(bool done);
    void showStyle();
    [[nodiscard]] core::geometry::LeaderStyle& shown() { return edit_.shown(); }

    StyleTableEdit<core::model::LeaderStyles> edit_;
    bool filling_{false};

    StyleBar* bar_{nullptr};
    /// The boxes edit sizes of the shown style through these.
    struct SizeBox {
        QDoubleSpinBox* box;
        double core::geometry::LeaderStyle::*size;
    };
    std::vector<SizeBox> sizes_;
    QComboBox* textStyle_{nullptr};
    QCheckBox* annotative_{nullptr};
    QDoubleSpinBox* scale_{nullptr}; ///< one of sizes_
    QWidget* preview_{nullptr};
};

} // namespace pongocad::ui
