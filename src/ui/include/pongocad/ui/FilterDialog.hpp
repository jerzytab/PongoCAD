#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/tools/ObjectFilter.hpp>

#include <QByteArray>
#include <QDialog>

#include <optional>
#include <span>
#include <string>
#include <vector>

class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QRadioButton;

namespace pongocad::ui {

/// Saved filters as text; what cannot be read is left out.
[[nodiscard]] QByteArray filtersToJson(std::span<const tools::ObjectFilter> filters);
[[nodiscard]] std::vector<tools::ObjectFilter> filtersFromJson(const QByteArray& json);

/// FILTER: a list of conditions, which can be saved under a name for use in
/// any drawing.
class FilterDialog final : public QDialog {
    Q_OBJECT

public:
    FilterDialog(const core::model::Document& document, std::vector<core::model::EntityId> selected, QWidget* parent = nullptr);

    /// What to select in the end.
    [[nodiscard]] std::vector<core::model::EntityId> found() const;

private:
    enum class Scope { Drawing, Selection, AddToSelection };

    void buildSavedRow();
    void buildConditions();
    void buildEditor();
    void buildScope();
    void showSaved(const QString& chosen);
    void openSaved(int index);
    void saveFilter();
    void deleteSaved();
    void showConditions(int current);
    void showResult();
    void showValues();
    void editCondition(int index);
    void putCondition(bool asNew);
    void removeCondition();
    void addFromSelection();
    [[nodiscard]] const tools::FilterProperty* property(const std::string& key) const;
    [[nodiscard]] const tools::FilterProperty& chosenProperty() const;
    [[nodiscard]] std::optional<tools::FilterValue> typedValue() const;
    [[nodiscard]] QString textOf(const tools::FilterProperty* property, const tools::FilterValue& value) const;

    const core::model::Document& document_;
    std::vector<core::model::EntityId> selected_; ///< sorted
    std::vector<tools::FilterProperty> properties_;
    std::vector<tools::ObjectFilter> saved_;
    tools::ObjectFilter filter_{};

    QComboBox* savedBox_{nullptr};
    QPushButton* delete_{nullptr};
    QPushButton* save_{nullptr};
    QListWidget* list_{nullptr};
    QRadioButton* all_{nullptr};
    QRadioButton* any_{nullptr};
    QComboBox* property_{nullptr};
    QComboBox* comparison_{nullptr};
    QComboBox* value_{nullptr};
    QPushButton* change_{nullptr};
    QPushButton* remove_{nullptr};
    QComboBox* scope_{nullptr};
    QLabel* result_{nullptr};
    QPushButton* select_{nullptr};
};

} // namespace pongocad::ui
