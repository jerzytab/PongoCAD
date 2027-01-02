#pragma once

#include <pongocad/core/model/Note.hpp>

#include <QDialog>

#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QTreeWidget;

namespace pongocad::ui {

/// NOTES: the notes of the drawing. Stays open beside it, and the drawing may change or be another one in the meantime.
class NotesDialog final : public QDialog {
    Q_OBJECT

public:
    /// The drawing that is open now.
    struct Drawing {
        std::function<std::vector<core::model::Note>()> notes;
        std::function<bool(const core::model::Note&)> hasObjects;
        std::function<void(const core::model::Note&)> show;
        std::function<void(const core::model::Note&)> edit;
        std::function<void(std::uint64_t number)> remove;
        std::function<void(const std::vector<core::model::Note>&)> report;
        std::function<bool()> arePinsShown;
        std::function<void(bool)> showPins;
        /// Which one it is and its revision.
        std::function<std::pair<int, std::uint64_t>()> state;
    };

    explicit NotesDialog(Drawing drawing, QWidget* parent = nullptr);

    /// Shows what the drawing has now, if it has changed.
    void follow();
    /// Of any state.
    void select(std::uint64_t number);

private:
    void fill();
    [[nodiscard]] std::optional<core::model::Note> current() const;
    void updateButtons();

    Drawing drawing_;
    std::vector<core::model::Note> listed_{};
    std::pair<int, std::uint64_t> seen_{-2, 0};
    bool filling_{false};
    QComboBox* states_{nullptr};
    QTreeWidget* list_{nullptr};
    QLabel* summary_{nullptr};
    QCheckBox* pins_{nullptr};
    QPushButton* edit_{nullptr};
    QPushButton* remove_{nullptr};
    QPushButton* report_{nullptr};
};

} // namespace pongocad::ui
