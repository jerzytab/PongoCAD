#pragma once

#include <pongocad/core/commands/BlockCommands.hpp>

#include <QDialog>
#include <QPixmap>

#include <functional>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;

namespace pongocad::ui {

/// What the window of BLOCK is filled in with.
struct BlockForm {
    core::commands::BlockRequest request;
    bool pickBase{false};    ///< asked for in the drawing after OK
    bool pickObjects{false}; ///< the same
    bool openEditor{false};
};

/// "Block Definition".
class MakeBlockDialog final : public QDialog {
    Q_OBJECT

public:
    using Preview = std::function<QPixmap(const core::model::BlockPtr&, const QSize&)>;

    /// Results of exec(): the user wants to show the point or the objects in the drawing.
    static constexpr int kPickPoint = 2;
    static constexpr int kPickObjects = 3;

    /// The document must outlive the dialog. The block editor cannot be opened from itself.
    MakeBlockDialog(
        const core::model::Document& document, BlockForm form, Preview preview, bool inBlockEditor, QWidget* parent = nullptr
    );

    [[nodiscard]] BlockForm form() const;

    void accept() override;

private:
    [[nodiscard]] QWidget* basePart();
    [[nodiscard]] QWidget* objectsPart();
    [[nodiscard]] QWidget* behaviourPart();
    [[nodiscard]] QWidget* settingsPart();
    [[nodiscard]] QWidget* descriptionPart();
    void showTraits(const core::model::BlockTraits& traits);
    void quickSelect();
    void objectsChanged();
    /// Enables what makes sense and says what is still missing.
    void refresh();
    void refreshPreview();

    const core::model::Document& document_;
    BlockForm form_; ///< name, objects and base are current; the rest is in the widgets
    Preview preview_;
    QComboBox* name_{nullptr};
    QLabel* picture_{nullptr};
    QCheckBox* pickBase_{nullptr};
    QPushButton* pickPoint_{nullptr};
    QDoubleSpinBox* x_{nullptr};
    QDoubleSpinBox* y_{nullptr};
    QCheckBox* pickObjects_{nullptr};
    QPushButton* chooseObjects_{nullptr};
    QPushButton* quickSelect_{nullptr};
    QButtonGroup* afterwards_{nullptr};
    QLabel* count_{nullptr};
    QCheckBox* annotative_{nullptr};
    QCheckBox* uniform_{nullptr};
    QCheckBox* explodable_{nullptr};
    QComboBox* unit_{nullptr};
    QPlainTextEdit* description_{nullptr};
    QCheckBox* openEditor_{nullptr};
    QLabel* problem_{nullptr};
    QPushButton* ok_{nullptr};
};

} // namespace pongocad::ui
