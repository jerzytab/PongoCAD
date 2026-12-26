#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Groups.hpp>

#include <QDialog>
#include <QString>

#include <optional>
#include <vector>

class QLabel;
class QPushButton;
class QTableWidget;

namespace pongocad::ui {

/// CLASSICGROUP: the groups of the current space. It edits a copy; the caller puts changes() in the
/// drawing however the dialog is closed, then selects chosen().
class GroupsDialog final : public QDialog {
    Q_OBJECT

public:
    /// `ChooseOnly`: while another command waits for objects.
    enum class Use { Edit, ChooseOnly };

    explicit GroupsDialog(const core::model::Document& document, Use use = Use::Edit, QWidget* parent = nullptr);

    [[nodiscard]] std::vector<core::commands::GroupChange> changes() const;
    /// Objects of the group picked with "Select".
    [[nodiscard]] const std::vector<core::model::EntityId>& chosen() const noexcept { return chosen_; }

private:
    struct Row {
        core::model::GroupMembers was;
        core::model::ObjectGroup now;
        bool isHere{true};     ///< in the current space
        bool takenApart{false};
    };

    void fill(std::size_t selected);
    void onSelectionChanged();
    void onEdited(int row, int column);
    void takeApart();
    void choose();
    [[nodiscard]] std::optional<std::size_t> selected() const;
    [[nodiscard]] bool isTaken(const std::string& name, std::size_t except) const;

    std::vector<Row> groups_;
    Use use_;
    std::vector<std::size_t> rows_{}; ///< places in groups_
    std::vector<core::model::EntityId> chosen_{};
    bool filling_{false};
    QTableWidget* table_{nullptr};
    QLabel* message_{nullptr};
    QPushButton* takeApart_{nullptr};
    QPushButton* select_{nullptr};
};

} // namespace pongocad::ui
