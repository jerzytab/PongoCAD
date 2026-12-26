#pragma once

#include <pongocad/core/model/Calculator.hpp>

#include <QDockWidget>

#include <optional>

class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QToolButton;

namespace pongocad::ui {

/// QUICKCALC: expressions, their history, values from the drawing and units.
/// The panel only counts; the main window gets values from the drawing and
/// passes the result to the running command.
class CalculatorPanel final : public QDockWidget {
    Q_OBJECT

public:
    enum class FromDrawing { Point, Distance, Angle, Intersection };

    explicit CalculatorPanel(QWidget* parent = nullptr);

    /// Puts a value into the expression, at the cursor.
    void insertValue(const core::model::CalcValue& value);
    /// Below the expression, until the next key.
    void showMessage(const QString& text, bool error = false);
    void focusInput();
    /// At a side of the main window, beside the panel already shown there.
    void dockAt(Qt::DockWidgetArea area);
    /// Over the drawing, as tall as all its contents.
    void undock();

signals:
    void fromDrawingRequested(pongocad::ui::CalculatorPanel::FromDrawing what);
    /// The result, as it is typed into a command.
    void pasteRequested(const QString& text);
    /// Esc in an empty expression.
    void leftWithEscape();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QWidget* createTools();
    QWidget* createKeys();
    QWidget* createConversion();
    QToolButton* createPlaceButton(QWidget* parent);
    QToolButton* addKey(QGridLayout& grid, int row, int column, const QString& label, const QString& toolTip = {});
    /// Types `text`: over the last result when it begins a new expression.
    void type(const QString& text);
    /// Adds the expression to the history and puts its result in its place.
    /// Nothing when it is wrong; the message says why.
    std::optional<core::model::CalcValue> evaluate();
    /// The result below while the expression is typed.
    void showPreview();
    void fillUnits();
    void convert();

    core::model::CalcMemory memory_{};
    bool resultShown_{false}; ///< the expression is the last result, untouched
    QWidget* scrolled_{nullptr}; ///< the keys and the conversion
    QLineEdit* input_{nullptr};
    QLabel* message_{nullptr};
    QListWidget* history_{nullptr};
    QLabel* memoryLabel_{nullptr};
    QComboBox* kind_{nullptr};
    QComboBox* from_{nullptr};
    QComboBox* to_{nullptr};
    QLineEdit* amount_{nullptr};
    QLineEdit* converted_{nullptr};
};

} // namespace pongocad::ui
