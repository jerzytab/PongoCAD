#include <microcad/ui/ProgramSettings.hpp>

#include <QSettings>

#include <algorithm>

namespace microcad::ui {

namespace {

const QString kAutosaveKey = QStringLiteral("files/autosaveMinutes");
const QString kDxfKey = QStringLiteral("files/saveAsDxf");
const QString kPythonKey = QStringLiteral("automation/python"); // read by automation::findPython()
const QString kLanguageKey = QStringLiteral("ui/language");
const QString kChatKey = QStringLiteral("chat/on");
const QString kChatProviderKey = QStringLiteral("chat/provider");
const QString kChatModelKey = QStringLiteral("chat/model");
const QString kChatEffortKey = QStringLiteral("chat/effort");
const QString kChatInstructionsKey = QStringLiteral("chat/instructions");
const QString kEnglish = QStringLiteral("en");
const QString kLookKey = QStringLiteral("ui/theme");
const QString kLight = QStringLiteral("light");

} // namespace

ProgramSettings ProgramSettings::load() {
    const QSettings settings;
    const ProgramSettings usual;
    return {
        std::clamp(settings.value(kAutosaveKey, usual.autosaveMinutes).toInt(), 0, 120),
        settings.value(kDxfKey, usual.saveAsDxf).toBool(),
        settings.value(kPythonKey).toString(),
        settings.value(kLanguageKey).toString() == kEnglish ? core::text::Language::English : core::text::Language::Polish,
        settings.value(kLookKey).toString() == kLight ? Theme::Look::Light : Theme::Look::Dark,
        settings.value(kChatKey, usual.chat).toBool(),
        {settings.value(kChatProviderKey).toString(), settings.value(kChatModelKey).toString(), settings.value(kChatEffortKey).toString()},
        settings.value(kChatInstructionsKey).toString(),
        Shortcuts::load(),
    };
}

void ProgramSettings::save() const {
    QSettings settings;
    settings.setValue(kAutosaveKey, autosaveMinutes);
    settings.setValue(kDxfKey, saveAsDxf);
    settings.setValue(kLanguageKey, language == core::text::Language::English ? kEnglish : QStringLiteral("pl"));
    settings.setValue(kLookKey, look == Theme::Look::Light ? kLight : QStringLiteral("dark"));
    python.isEmpty() ? settings.remove(kPythonKey) : settings.setValue(kPythonKey, python);
    settings.setValue(kChatKey, chat);
    settings.setValue(kChatProviderKey, chatChoice.provider);
    settings.setValue(kChatModelKey, chatChoice.model);
    settings.setValue(kChatEffortKey, chatChoice.effort);
    settings.setValue(kChatInstructionsKey, chatInstructions);
    shortcuts.save();
}

} // namespace microcad::ui
