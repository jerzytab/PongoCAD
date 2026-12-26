#pragma once

#include <pongocad/ui/SettingsPage.hpp>
#include <pongocad/ui/Shortcuts.hpp>

#include <QWidget>

#include <vector>

class QHBoxLayout;
class QKeySequenceEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace pongocad::ui {

/// The list of actions with their keys, and a row to change the keys of the
/// chosen one.
class ShortcutsPage final : public QWidget {
    Q_OBJECT

public:
    explicit ShortcutsPage(QWidget* parent = nullptr);

    void setActions(std::vector<KeyActionRow> rows);
    void setValue(const Shortcuts& shortcuts);

signals:
    void edited(const pongocad::ui::Shortcuts& shortcuts);

private:
    [[nodiscard]] const KeyActionRow* chosen() const;
    void showKeys();
    /// Lists only what has the typed text in it.
    void filter();
    void refreshEditor();
    /// Tells what would happen to the keys pressed.
    void checkPressed();
    void assignPressed();
    void change(const Shortcuts& shortcuts);

    Shortcuts shortcuts_{};
    std::vector<KeyActionRow> rows_{};
    QLineEdit* search_{nullptr};
    QTreeWidget* list_{nullptr}; ///< the items are in the order of rows_
    QHBoxLayout* keyButtons_{nullptr};
    QKeySequenceEdit* pressed_{nullptr};
    QPushButton* assign_{nullptr};
    QPushButton* restore_{nullptr};
    QPushButton* restoreAll_{nullptr};
    QLabel* note_{nullptr};
};

} // namespace pongocad::ui
