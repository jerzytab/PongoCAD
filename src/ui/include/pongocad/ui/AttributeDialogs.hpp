#pragma once

#include <pongocad/core/commands/BlockAttributes.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Insert.hpp>

#include <QDialog>

#include <functional>
#include <memory>
#include <string>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;

namespace pongocad::ui {

/// EATTEDIT: the values of the attributes of one insert.
class AttributeValuesDialog final : public QDialog {
    Q_OBJECT

public:
    explicit AttributeValuesDialog(const core::model::Insert& insert, QWidget* parent = nullptr);

    /// The insert with the values typed here.
    [[nodiscard]] core::model::Insert insert() const;

private:
    core::model::Insert insert_;
    QTableWidget* table_{nullptr};
};

/// ATTEDIT: one text in place of another in the values of many inserts.
class ReplaceAttributesDialog final : public QDialog {
    Q_OBJECT

public:
    ReplaceAttributesDialog(const core::model::Document& document, std::vector<core::model::EntityId> selected, QWidget* parent = nullptr);

    [[nodiscard]] core::commands::AttributeReplacement replacement() const;

private:
    void fillTags();
    void count();

    const core::model::Document& document_;
    std::vector<core::model::EntityId> selected_;
    QComboBox* block_{nullptr};
    QComboBox* tag_{nullptr};
    QLineEdit* find_{nullptr};
    QLineEdit* with_{nullptr};
    QCheckBox* onlySelected_{nullptr};
    QLabel* count_{nullptr};
    QPushButton* ok_{nullptr};
};

/// BATTMAN: the attributes of blocks: tags, questions, defaults, order.
class BlockAttributesDialog final : public QDialog {
    Q_OBJECT

public:
    using Execute = std::function<void(std::unique_ptr<core::commands::Command>)>;

    BlockAttributesDialog(core::model::Document& document, Execute execute, const std::string& block, QWidget* parent = nullptr);

private:
    void fill();
    void refresh();
    void move(int by);
    void apply();

    core::model::Document& document_;
    Execute execute_;
    std::string shown_; ///< the block whose attributes are in the table
    QComboBox* block_{nullptr};
    QTableWidget* table_{nullptr};
    QPushButton* up_{nullptr};
    QPushButton* down_{nullptr};
    QPushButton* remove_{nullptr};
    QPushButton* apply_{nullptr};
    QLabel* status_{nullptr};
};

/// BLOCKDESC: what blocks are for, in words.
class BlockDescriptionDialog final : public QDialog {
    Q_OBJECT

public:
    BlockDescriptionDialog(const core::model::Document& document, const std::string& block, QWidget* parent = nullptr);

    [[nodiscard]] std::string block() const;
    [[nodiscard]] std::string description() const;

private:
    const core::model::Document& document_;
    QComboBox* block_{nullptr};
    QPlainTextEdit* text_{nullptr};
};

/// Blocks of the drawing that can be changed in it: not references, nor those made up by programs.
[[nodiscard]] std::vector<core::model::BlockPtr> ownBlocks(const core::model::Document& document);

} // namespace pongocad::ui
