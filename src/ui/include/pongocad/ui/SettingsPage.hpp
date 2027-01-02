#pragma once

#include <pongocad/ui/CanvasPreferences.hpp>
#include <pongocad/ui/ProgramSettings.hpp>

#include <QWidget>

#include <functional>
#include <vector>

class QFormLayout;
class QLabel;
class QListWidget;
class QStackedWidget;
class QVBoxLayout;

namespace pongocad::ui {

class ColorCombo;
struct ChatServices;
class GesturesPage;
class ShortcutsPage;

/// A line of the list of shortcuts.
struct KeyActionRow {
    QString action;  ///< as in Shortcuts
    QString title;   ///< for the user
    QString command; ///< its name as typed; empty when it is not a command
};

/// One setting, or a whole page.
struct SettingPlace {
    QString title;
    QString page; ///< empty when it is a page itself
    QWidget* control;
};

/// OPTIONS: the settings of the program in a tab. Every change works at once.
class SettingsPage final : public QWidget {
    Q_OBJECT

public:
    explicit SettingsPage(const ChatServices& chat, QWidget* parent = nullptr);

    /// Shows what holds now, e.g. after a change on the status bar.
    void setValues(const CanvasPreferences& preferences, const ProgramSettings& program);

    void setKeyActions(std::vector<KeyActionRow> rows);
    /// Turns to the page of the AI chat.
    void showChat();
    void showShortcuts();
    /// All there are, in the order of the pages.
    [[nodiscard]] std::vector<SettingPlace> places() const;
    /// Turns to the page of the control and gives it the keyboard.
    void showPlace(QWidget& control);

signals:
    void preferencesEdited(const pongocad::ui::CanvasPreferences& preferences);
    void programEdited(const pongocad::ui::ProgramSettings& program);
    void chatKeyChanged();
    void forgetChatsRequested();

private:
    /// A page of the list on the left.
    QVBoxLayout* addPage(const QString& name, const QString& about);
    void addLanguagePage();
    void addLookPage();
    void addCursorPage();
    void addPrecisionPage();
    void addFilesPage();
    void addScriptsPage();
    void addChatPage(const ChatServices& chat);
    void addShortcutsPage();
    void addGesturesPage();

    template <typename Member>
    void addCheck(QVBoxLayout* layout, const char* name, const QString& text, const QString& hint, Member member);
    void addSize(QFormLayout* form, const char* name, const QString& text, int CanvasPreferences::* member, const PreferenceRange& range, const QString& suffix);
    /// Shows the keys of `action` after the text of a check box.
    void followKeys(const char* name, const char* action);
    void edited();
    void refresh();
    void restoreDefaults();
    void choosePython();

    CanvasPreferences preferences_{};
    ProgramSettings program_{};
    bool filling_{false}; ///< the controls change, not the user
    std::vector<std::function<void()>> refreshers_{};
    ShortcutsPage* shortcuts_{nullptr};
    GesturesPage* gestures_{nullptr};
    int chatPage_{0}; ///< its place on the list
    int shortcutsPage_{0};
    QListWidget* list_{nullptr};
    QStackedWidget* pages_{nullptr};
};

} // namespace pongocad::ui
