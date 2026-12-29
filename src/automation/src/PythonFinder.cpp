#include <pongocad/automation/PythonFinder.hpp>

#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace pongocad::automation {

std::optional<QString> findPython() {
    if (const QString chosen = QSettings{}.value(QStringLiteral("automation/python")).toString();
        !chosen.isEmpty() && QFileInfo{chosen}.isExecutable()) {
        return chosen;
    }
#ifdef Q_OS_WIN
    // PEP 514. Only the usual builds: "3.14", not "3.14-32" or "3.14t".
    std::optional<QString> best;
    int bestMinor = kOldestPythonMinor - 1;
    for (const QString& root : {QStringLiteral("HKEY_CURRENT_USER"), QStringLiteral("HKEY_LOCAL_MACHINE")}) {
        const QSettings installed{root + QStringLiteral("\\Software\\Python\\PythonCore"), QSettings::NativeFormat};
        for (const QString& version : installed.childGroups()) {
            bool plain = false;
            const int minor = version.startsWith(QStringLiteral("3.")) ? version.mid(2).toInt(&plain) : 0;
            if (!plain || minor <= bestMinor) {
                continue;
            }
            const QString path = installed.value(version + QStringLiteral("/InstallPath/ExecutablePath")).toString();
            if (QFileInfo{path}.isExecutable()) {
                best = path;
                bestMinor = minor;
            }
        }
    }
    return best;
#else
    const QString path = QStandardPaths::findExecutable(QStringLiteral("python3"));
    return path.isEmpty() ? std::nullopt : std::optional{path};
#endif
}

} // namespace pongocad::automation
