#include <microcad/ui/ProgramSettings.hpp>

#include <QSettings>

#include <algorithm>

namespace microcad::ui {

namespace {

const QString kAutosaveKey = QStringLiteral("files/autosaveMinutes");
const QString kDxfKey = QStringLiteral("files/saveAsDxf");
const QString kPythonKey = QStringLiteral("automation/python"); // read by automation::findPython()
const QString kLanguageKey = QStringLiteral("ui/language");
const QString kEnglish = QStringLiteral("en");

} // namespace

ProgramSettings ProgramSettings::load() {
    const QSettings settings;
    const ProgramSettings usual;
    return {
        std::clamp(settings.value(kAutosaveKey, usual.autosaveMinutes).toInt(), 0, 120),
        settings.value(kDxfKey, usual.saveAsDxf).toBool(),
        settings.value(kPythonKey).toString(),
        settings.value(kLanguageKey).toString() == kEnglish ? core::text::Language::English : core::text::Language::Polish,
        Shortcuts::load(),
    };
}

void ProgramSettings::save() const {
    QSettings settings;
    settings.setValue(kAutosaveKey, autosaveMinutes);
    settings.setValue(kDxfKey, saveAsDxf);
    settings.setValue(kLanguageKey, language == core::text::Language::English ? kEnglish : QStringLiteral("pl"));
    python.isEmpty() ? settings.remove(kPythonKey) : settings.setValue(kPythonKey, python);
    shortcuts.save();
}

} // namespace microcad::ui
