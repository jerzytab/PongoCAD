#pragma once

#include <QKeySequence>
#include <QList>
#include <QString>

#include <map>
#include <span>

namespace pongocad::ui {

/// What keys do besides running commands, e.g. turning a mode on and off.
/// The dot in the id tells them from commands, also from those of scripts.
struct KeyAction {
    const char* id;
    const char* title; ///< for the user, in English
};
[[nodiscard]] std::span<const KeyAction> keyActions() noexcept;

/// The key combinations of the program: those of AutoCAD, with the changes of
/// the user. An action is known by the English name of a command or by the id
/// of a KeyAction. A combination belongs to one action only.
class Shortcuts {
public:
    using Keys = QList<QKeySequence>;

    /// The first one is shown in menus.
    [[nodiscard]] Keys of(const QString& action) const;
    /// All of them, as shown to the user; empty when there are none.
    [[nodiscard]] QString text(const QString& action) const;
    /// Empty when the keys are free.
    [[nodiscard]] QString actionWith(const QKeySequence& keys) const;
    /// Every action that has keys, with them.
    [[nodiscard]] std::map<QString, Keys> all() const;

    /// Takes the keys away from the actions that had them.
    void set(const QString& action, const Keys& keys);
    void restore(const QString& action);
    [[nodiscard]] bool isChanged(const QString& action) const { return changes_.contains(action); }
    [[nodiscard]] bool isChanged() const noexcept { return !changes_.empty(); }

    /// Why the keys cannot be a shortcut, for the user; empty when they can.
    [[nodiscard]] static QString refusal(const QKeySequence& keys);

    [[nodiscard]] static Shortcuts load();
    void save() const;

    bool operator==(const Shortcuts&) const = default;

private:
    std::map<QString, Keys> changes_{}; ///< only what differs from the defaults
};

/// "Grid Display (F7)", or the title alone.
[[nodiscard]] QString withKeys(const QString& title, const QString& keys);

} // namespace pongocad::ui
