#pragma once

#include <opencad2d/core/model/Layout.hpp>

#include <QDialog>
#include <QStringList>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace opencad2d::ui {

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

/// USTAWIENIASTRONY: the name and the sheet of a layout.
class PageSetupDialog final : public QDialog {
    Q_OBJECT

public:
    /// `others`: names already taken.
    PageSetupDialog(const core::model::Layout& layout, QStringList others, QWidget* parent = nullptr);

    [[nodiscard]] core::model::Layout layout() const;

private:
    void validate();

    QStringList others_;
    QLineEdit* name_{nullptr};
    SheetEditor* sheet_{nullptr};
    QLabel* problem_{nullptr};
    QPushButton* accept_{nullptr};
};

} // namespace opencad2d::ui
