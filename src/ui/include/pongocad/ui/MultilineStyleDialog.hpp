#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/StyleTableEdit.hpp>

#include <QDialog>

class QCheckBox;
class QDoubleSpinBox;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace pongocad::ui {

class ColorCombo;
class StyleBar;

/// MLSTYLE: edits the multiline styles. The style shown when the dialog is
/// accepted becomes the current one.
class MultilineStyleDialog final : public QDialog {
    Q_OBJECT

public:
    explicit MultilineStyleDialog(
        const core::model::Document& document, QWidget* parent = nullptr, StyleNames names = StyleNames::Editable
    );

    [[nodiscard]] const core::model::MultilineStyles& styles() const noexcept { return edit_.table(); }
    /// Goes with styles(): the styles of the drawing that got another name.
    [[nodiscard]] core::model::StyleRenames renames() const { return edit_.renames(); }
    /// Copies the style shown under a new name and shows the copy. False when
    /// the name is empty or taken.
    bool addStyle(const QString& name);
    bool renameStyle(const QString& name);
    /// Removes the style shown. False when it is used or the only one.
    bool removeStyle();

private:
    /// The boxes of one end.
    struct CapBoxes {
        QCheckBox* line{nullptr};
        QCheckBox* outerArc{nullptr};
        QCheckBox* innerArcs{nullptr};
        QDoubleSpinBox* angle{nullptr};
    };

    [[nodiscard]] QWidget* makeElements();
    [[nodiscard]] QWidget* makeCaps();
    bool refreshed(bool done);
    void showStyle();
    void showElements();
    void addElement();
    void removeElement();
    /// Stores what the user did, unless the boxes are only being filled.
    template <typename Change>
    void edited(Change change);
    [[nodiscard]] core::model::MultilineStyle& shown() { return edit_.shown(); }

    const core::model::Document& document_;
    StyleTableEdit<core::model::MultilineStyles> edit_;
    bool filling_{false};

    StyleBar* bar_{nullptr};
    QLineEdit* description_{nullptr};
    QTableWidget* elements_{nullptr};
    QPushButton* add_{nullptr};
    QPushButton* remove_{nullptr};
    CapBoxes start_{};
    CapBoxes end_{};
    ColorCombo* fill_{nullptr};
    QCheckBox* joints_{nullptr};
    QWidget* preview_{nullptr};
};

} // namespace pongocad::ui
