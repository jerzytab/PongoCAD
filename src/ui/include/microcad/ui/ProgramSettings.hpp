#pragma once

#include <microcad/assistant/ChatProvider.hpp>
#include <microcad/core/text/Language.hpp>
#include <microcad/ui/Shortcuts.hpp>

#include <microcad/ui/Theme.hpp>

#include <QString>

namespace microcad::ui {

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

    bool operator==(const ProgramSettings&) const = default;

    [[nodiscard]] static ProgramSettings load();
    void save() const;
};

} // namespace microcad::ui
