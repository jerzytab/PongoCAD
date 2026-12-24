#pragma once

#include <microcad/core/geometry/Text.hpp>

#include <QFrame>
#include <QPoint>

#include <functional>
#include <vector>

class QComboBox;
class QDoubleSpinBox;
class QHBoxLayout;
class QToolButton;

namespace microcad::ui {

/// "Text Formatting": the bar over a text being edited. It only asks for
/// changes; the editor makes them and calls showState().
class TextFormatBar final : public QFrame {
    Q_OBJECT

public:
    using FormatChange = std::function<void(core::geometry::TextFormat&)>;

    struct State {
        core::geometry::TextFormat format{}; ///< at the cursor or where the selection begins
        core::geometry::Text text{};         ///< without its content
        core::geometry::ParagraphFormat paragraph{}; ///< of the cursor
        bool brush{false};                           ///< waits for a selection
    };

    TextFormatBar(std::vector<core::geometry::TextStyle> styles, QWidget* parent);

    void showState(const State& state);
    /// The user put it somewhere: it is to stay there.
    [[nodiscard]] bool isMoved() const noexcept { return moved_; }

signals:
    void formatChanged(const microcad::ui::TextFormatBar::FormatChange& change);
    void styleChosen(const microcad::core::geometry::TextStyle& style);
    void placeChosen(microcad::core::geometry::TextAlignH alignH, microcad::core::geometry::TextAlignV alignV);
    void sideChosen(microcad::core::geometry::TextSide side);
    void listChosen(microcad::core::geometry::TextList list);
    void fractionRequested();
    void fieldRequested();
    void brushToggled(bool on);
    void spacingChosen(double factor);
    void caseChosen(bool upper);
    void symbolChosen(const QString& symbol);
    void undoRequested();
    void redoRequested();
    void accepted();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

private:
    QToolButton* addButton(QHBoxLayout* row, const char* name, const QString& tip, const std::function<void()>& run);
    /// B, I, U...: a letter that shows what it does.
    QToolButton* addToggle(
        QHBoxLayout* row, const char* name, const QString& letter, const QString& tip,
        bool core::geometry::TextFormat::* member
    );
    QDoubleSpinBox* addNumber(
        QHBoxLayout* row, const char* name, const QString& sign, const QString& tip, double least, double most,
        const std::function<void(core::geometry::TextFormat&, double)>& set
    );
    void fillFirstRow(QHBoxLayout* row);
    void fillSecondRow(QHBoxLayout* row);
    void chooseColor(int index);

    struct Toggle {
        QToolButton* button;
        bool core::geometry::TextFormat::* member;
    };

    std::vector<core::geometry::TextStyle> styles_;
    State state_{};
    QComboBox* style_{nullptr};
    QComboBox* font_{nullptr};
    QComboBox* height_{nullptr};
    QComboBox* color_{nullptr};
    std::vector<Toggle> toggles_{};
    QToolButton* place_{nullptr};
    std::vector<QToolButton*> sides_{};
    QToolButton* list_{nullptr};
    QToolButton* spacing_{nullptr};
    QToolButton* super_{nullptr};
    QToolButton* sub_{nullptr};
    QToolButton* fraction_{nullptr};
    QToolButton* brush_{nullptr};
    QDoubleSpinBox* oblique_{nullptr};
    QDoubleSpinBox* tracking_{nullptr};
    QDoubleSpinBox* widthFactor_{nullptr};
    bool showing_{false}; ///< the fields change because of the text, not the user
    bool moved_{false};
    QPoint grabbed_{};
};

} // namespace microcad::ui
