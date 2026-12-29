#pragma once

#include <pongocad/core/commands/Compare.hpp>
#include <pongocad/ui/CanvasWidget.hpp>

#include <QDialog>

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

class QComboBox;
class QLabel;
class QPushButton;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

namespace pongocad::ui {

/// COMPARE: how another drawing differs from the one that is open. Stays open
/// beside it, with the differences in colours on the canvas, until it is closed
/// or another drawing is shown.
class CompareDialog final : public QDialog {
    Q_OBJECT

public:
    using Change = core::commands::Change;
    using Comparison = core::commands::Comparison;

    /// The drawing that is open.
    struct Drawing {
        std::function<const core::model::Document&()> document;
        std::function<int()> number; ///< which of the open ones it is
        std::function<void(std::optional<ComparedLook>)> look;
        std::function<void(const Change&)> show;
        std::function<void(const Comparison&, std::span<const Change>)> takeOver;
        std::function<QString(double)> length; ///< as the drawing writes it
        std::function<QString(core::model::SpaceId)> nameOfSpace;
        std::function<void()> chooseOther;
    };
    struct Other {
        core::model::Document document;
        QString name;
        bool newer{false}; ///< a guess the user can change
    };

    explicit CompareDialog(Drawing drawing, QWidget* parent = nullptr);

    void compareWith(Other other);
    /// The drawing has changed or another one is shown.
    void drawingChanged();

protected:
    void hideEvent(QHideEvent* event) override;

private:
    void refresh();
    void fill();
    void addKind(core::commands::Difference kind);
    [[nodiscard]] QString titleOf(core::commands::Difference kind) const;
    [[nodiscard]] QString nameOf(const Change& change) const;
    [[nodiscard]] QString whatOf(const Change& change) const;
    [[nodiscard]] QString summary() const;
    [[nodiscard]] bool isNewer() const;
    void showLook();
    void takeSelected();
    void takeAll();
    void take(std::span<const Change> chosen);
    void updateButtons();

    Drawing drawing_;
    std::optional<Other> other_{};
    int number_{-1};
    Comparison comparison_{};
    bool filling_{false};
    QTimer* wait_{nullptr};
    QLabel* name_{nullptr};
    QComboBox* age_{nullptr};
    QTreeWidget* list_{nullptr};
    QLabel* summary_{nullptr};
    QPushButton* take_{nullptr};
    QPushButton* takeAll_{nullptr};
};

} // namespace pongocad::ui
