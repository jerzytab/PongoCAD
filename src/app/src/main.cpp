#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/ProgramSettings.hpp>
#include <microcad/ui/SplashScreen.hpp>
#include <microcad/ui/Theme.hpp>

#include <QApplication>
#include <QLocale>
#include <QIcon>
#include <QStringList>
#include <QTimer>

int main(int argc, char* argv[]) {
    QApplication app{argc, argv};
    QApplication::setOrganizationName(QStringLiteral("MicroCAD"));
    QApplication::setApplicationName(QStringLiteral("MicroCAD"));
    QApplication::setApplicationVersion(QStringLiteral(MICROCAD_VERSION));

    QGuiApplication::setDesktopFileName(QStringLiteral("microcad")); // Linux finds the icon by it
    QApplication::setWindowIcon(microcad::ui::CadIcons::icon(microcad::ui::CadIconId::AppLogoA));

    const auto settings = microcad::ui::ProgramSettings::load();
    microcad::ui::Theme::apply(app, settings.look);
    microcad::core::text::setLanguage(settings.language);
    if (microcad::core::text::language() == microcad::core::text::Language::English) {
        QLocale::setDefault(QLocale{QLocale::English, QLocale::UnitedKingdom}); // 2.5, not 2,5
    }

    using Step = microcad::ui::SplashScreen::Step;
    microcad::ui::SplashScreen splash{QApplication::applicationVersion(), QStringLiteral(MICROCAD_RELEASE_NAME)};
    splash.say(Step::Window);
    microcad::ui::MainWindow window;
    splash.say(Step::Arrangement);
    window.restoreArrangement();
    window.show();
    splash.leaveOver(window);

    // After the window is on screen, so dialogs have a parent to sit on.
    const QStringList arguments = QApplication::arguments();
    QTimer::singleShot(0, &window, [&window, arguments] {
        if (arguments.size() > 1) {
            // "MicroCAD.exe rysunek.dxf", also used by "Open with".
            for (const QString& path : arguments.mid(1)) {
                window.openDrawingFile(path);
            }
        } else {
            window.offerAutosaveRecovery();
        }
    });

    return QApplication::exec();
}
