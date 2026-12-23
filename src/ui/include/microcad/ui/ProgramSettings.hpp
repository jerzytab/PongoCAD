#pragma once

#include <QString>

namespace microcad::ui {

/// What the program does with files and scripts; kept between sessions.
struct ProgramSettings {
    int autosaveMinutes{5}; ///< 0: no copies
    bool saveAsDxf{false};  ///< the format offered for a new file
    QString python{};       ///< empty: the newest one found

    bool operator==(const ProgramSettings&) const = default;

    [[nodiscard]] static ProgramSettings load();
    void save() const;
};

} // namespace microcad::ui
