#pragma once

#include <microcad/core/commands/FindText.hpp>

#include <QDialog>

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace microcad::ui {

/// FIND: looks for a text and puts another in its place. Stays open beside the
/// drawing, which may change or be another one in the meantime.
class FindDialog final : public QDialog {
    Q_OBJECT

public:
    /// The drawing that is open now; every one of them may be called without any.
    struct Drawing {
        std::function<std::vector<core::commands::TextMatch>(const core::commands::TextQuery&)> find;
        std::function<void(const core::commands::TextMatch&)> show;
        std::function<void(std::span<const core::commands::TextMatch>, const std::string&)> replace;
        std::function<QString(core::model::SpaceId)> nameOfSpace;
        /// Which one it is and its revision.
        std::function<std::pair<int, std::uint64_t>()> state;
    };

    explicit FindDialog(Drawing drawing, QWidget* parent = nullptr);

    /// Looks again, as the drawing may be another one.
    void refresh();
    /// The objects selected in the drawing now. An empty selection does not end
    /// looking in the last ones, and neither does the object of a place shown.
    void setSelected(std::span<const core::model::EntityId> ids);
    /// Ready to type, with the old text chosen.
    void startTyping();

protected:
    void changeEvent(QEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    [[nodiscard]] int currentRow() const;
    void setScope(std::vector<core::model::EntityId> ids);
    void choose(int row);
    void next();
    void replaceCurrent();
    void replaceAll();
    void updateButtons();
    void fill();
    [[nodiscard]] QString placeOf(const core::commands::TextMatch& match) const;

    Drawing drawing_;
    std::vector<core::commands::TextMatch> matches_{};
    std::pair<int, std::uint64_t> seen_{-1, 0};
    bool filling_{false};
    std::vector<core::model::EntityId> scope_{}; ///< selected by the user
    std::optional<core::model::EntityId> shown_{};
    QLineEdit* what_{nullptr};
    QLineEdit* with_{nullptr};
    QCheckBox* matchCase_{nullptr};
    QCheckBox* wholeWords_{nullptr};
    QCheckBox* wildcards_{nullptr};
    QCheckBox* onlySelected_{nullptr};
    QTreeWidget* list_{nullptr};
    QLabel* summary_{nullptr};
    QPushButton* next_{nullptr};
    QPushButton* replace_{nullptr};
    QPushButton* replaceAll_{nullptr};
};

} // namespace microcad::ui
