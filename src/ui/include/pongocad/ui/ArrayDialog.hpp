#pragma once

#include <pongocad/core/model/Ucs.hpp>
#include <pongocad/core/model/Units.hpp>
#include <pongocad/tools/ArrayForm.hpp>

#include <QDialog>

#include <cstddef>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QStackedWidget;

namespace pongocad::ui {

/// "Array", the window of ARRAYCLASSIC. Points are shown in the UCS.
class ArrayDialog final : public QDialog {
    Q_OBJECT

public:
    /// Result of exec(): the user wants to show pick() in the drawing.
    static constexpr int kPick = 2;

    /// `middle` is of the objects, for the base point until another one is chosen.
    ArrayDialog(
        const core::model::DrawingUnits& units, const core::model::Ucs& ucs, tools::ArrayForm form, std::size_t objects,
        const core::geometry::Vec2& middle, QWidget* parent = nullptr
    );

    [[nodiscard]] tools::ArrayForm form() const { return form_; }
    [[nodiscard]] tools::ArrayPick pick() const noexcept { return pick_; }

signals:
    void helpRequested();

private:
    [[nodiscard]] QWidget* rectangularPage();
    [[nodiscard]] QWidget* polarPage();
    [[nodiscard]] QWidget* basePart();
    [[nodiscard]] QWidget* sideColumn();
    [[nodiscard]] QPushButton* pickButton(tools::ArrayPick pick, const char* name, const QString& tip);
    [[nodiscard]] QSpinBox* countBox(const char* name, int& value);
    [[nodiscard]] QDoubleSpinBox* lengthBox(const char* name, double& value);
    [[nodiscard]] QDoubleSpinBox* angleBox(const char* name, double& value);
    void leaveFor(tools::ArrayPick pick);
    void methodChosen(int index);
    /// Two boxes for a point of the world.
    void readPoint(const QDoubleSpinBox& x, const QDoubleSpinBox& y, core::geometry::Vec2& point) const;
    void showPoint(QDoubleSpinBox& x, QDoubleSpinBox& y, const core::geometry::Vec2& point) const;
    /// Shows what is worked out and says what is missing.
    void refresh();

    core::model::DrawingUnits units_;
    core::model::Ucs ucs_;
    tools::ArrayForm form_;
    std::size_t objects_;
    core::geometry::Vec2 middle_;
    tools::ArrayPick pick_{tools::ArrayPick::Objects};

    QRadioButton* rectangular_{nullptr};
    QRadioButton* polar_{nullptr};
    QStackedWidget* pages_{nullptr};
    QDoubleSpinBox* centreX_{nullptr};
    QDoubleSpinBox* centreY_{nullptr};
    QComboBox* method_{nullptr};
    QSpinBox* count_{nullptr};
    QDoubleSpinBox* fill_{nullptr};
    QPushButton* pickFill_{nullptr};
    QDoubleSpinBox* step_{nullptr};
    QPushButton* pickStep_{nullptr};
    QCheckBox* turnItems_{nullptr};
    QPushButton* more_{nullptr};
    QGroupBox* base_{nullptr};
    QCheckBox* baseInMiddle_{nullptr};
    QDoubleSpinBox* baseX_{nullptr};
    QDoubleSpinBox* baseY_{nullptr};
    QPushButton* pickBase_{nullptr};
    QWidget* picture_{nullptr};
    QLabel* problem_{nullptr};
    QPushButton* ok_{nullptr};
    QPushButton* preview_{nullptr};
};

} // namespace pongocad::ui
