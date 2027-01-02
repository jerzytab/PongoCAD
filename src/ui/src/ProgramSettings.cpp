#include <pongocad/ui/ProgramSettings.hpp>

#include <QCoreApplication>
#include <QDir>
#include <QSettings>

#include <algorithm>
#include <array>
#include <optional>

namespace pongocad::ui {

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
/// The codes are those of the installer, see cmake/InstallerLanguages.pas.
struct KnownLanguage {
    core::text::Language language;
    QLatin1String code;
    QLatin1String name;
};
constexpr std::array kLanguages{
    KnownLanguage{core::text::Language::Polish, QLatin1String{"pl"}, QLatin1String{"Polski"}},
    KnownLanguage{core::text::Language::English, QLatin1String{"en"}, QLatin1String{"English"}},
};
const QString kLookKey = QStringLiteral("ui/theme");
const QString kLight = QStringLiteral("light");

std::optional<core::text::Language> languageOf(const QString& code) {
    const auto found = std::ranges::find(kLanguages, code, &KnownLanguage::code);
    return found != kLanguages.end() ? std::optional{found->language} : std::nullopt;
}

const KnownLanguage& known(core::text::Language language) {
    return *std::ranges::find(kLanguages, language, &KnownLanguage::language);
}

} // namespace

QString nameOf(core::text::Language language) { return known(language).name; }

InstalledLanguages InstalledLanguages::of(const QString& file) {
    const QSettings chosen{file, QSettings::IniFormat};
    std::vector<core::text::Language> all;
    for (const auto& code : chosen.value(QStringLiteral("languages/installed")).toStringList()) {
        if (const auto language = languageOf(code)) {
            all.push_back(*language);
        }
    }
    if (all.empty()) {
        return {};
    }
    InstalledLanguages out{all, all.front()};
    out.first = out.orOther(languageOf(chosen.value(QStringLiteral("languages/first")).toString()).value_or(out.first));
    return out;
}

InstalledLanguages InstalledLanguages::here() {
    return of(QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("languages.ini")));
}

core::text::Language InstalledLanguages::orOther(core::text::Language wanted) const {
    return std::ranges::contains(all, wanted) ? wanted : first;
}

ProgramSettings ProgramSettings::load() {
    const QSettings settings;
    const ProgramSettings usual;
    const auto installed = InstalledLanguages::here();
    const auto language = languageOf(settings.value(kLanguageKey).toString()).value_or(installed.first);
    return {
        std::clamp(settings.value(kAutosaveKey, usual.autosaveMinutes).toInt(), 0, 120),
        settings.value(kDxfKey, usual.saveAsDxf).toBool(),
        settings.value(kPythonKey).toString(),
        installed.orOther(language),
        settings.value(kLookKey).toString() == kLight ? Theme::Look::Light : Theme::Look::Dark,
        settings.value(kChatKey, usual.chat).toBool(),
        {settings.value(kChatProviderKey).toString(), settings.value(kChatModelKey).toString(), settings.value(kChatEffortKey).toString()},
        settings.value(kChatInstructionsKey).toString(),
        Shortcuts::load(),
        MouseGestures::load(),
    };
}

void ProgramSettings::save() const {
    QSettings settings;
    settings.setValue(kAutosaveKey, autosaveMinutes);
    settings.setValue(kDxfKey, saveAsDxf);
    settings.setValue(kLanguageKey, QString{known(language).code});
    settings.setValue(kLookKey, look == Theme::Look::Light ? kLight : QStringLiteral("dark"));
    python.isEmpty() ? settings.remove(kPythonKey) : settings.setValue(kPythonKey, python);
    settings.setValue(kChatKey, chat);
    settings.setValue(kChatProviderKey, chatChoice.provider);
    settings.setValue(kChatModelKey, chatChoice.model);
    settings.setValue(kChatEffortKey, chatChoice.effort);
    settings.setValue(kChatInstructionsKey, chatInstructions);
    shortcuts.save();
    gestures.save();
}

} // namespace pongocad::ui
