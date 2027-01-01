#pragma once

#include <pongocad/automation/Macro.hpp>
#include <pongocad/ui/Shortcuts.hpp>

#include <QDialog>

#include <functional>
#include <optional>
#include <vector>

class QKeySequenceEdit;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

namespace pongocad::ui {

/// MACRO: series of commands under one name, and with a shortcut.
class MacroDialog final : public QDialog {
    Q_OBJECT

public:
    struct Actions {
        std::function<std::vector<automation::Macro>()> macros;
        std::function<Shortcuts()> shortcuts;
        /// What the keys start now, for the user.
        std::function<QString(const QString& action)> titleOf;
        /// `before` is the old name, or empty for a new one. Gives why it could not be saved, or nothing.
        std::function<QString(const automation::Macro& macro, const QString& before, const QKeySequence& keys)> save;
        std::function<void(const QString& name)> remove;
        std::function<void(const QString& name)> openAsProgram;
    };
    enum class Unsaved { Save, Discard, Cancel };

    explicit MacroDialog(Actions actions, QWidget* parent = nullptr);

    /// After the window was accepted: the macro to run.
    [[nodiscard]] const QString& chosen() const noexcept { return chosen_; }
    /// In place of the questions on the screen.
    void setQuestions(std::function<Unsaved()> unsaved, std::function<bool(const QString& name)> remove) {
        askUnsaved_ = std::move(unsaved);
        askRemove_ = std::move(remove);
    }
    void reject() override;

private:
    void fill(const QString& selected);
    void show(const automation::Macro& macro, const QString& before);
    void select(int row);
    void add();
    void removeShown();
    [[nodiscard]] automation::Macro typed() const;
    [[nodiscard]] bool isChanged() const;
    [[nodiscard]] bool save();
    /// False: the user wants to stay with what was not saved.
    [[nodiscard]] bool mayLeave();
    void refresh();
    void tell(const QString& text, bool wrong);

    Actions actions_;
    std::function<Unsaved()> askUnsaved_;
    std::function<bool(const QString& name)> askRemove_;
    std::vector<automation::Macro> macros_{};
    automation::Macro shown_{};
    QString before_{}; ///< its name in the file; empty for a new one
    QKeySequence keys_{};
    QString chosen_{};
    QListWidget* list_{nullptr};
    QLineEdit* name_{nullptr};
    QLineEdit* title_{nullptr};
    QPlainTextEdit* lines_{nullptr};
    QKeySequenceEdit* pressed_{nullptr};
    QLabel* note_{nullptr};
    QPushButton* remove_{nullptr};
    QPushButton* program_{nullptr};
    QPushButton* save_{nullptr};
    QPushButton* run_{nullptr};
};

} // namespace pongocad::ui
