#pragma once

#include <microcad/ui/CanvasPreferences.hpp>
#include <microcad/ui/ProgramSettings.hpp>

#include <QWidget>

#include <functional>
#include <vector>

class QFormLayout;
class QLabel;
class QListWidget;
class QStackedWidget;
class QVBoxLayout;

namespace microcad::ui {

class ColorCombo;

/// OPTIONS: the settings of the program in a tab. Every change works at once.
class SettingsPage final : public QWidget {
    Q_OBJECT

public:
    explicit SettingsPage(QWidget* parent = nullptr);

    /// Shows what holds now, e.g. after a change on the status bar.
    void setValues(const CanvasPreferences& preferences, const ProgramSettings& program);

signals:
    void preferencesEdited(const microcad::ui::CanvasPreferences& preferences);
    void programEdited(const microcad::ui::ProgramSettings& program);

private:
    /// A page of the list on the left.
    QVBoxLayout* addPage(const QString& name, const QString& about);
    void addLanguagePage();
    void addLookPage();
    void addCursorPage();
    void addPrecisionPage();
    void addFilesPage();
    void addScriptsPage();

    template <typename Member>
    void addCheck(QVBoxLayout* layout, const char* name, const QString& text, const QString& hint, Member member);
    void addSize(QFormLayout* form, const char* name, const QString& text, int CanvasPreferences::* member, const PreferenceRange& range, const QString& suffix);
    void edited();
    void refresh();
    void restoreDefaults();
    void choosePython();

    CanvasPreferences preferences_{};
    ProgramSettings program_{};
    bool filling_{false}; ///< the controls change, not the user
    std::vector<std::function<void()>> refreshers_{};
    QListWidget* list_{nullptr};
    QStackedWidget* pages_{nullptr};
};

} // namespace microcad::ui
