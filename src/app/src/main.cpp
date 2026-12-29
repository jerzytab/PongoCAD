#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ProgramSettings.hpp>
#include <pongocad/ui/SplashScreen.hpp>
#include <pongocad/ui/Theme.hpp>

#include <QApplication>
#include <QLocale>
#include <QIcon>
#include <QStringList>
#include <QTimer>

int main(int argc, char* argv[]) {
    QApplication app{argc, argv};
    QApplication::setOrganizationName(QStringLiteral("PongoCAD"));
    QApplication::setApplicationName(QStringLiteral("PongoCAD"));
    QApplication::setApplicationVersion(QStringLiteral(PONGOCAD_VERSION));

    QGuiApplication::setDesktopFileName(QStringLiteral("pongocad")); // Linux finds the icon by it
    QApplication::setWindowIcon(pongocad::ui::CadIcons::icon(pongocad::ui::CadIconId::AppLogoA));

    const auto settings = pongocad::ui::ProgramSettings::load();
    pongocad::ui::Theme::apply(app, settings.look);
    pongocad::core::text::setLanguage(settings.language);
    if (pongocad::core::text::language() == pongocad::core::text::Language::English) {
        QLocale::setDefault(QLocale{QLocale::English, QLocale::UnitedKingdom}); // 2.5, not 2,5
    }

    using Step = pongocad::ui::SplashScreen::Step;
    pongocad::ui::SplashScreen splash{QApplication::applicationVersion(), QStringLiteral(PONGOCAD_RELEASE_NAME)};
    splash.say(Step::Window);
    pongocad::ui::MainWindow window;
    splash.say(Step::Arrangement);
    window.restoreArrangement();
    window.show();
    splash.leaveOver(window);

    // After the window is on screen, so dialogs have a parent to sit on.
    const QStringList arguments = QApplication::arguments();
    QTimer::singleShot(0, &window, [&window, arguments] {
        if (arguments.size() > 1) {
            // "PongoCAD.exe rysunek.dxf", also used by "Open with".
            for (const QString& path : arguments.mid(1)) {
                window.openDrawingFile(path);
            }
        } else {
            window.offerAutosaveRecovery();
        }
    });

    return QApplication::exec();
}
