#pragma once

#include <microcad/core/model/Layout.hpp>

#include <QDialog>
#include <QStringList>
#include <QWidget>

#include <vector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QVBoxLayout;

namespace microcad::ui {

/// Paper, orientation, margin and colours of a sheet.
class SheetEditor final : public QWidget {
    Q_OBJECT

public:
    explicit SheetEditor(const core::model::Layout& layout, QWidget* parent = nullptr);

    /// The layout given, with the values chosen here.
    [[nodiscard]] core::model::Layout layout() const;
    /// False when the margins leave nothing of the sheet.
    [[nodiscard]] bool isValid() const;

signals:
    void changed();

private:
    void applyPaper();

    core::model::Layout layout_;
    QComboBox* paper_{nullptr};
    QComboBox* orientation_{nullptr};
    QDoubleSpinBox* width_{nullptr};
    QDoubleSpinBox* height_{nullptr};
    QDoubleSpinBox* margin_{nullptr};
    QCheckBox* monochrome_{nullptr};
};

/// PAGESETUP: the name and the sheet of a layout, or what many have in common.
class PageSetupDialog final : public QDialog {
    Q_OBJECT

public:
    /// `others`: names already taken.
    PageSetupDialog(const core::model::Layout& layout, QStringList others, QWidget* parent = nullptr);
    /// For more than one there is no name, and the user chooses what they all
    /// get. What differs between them is left alone until it is changed here.
    PageSetupDialog(std::vector<core::model::Layout> layouts, QStringList others, QWidget* parent = nullptr);

    [[nodiscard]] core::model::Layout layout() const { return layouts().front(); }
    [[nodiscard]] std::vector<core::model::Layout> layouts() const;

private:
    void addName(QVBoxLayout& column);
    void addShared(QVBoxLayout& column);
    void sheetChanged();
    [[nodiscard]] QString problemOfName() const;
    void validate();

    std::vector<core::model::Layout> layouts_; ///< as they were
    QStringList others_;
    QLineEdit* name_{nullptr}; ///< of the only one
    QCheckBox* setPaper_{nullptr};
    QCheckBox* setMargin_{nullptr};
    QCheckBox* setColours_{nullptr};
    SheetEditor* sheet_{nullptr};
    QLabel* problem_{nullptr};
    QPushButton* accept_{nullptr};
};

} // namespace microcad::ui
