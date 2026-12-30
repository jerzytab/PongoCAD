#pragma once

#include <pongocad/core/model/Fields.hpp>

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QStackedWidget;

namespace pongocad::ui {

/// FIELD: what a part of a text is to tell about, and how.
class FieldDialog final : public QDialog {
    Q_OBJECT

public:
    /// Result of exec(): the user wants to show the object in the drawing.
    static constexpr int kPickObject = 2;

    FieldDialog(
        const core::model::Document& document, core::model::FieldFacts facts, const core::geometry::TextField& field,
        QWidget* parent = nullptr
    );

    [[nodiscard]] core::geometry::TextField field() const;
    /// What the field shows now.
    [[nodiscard]] std::string letters() const;

private:
    [[nodiscard]] QWidget* makeDatePage(const core::geometry::TextField& field);
    [[nodiscard]] QWidget* makeFilePage(const core::geometry::TextField& field);
    [[nodiscard]] QWidget* makeObjectPage(const core::geometry::TextField& field);
    [[nodiscard]] core::geometry::TextObjectValue objectValue() const;
    /// The chosen field of the own data of the object; null for its other values.
    [[nodiscard]] const core::model::DataField* dataField() const;
    /// Which conversions make sense depends on the value.
    void fillFactors(double chosen);
    void refresh();

    const core::model::Document& document_;
    core::model::FieldFacts facts_;
    core::model::EntityId object_;
    QListWidget* kinds_{nullptr};
    QStackedWidget* pages_{nullptr};
    QComboBox* format_{nullptr};
    QCheckBox* extension_{nullptr};
    QComboBox* value_{nullptr};
    QComboBox* decimals_{nullptr};
    QComboBox* factor_{nullptr};
    QComboBox* dataFormat_{nullptr};
    QLabel* sample_{nullptr};
    QPushButton* ok_{nullptr};
};

} // namespace pongocad::ui
