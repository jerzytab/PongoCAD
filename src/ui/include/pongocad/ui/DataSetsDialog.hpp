#pragma once

#include <pongocad/core/commands/DataCommands.hpp>

#include <QDialog>
#include <QString>

#include <cstddef>
#include <optional>
#include <vector>

class QLabel;
class QListWidget;
class QPushButton;
class QTableWidget;

namespace pongocad::ui {

/// DATASETS: what can be told about objects. It edits a copy; the caller puts sets() in the drawing.
class DataSetsDialog final : public QDialog {
    Q_OBJECT

public:
    explicit DataSetsDialog(const std::vector<core::model::DataSet>& sets, QWidget* parent = nullptr);

    [[nodiscard]] const std::vector<core::commands::EditedDataSet>& sets() const noexcept { return sets_; }

    /// Only when every name is right.
    void accept() override;

private:
    [[nodiscard]] core::commands::EditedDataSet* current();
    [[nodiscard]] QString nameError(const std::string& name, bool taken) const;
    /// What is wrong, with the place shown; empty when nothing is.
    [[nodiscard]] QString findError();
    void addSet();
    void removeSet();
    void addField();
    void removeField();
    void moveField(int by);
    void onSetRenamed(int row);
    void onFieldEdited(int row, int column);
    void fillSets(int selected);
    void fillFields(int selected);
    void refresh();
    /// The message goes with the next change.
    void warn(const QString& text);

    std::vector<core::commands::EditedDataSet> sets_;
    bool filling_{false};
    QListWidget* list_{nullptr};
    QTableWidget* table_{nullptr};
    QLabel* message_{nullptr};
    QPushButton* removeSet_{nullptr};
    QPushButton* addField_{nullptr};
    QPushButton* removeField_{nullptr};
    QPushButton* up_{nullptr};
    QPushButton* down_{nullptr};
};

} // namespace pongocad::ui
