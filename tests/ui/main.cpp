// UI tests need a QApplication (widgets, fonts, pixmaps).

#include <catch2/catch_session.hpp>

#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include <QApplication>
#include <QSettings>
#include <QTemporaryDir>
#include <QtGlobal>

namespace {

class FreshSettings final : public Catch::EventListenerBase {
public:
    using EventListenerBase::EventListenerBase;
    void testCaseStarting(const Catch::TestCaseInfo&) override { QSettings{}.clear(); }
};

} // namespace

CATCH_REGISTER_LISTENER(FreshSettings)

int main(int argc, char* argv[]) {
#ifdef Q_OS_LINUX
    // Headless CI: render without a display server.
    if (qEnvironmentVariableIsEmpty("DISPLAY") && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
#endif
    QApplication app{argc, argv};
    // Own settings and app-data folder: tests never touch the real recent files.
    QApplication::setOrganizationName(QStringLiteral("PongoCAD-tests"));
    QApplication::setApplicationName(QStringLiteral("pongocad_ui_tests"));
    // Of this run alone: what one test sets must not change another.
    const QTemporaryDir settings;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    return Catch::Session().run(argc, argv);
}
