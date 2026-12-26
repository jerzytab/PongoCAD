#pragma once

#include <QWidget>

#include <functional>

class QComboBox;
class QPushButton;

namespace pongocad::ui {

/// The top row of the style dialogs: the style shown and buttons that add,
/// rename and remove one.
class StyleBar final : public QWidget {
public:
    struct Actions {
        std::function<void(int)> show;
        std::function<bool(const QString&)> add;
        std::function<bool(const QString&)> rename;
        std::function<bool()> remove;
    };

    /// `kind` ends the titles: "Nowy styl <kind>".
    StyleBar(const QString& listName, const QString& kind, Actions actions, QWidget* parent);

    /// Does not call Actions::show.
    void setStyles(const QStringList& names, int current);
    /// Why the style shown cannot be renamed or removed; empty when it can.
    void setObstacles(const QString& toRenaming, const QString& toRemoving);

private:
    void ask(const QString& title, const QString& label, const QString& text, const std::function<bool(const QString&)>& store);

    Actions actions_;
    QComboBox* list_{nullptr};
    QPushButton* rename_{nullptr};
    QPushButton* remove_{nullptr};
};

} // namespace pongocad::ui
