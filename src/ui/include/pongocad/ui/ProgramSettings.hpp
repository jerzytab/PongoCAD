#pragma once

#include <pongocad/assistant/ChatProvider.hpp>
#include <pongocad/core/text/Language.hpp>
#include <pongocad/ui/MouseGestures.hpp>
#include <pongocad/ui/Shortcuts.hpp>

#include <pongocad/ui/Theme.hpp>

#include <QString>

#include <vector>

namespace pongocad::ui {

/// How a language calls itself, such as "English".
[[nodiscard]] QString nameOf(core::text::Language language);

/// The languages chosen in the installer.
struct InstalledLanguages {
    std::vector<core::text::Language> all{core::text::Language::Polish, core::text::Language::English};
    core::text::Language first{core::text::Language::Polish}; ///< until the user chooses another

    /// Of `file`, or everything when it is not there, as in the ZIP archive.
    [[nodiscard]] static InstalledLanguages of(const QString& file);
    /// Of this program: languages.ini beside it.
    [[nodiscard]] static InstalledLanguages here();
    /// `wanted` when it is installed, or else the first one.
    [[nodiscard]] core::text::Language orOther(core::text::Language wanted) const;
};

/// The language, the shortcuts and what the program does with files and scripts; kept between sessions.
struct ProgramSettings {
    int autosaveMinutes{5}; ///< 0: no copies
    bool saveAsDxf{false};  ///< the format offered for a new file
    QString python{};       ///< empty: the newest one found
    core::text::Language language{core::text::Language::Polish}; ///< from the next start on
    Theme::Look look{Theme::Look::Dark}; ///< from the next start on
    bool chat{false};       ///< nothing is sent to a language model before the user agrees
    assistant::ChatChoice chatChoice{};
    QString chatInstructions{}; ///< the user's own, for every new chat
    Shortcuts shortcuts{};
    MouseGestures gestures{};

    bool operator==(const ProgramSettings&) const = default;

    [[nodiscard]] static ProgramSettings load();
    void save() const;
};

} // namespace pongocad::ui
