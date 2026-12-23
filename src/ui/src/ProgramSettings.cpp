#include <microcad/ui/ProgramSettings.hpp>

#include <QSettings>

#include <algorithm>

namespace microcad::ui {

namespace {

const QString kAutosaveKey = QStringLiteral("files/autosaveMinutes");
const QString kDxfKey = QStringLiteral("files/saveAsDxf");
const QString kPythonKey = QStringLiteral("automation/python"); // read by automation::findPython()

} // namespace

ProgramSettings ProgramSettings::load() {
    const QSettings settings;
    const ProgramSettings usual;
    return {
        std::clamp(settings.value(kAutosaveKey, usual.autosaveMinutes).toInt(), 0, 120),
        settings.value(kDxfKey, usual.saveAsDxf).toBool(),
        settings.value(kPythonKey).toString(),
    };
}

void ProgramSettings::save() const {
    QSettings settings;
    settings.setValue(kAutosaveKey, autosaveMinutes);
    settings.setValue(kDxfKey, saveAsDxf);
    python.isEmpty() ? settings.remove(kPythonKey) : settings.setValue(kPythonKey, python);
}

} // namespace microcad::ui
